// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetStore.h"

#include "FactoryPresets.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace contort
{
namespace
{
constexpr std::size_t kMaxFileStemBytes = 200; // file systems stop at 255 bytes, suffix and extension included
constexpr double kModifiedTolerance = 1.0e-6;  // normalised: more than a save and a reload can make

bool sameName (const juce::String& a, const juce::String& b) { return a.equalsIgnoreCase (b); }

PresetStore::Error checkName (const juce::String& clean)
{
    if (clean.isEmpty())
        return PresetStore::Error::emptyName;
    if (clean.length() > presetfile::kMaxNameLength)
        return PresetStore::Error::nameTooLong;
    return PresetStore::Error::none;
}

juce::String fileStem (const juce::String& name)
{
    auto stem = juce::File::createLegalFileName (name).trimCharactersAtStart (". ").trimEnd();
    while (stem.getNumBytesAsUTF8() > kMaxFileStemBytes)
        stem = stem.dropLastCharacters (1);
    return stem.isEmpty() ? juce::String ("Preset") : stem;
}

// " 2", " 3"... within the length a name may have.
juce::String numbered (const juce::String& name, int number)
{
    const auto suffix = " " + juce::String (number);
    return name.substring (0, presetfile::kMaxNameLength - suffix.length()) + suffix;
}
} // namespace

//==============================================================================
PresetStore::PresetStore (juce::File userDirectory) : directory_ (std::move (userDirectory)) { rescan(); }

juce::File PresetStore::defaultUserDirectory()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory) // ~/Library
        .getChildFile ("Audio/Presets/Confine Project/Contort");
   #elif JUCE_WINDOWS
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory) // %APPDATA%
        .getChildFile ("Contort/Presets");
   #else
    // JUCE's application data directory is the XDG configuration one here, not the data one.
    const auto xdg = juce::SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    const auto data = juce::File::isAbsolutePath (xdg)
                          ? juce::File (xdg)
                          : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/share");
    return data.getChildFile ("Contort/Presets");
   #endif
}

void PresetStore::rescan()
{
    presets_ = factoryPresets();
    factoryCount_ = static_cast<int> (presets_.size());
    files_.clear();
    unreadable_ = 0;

    auto found = directory_.findChildFiles (juce::File::findFiles, false,
                                            juce::String ("*") + presetfile::kExtension);
    found.sort(); // the same file keeps the same name from one scan to the next

    juce::StringArray taken;
    for (const auto& preset : presets_)
        taken.add (preset.name.toLowerCase());

    std::vector<std::pair<Preset, juce::File>> user;
    for (const auto& file : found)
    {
        auto preset = presetfile::fromFile (file);
        if (! preset)
        {
            ++unreadable_;
            continue;
        }
        const auto wanted = preset->name;
        for (int n = 2; taken.contains (preset->name.toLowerCase()); ++n)
            preset->name = numbered (wanted, n);
        taken.add (preset->name.toLowerCase());
        user.emplace_back (std::move (*preset), file);
    }

    std::sort (user.begin(), user.end(),
               [] (const auto& a, const auto& b) { return a.first.name.compareNatural (b.first.name) < 0; });
    for (auto& [preset, file] : user)
    {
        presets_.push_back (std::move (preset));
        files_.push_back (file);
    }
}

int PresetStore::size() const noexcept { return static_cast<int> (presets_.size()); }
const Preset& PresetStore::get (int index) const { return presets_.at (static_cast<std::size_t> (index)); }
bool PresetStore::isFactory (int index) const noexcept { return index >= 0 && index < factoryCount_; }

int PresetStore::indexOfName (const juce::String& name) const noexcept
{
    for (int i = 0; i < size(); ++i)
        if (sameName (presets_[static_cast<std::size_t> (i)].name, name))
            return i;
    return -1;
}

juce::File PresetStore::freeFileFor (const juce::String& name) const
{
    const auto stem = fileStem (name);
    auto file = directory_.getChildFile (stem + presetfile::kExtension);
    for (int n = 2; file.exists(); ++n)
        file = directory_.getChildFile (stem + " " + juce::String (n) + presetfile::kExtension);
    return file;
}

PresetStore::Error PresetStore::write (const juce::File& file, const Preset& preset) const
{
    if (directory_.createDirectory().failed())
        return Error::cannotWrite;
    // A temporary file then a replacement: a failure leaves the old preset whole.
    const juce::TemporaryFile temporary (file, juce::TemporaryFile::useHiddenFile);
    const auto text = presetfile::toText (preset);
    {
        juce::FileOutputStream output (temporary.getFile());
        if (! output.openedOk() || ! output.write (text.toRawUTF8(), text.getNumBytesAsUTF8()))
            return Error::cannotWrite;
        output.flush();
        if (output.getStatus().failed())
            return Error::cannotWrite;
    }
    return temporary.overwriteTargetFileWithTemporary() ? Error::none : Error::cannotWrite;
}

PresetStore::Error PresetStore::saveUser (const juce::String& name, const ParameterValues& values, bool overwrite)
{
    const Preset preset { presetfile::cleanName (name), values };
    if (const auto error = checkName (preset.name); error != Error::none)
        return error;

    rescan(); // another instance may have written since the last one
    const int existing = indexOfName (preset.name);
    if (isFactory (existing))
        return Error::readOnly;
    if (existing >= 0 && ! overwrite)
        return Error::nameTaken;

    const auto file = existing >= 0 ? files_[static_cast<std::size_t> (existing - factoryCount_)]
                                    : freeFileFor (preset.name);
    const auto error = write (file, preset);
    if (error == Error::none)
        rescan();
    return error;
}

PresetStore::Error PresetStore::rename (int index, const juce::String& newName)
{
    if (isFactory (index))
        return Error::readOnly;
    if (index < 0 || index >= size())
        return Error::cannotWrite;

    const auto oldName = get (index).name;
    const auto newClean = presetfile::cleanName (newName);
    if (const auto error = checkName (newClean); error != Error::none)
        return error;

    // The files may have changed under another instance: find the preset again by its name.
    rescan();
    index = indexOfName (oldName);
    if (index < 0 || isFactory (index))
        return Error::cannotWrite;
    auto preset = get (index);
    preset.name = newClean;
    const int existing = indexOfName (preset.name);
    if (existing >= 0 && existing != index)
        return Error::nameTaken;

    const auto file = files_[static_cast<std::size_t> (index - factoryCount_)];
    if (! file.existsAsFile())
        return Error::cannotWrite;
    if (const auto error = write (file, preset); error != Error::none)
        return error;

    // The name is in the file; its file name only follows when it can. A change of case alone stays put,
    // as the two names are one file on macOS.
    if (! sameName (file.getFileNameWithoutExtension(), fileStem (preset.name)))
        file.moveFileTo (freeFileFor (preset.name));
    rescan();
    return Error::none;
}

PresetStore::Error PresetStore::remove (int index)
{
    if (isFactory (index))
        return Error::readOnly;
    if (index < 0 || index >= size())
        return Error::cannotDelete;
    const auto name = get (index).name;
    rescan(); // the file at this place may hold another preset by now
    index = indexOfName (name);
    if (index < 0 || isFactory (index) || ! files_[static_cast<std::size_t> (index - factoryCount_)].deleteFile())
        return Error::cannotDelete;
    rescan();
    return Error::none;
}

//==============================================================================
PresetSession::PresetSession (PresetStore& s, ParameterSet& p) : store_ (s), parameters_ (p) {}

unsigned PresetSession::generation() const
{
    const juce::ScopedLock guard (lock_);
    return generation_;
}

void PresetSession::changed() const
{
    if (onChanged)
        onChanged();
}

void PresetSession::load (int index)
{
    if (index < 0 || index >= store_.size())
        return;
    const auto preset = store_.get (index);
    const bool keepMix = isMixLocked();
    const auto session = generation();

    // No lock while writing: the host is called back and may ask for the state from another thread.
    {
        const ParameterSet::SnapshotAction snapshot (parameters_);
        const ParameterSet::ScopedAction action (parameters_);
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            if (i == params::bypass || (i == params::globalMix && keepMix))
                continue;
            if (generation() != session)
                return; // the host restored a session from inside a callback: it wins
            const double value = presetfile::holds (i) ? preset.values[i] : 0.0; // the rest is Solo: off
            if (! juce::exactlyEqual (static_cast<float> (value), static_cast<float> (parameters_.get (i))))
                parameters_.writeRaw (i, value);
        }
    }

    {
        const juce::ScopedLock guard (lock_);
        if (generation_ != session)
            return;
        current() = { preset.name, parameters_.read() };
    }
    changed();
}

void PresetSession::showSlot (int slot)
{
    const juce::ScopedLock guard (lock_);
    const auto next = static_cast<std::size_t> (slot == 1 ? 1 : 0);
    if (! made_[next])
        choices_[next] = current();
    made_[next] = true;
    slot_ = static_cast<int> (next);
}

void PresetSession::next()
{
    const int index = currentIndex();
    load (index < 0 ? 0 : (index + 1) % store_.size());
}

void PresetSession::previous()
{
    const int index = currentIndex();
    load (index <= 0 ? store_.size() - 1 : index - 1);
}

int PresetSession::currentIndex() const
{
    const auto name = currentName();
    return name.isEmpty() ? -1 : store_.indexOfName (name);
}

juce::String PresetSession::currentName() const
{
    const juce::ScopedLock guard (lock_);
    return current().name;
}

void PresetSession::setCurrent (int index)
{
    {
        const juce::ScopedLock guard (lock_);
        if (index < 0 || index >= store_.size())
            current() = {};
        else
            current() = { store_.get (index).name, store_.get (index).values };
    }
    changed();
}

void PresetSession::forget (const juce::String& name)
{
    {
        const juce::ScopedLock guard (lock_);
        for (auto& choice : choices_)
            if (sameName (choice.name, name))
                choice = {};
    }
    changed();
}

void PresetSession::replaced (const juce::String& name, const ParameterValues& values)
{
    {
        const juce::ScopedLock guard (lock_);
        for (auto& choice : choices_)
            if (choice.name.isNotEmpty() && sameName (choice.name, name))
                choice.loaded = values;
    }
    changed();
}

void PresetSession::renameCurrent (const juce::String& from, const juce::String& to)
{
    bool renamed = false;
    {
        const juce::ScopedLock guard (lock_);
        for (auto& choice : choices_)
            if (choice.name.isNotEmpty() && sameName (choice.name, from))
            {
                choice.name = to;
                renamed = true;
            }
    }
    if (renamed)
        changed();
}

bool PresetSession::isModified() const
{
    const juce::ScopedLock guard (lock_);
    if (current().name.isEmpty())
        return false;
    const auto now = parameters_.read();
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto& info = params::kAll[i];
        if (presetfile::holds (i)
            && std::abs (params::toNormalised (info, now[i]) - params::toNormalised (info, current().loaded[i])) > kModifiedTolerance)
            return true;
    }
    return false;
}

bool PresetSession::isMixLocked() const
{
    const juce::ScopedLock guard (lock_);
    return mixLocked_;
}

void PresetSession::setMixLocked (bool locked)
{
    {
        const juce::ScopedLock guard (lock_);
        mixLocked_ = locked;
    }
    changed();
}

PresetSession::State PresetSession::state() const
{
    const juce::ScopedLock guard (lock_);
    State result;
    result.mixLocked = mixLocked_;
    for (std::size_t s = 0; s < choices_.size(); ++s)
        if (made_[s])
            result.slots[s] = choices_[s];
    return result;
}

void PresetSession::restore (const State& state, int activeSlot)
{
    const juce::ScopedLock guard (lock_);
    ++generation_;
    slot_ = activeSlot == 1 ? 1 : 0;
    mixLocked_ = state.mixLocked;
    for (std::size_t s = 0; s < choices_.size(); ++s)
    {
        choices_[s] = state.slots[s].value_or (Choice {});
        made_[s] = state.slots[s].has_value() || s == static_cast<std::size_t> (slot_);
    }
}

} // namespace contort
