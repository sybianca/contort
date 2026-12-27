// SPDX-License-Identifier: AGPL-3.0-only
#include "Editor.h"

#include "Controls.h"
#include "Graphs.h"
#include "UiStrings.h"
#include "Theme.h"

#include <algorithm>
#include <array>
#include <vector>

namespace contort::ui
{
namespace
{
namespace p = contort::params;
using strings::text;

constexpr int kRefreshHz = 30;
constexpr int kHeaderHeight = 48;
constexpr int kBandsTop = kHeaderHeight + CrossoverView::kHeight;
constexpr int kBandsHeight = 166;
constexpr int kBottomTop = kBandsTop + kBandsHeight;
constexpr int kBottomHeight = 114;
constexpr int kFooterTop = kBottomTop + kBottomHeight;
constexpr int kPanelWidth = Editor::kWidth / 3;
constexpr int kKnobHeight = 78;

class BandPanel final : public juce::Component
{
public:
    BandPanel (ContortProcessor& processor, std::size_t band)
        : processor_ (processor), band_ (band),
          type_ (processor.getParameterSet(), p::bandIndex (band, p::BandField::type), bandName() + " Type"),
          solo_ (processor.getParameterSet(), p::bandIndex (band, p::BandField::solo), strings::kSolo, bandName() + " Solo"),
          bypass_ (processor.getParameterSet(), p::bandIndex (band, p::BandField::bypass), strings::kBypass, bandName() + " Bypass")
    {
        name_.setTitle (bandName() + " band");
        name_.onClick = [this] { select(); };
        link_.setButtonText (strings::kLink);
        link_.setTitle (bandName() + " Link");
        link_.onClick = [this]
        {
            auto& set = processor_.getParameterSet();
            set.setLinked (band_, ! set.isLinked (band_));
            processor_.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
            refresh();
        };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &name_, &type_, &link_, &solo_, &bypass_ })
            addAndMakeVisible (c);
        for (const auto field : { p::BandField::drive, p::BandField::character, p::BandField::tone,
                                  p::BandField::level, p::BandField::mix })
        {
            const auto index = p::bandIndex (band, field);
            knobs_.push_back (std::make_unique<Knob> (processor.getParameterSet(), index, toTitle (index)));
            addAndMakeVisible (*knobs_.back());
        }
        addMouseListener (this, true);
        refresh();
    }

    bool isLinkButton (const juce::Component* c) const { return c == &link_; }

    void refresh()
    {
        const bool selected = processor_.getViewState().selectedBand.load() == static_cast<int> (band_);
        if (selected != selected_)
        {
            selected_ = selected;
            repaint();
        }
        name_.setButtonText ((selected ? text ("\xe2\x96\xb8 ") : juce::String()) + bandName());
        link_.setToggleState (processor_.getParameterSet().isLinked (band_), juce::dontSendNotification);
        type_.refresh();
        solo_.refresh();
        bypass_.refresh();
        for (auto& knob : knobs_)
            knob->refresh();
    }

    void mouseDown (const juce::MouseEvent&) override { select(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (selected_ ? theme::kPanelActive : theme::kBackground);
        g.setColour (theme::kPanelBorder);
        g.drawRect (getLocalBounds());
        if (selected_)
        {
            g.setColour (theme::kEffect);
            g.fillRect (0, 0, getWidth(), 3);
        }
    }

    void resized() override
    {
        // As in the mock-up: name and type, then Link, Solo and Bypass, then the five knobs.
        name_.setBounds (8, 9, 60, 24);
        type_.setBounds (74, 9, getWidth() - 82, 24);
        link_.setBounds (8, 38, 56, 22);
        const int half = (getWidth() - 76) / 2;
        solo_.setBounds (68, 38, half - 2, 22);
        bypass_.setBounds (68 + half + 2, 38, getWidth() - 76 - half - 2, 22);
        const int width = (getWidth() - 12) / static_cast<int> (knobs_.size());
        for (std::size_t i = 0; i < knobs_.size(); ++i)
            knobs_[i]->setBounds (6 + static_cast<int> (i) * width, 68, width, kKnobHeight + 8);
    }

private:
    juce::String bandName() const { return strings::kBandNames[band_]; }
    static juce::String toTitle (std::size_t index)
    {
        const auto n = p::kAll[index].name;
        return juce::String::fromUTF8 (n.data(), static_cast<int> (n.size()));
    }
    void select()
    {
        processor_.getViewState().selectedBand.store (static_cast<int> (band_));
        refresh();
    }

    ContortProcessor& processor_;
    const std::size_t band_;
    juce::TextButton name_, link_;
    Choice type_;
    Toggle solo_, bypass_;
    std::vector<std::unique_ptr<Knob>> knobs_;
    bool selected_ = false;
};
} // namespace

class Editor::Content final : public juce::Component
{
public:
    explicit Content (ContortProcessor& processor)
        : processor_ (processor), set_ (processor.getParameterSet()), crossover_ (processor), transfer_ (processor),
          source_ (set_, p::duckSource, "Duck Source"),
          autoGain_ (set_, p::autoGain, strings::kAutoGain, strings::kAutoGain),
          quality_ (set_, p::quality, strings::kOversampling),
          bypass_ (set_, p::bypass, strings::kBypass, strings::kBypass)
    {
        setSize (kWidth, kHeight);
        addAndMakeVisible (crossover_);
        addAndMakeVisible (transfer_);
        for (std::size_t b = 0; b < p::kBands; ++b)
        {
            bands_[b] = std::make_unique<BandPanel> (processor, b);
            addAndMakeVisible (*bands_[b]);
        }

        const auto button = [this] (juce::TextButton& b, const juce::String& label, const juce::String& title,
                                    std::function<void()> action)
        {
            b.setButtonText (label);
            b.setTitle (title);
            b.onClick = [this, run = std::move (action)]
            {
                run();
                refresh();
            };
            addAndMakeVisible (b);
        };
        auto& presets = processor_.getPresets();
        auto& compare = processor_.getCompare();
        button (previous_, text ("\xe2\x80\xb9"), strings::kPreviousPreset, [&presets] { presets.previous(); });
        button (next_, text ("\xe2\x80\xba"), strings::kNextPreset, [&presets] { presets.next(); });
        button (save_, strings::kSave, strings::kSave, [this] { showSave(); });
        button (undo_, strings::kUndo, strings::kUndo, [&compare] { compare.undo(); });
        button (redo_, strings::kRedo, strings::kRedo, [&compare] { compare.redo(); });
        button (a_, strings::kA, "Compare A", [&compare] { compare.select (CompareSlots::Slot::a); });
        button (b_, strings::kB, "Compare B", [&compare] { compare.select (CompareSlots::Slot::b); });
        for (std::size_t t = 0; t < targets_.size(); ++t)
            button (targets_[t], toJuceName (p::kTargetNames[t]), "Duck Target " + toJuceName (p::kTargetNames[t]),
                    [this, t] { set_.write (p::duckTarget, static_cast<double> (t)); });
        button (mixLock_, "Global Mix", strings::kMixLockHelp,
                [&presets] { presets.setMixLocked (! presets.isMixLocked()); });

        presetBox_.setTitle (strings::kPreset);
        presetBox_.onChange = [this]
        {
            const int id = presetBox_.getSelectedId();
            if (id == kDeleteId)
                deleteCurrent();
            else if (id > 0)
                processor_.getPresets().load (id - 1);
            refresh();
        };
        fillPresets();

        for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBox_, &source_, &autoGain_, &quality_, &bypass_ })
            addAndMakeVisible (c);
        statusLabel_.setTitle ("Duck status");
        statusLabel_.setFont (fonts_->regular (theme::kFontSmallPx));
        statusLabel_.setColour (juce::Label::textColourId, theme::kTextMuted);
        statusLabel_.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (statusLabel_);

        const auto knob = [this] (std::size_t index)
        {
            const auto name = p::kAll[index].name;
            knobs_.push_back (std::make_unique<Knob> (set_, index, toJuceName (name)));
            addAndMakeVisible (*knobs_.back());
            return knobs_.back().get();
        };
        for (const auto index : { p::duckDepth, p::duckSensitivity, p::duckAttack, p::duckRelease,
                                  p::input, p::globalDrive, p::globalMix, p::output })
            knob (index);
        knobs_[6]->hideName(); // the lock button names it
        mixLock_.toFront (false);

        layout();
        addMouseListener (this, true);
        help_ = strings::kHelp;
        refresh();
    }

    void refresh()
    {
        auto& presets = processor_.getPresets();
        auto& compare = processor_.getCompare();
        for (auto& band : bands_)
            band->refresh();
        for (auto& k : knobs_)
            k->refresh();
        source_.refresh();
        autoGain_.refresh();
        quality_.refresh();
        bypass_.refresh();
        crossover_.refresh();
        transfer_.refresh();

        const auto target = static_cast<std::size_t> (set_.get (p::duckTarget));
        for (std::size_t t = 0; t < targets_.size(); ++t)
            targets_[t].setToggleState (t == target, juce::dontSendNotification);
        const bool locked = presets.isMixLocked();
        mixLock_.setToggleState (locked, juce::dontSendNotification);
        mixLock_.setButtonText (locked ? text (strings::kMixLocked) : juce::String ("Global Mix"));
        a_.setToggleState (compare.active() == CompareSlots::Slot::a, juce::dontSendNotification);
        b_.setToggleState (compare.active() == CompareSlots::Slot::b, juce::dontSendNotification);
        undo_.setEnabled (compare.canUndo());
        redo_.setEnabled (compare.canRedo());

        // The preset shown, starred once a value differs from it.
        const int current = presets.currentIndex();
        auto shown = current >= 0 ? presets.currentName() : juce::String (strings::kNoPreset);
        if (current >= 0 && presets.isModified())
            shown << " *";
        if (presets.store().size() != listed_)
            fillPresets();
        if (! presetBox_.isPopupActive() && presetBox_.getText() != shown)
        {
            presetBox_.setSelectedId (0, juce::dontSendNotification);
            presetBox_.setTextWhenNothingSelected (shown);
            presetBox_.repaint();
        }

        const auto status = static_cast<DuckStatus> (processor_.getMeters().duckStatus.load());
        const auto message = set_.get (p::duckSource) < 0.5 ? juce::String (strings::kInternal)
                             : status == DuckStatus::Missing ? juce::String (strings::kNoSidechain)
                             : status == DuckStatus::Silent  ? juce::String (strings::kNoSignal)
                                                             : juce::String (strings::kSidechainActive);
        if (message != status_)
        {
            status_ = message;
            statusLabel_.setText (message, juce::dontSendNotification);
        }
    }

    void mouseEnter (const juce::MouseEvent& e) override { showHelp (e.eventComponent); }
    void mouseExit (const juce::MouseEvent&) override { setHelp (strings::kHelp); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::kBackground);
        g.setColour (theme::kText);
        g.setFont (fonts_->semiBold (theme::kFontTitlePx));
        g.drawText (strings::kProductName, 22, 0, 80, kHeaderHeight, juce::Justification::centredLeft);
        g.setColour (theme::kTextMuted);
        g.setFont (fonts_->regular (theme::kFontSmallPx));
        g.drawText (strings::kSubtitle, 90, 1, 150, kHeaderHeight, juce::Justification::centredLeft);

        g.setColour (theme::kOutline);
        g.fillRect (0, kBottomTop, kWidth, 1);
        g.fillRect (500, kBottomTop + 12, 1, kBottomHeight - 24);
        g.setColour (theme::kTextSecondary);
        g.setFont (fonts_->semiBold (theme::kFontSmallPx));
        g.drawText (juce::String (strings::kDucking).toUpperCase(), 12, kBottomTop + 8, 120, 16, juce::Justification::centredLeft);
        g.drawText (juce::String (strings::kMaster).toUpperCase(), 514, kBottomTop + 8, 120, 16, juce::Justification::centredLeft);
        g.setColour (theme::kTextMuted);
        g.setFont (fonts_->regular (theme::kFontSmallPx));
        g.drawText (strings::kOversampling, 514, kBottomTop + 64, 116, 14, juce::Justification::centredLeft);

        g.setColour (theme::kFooterBackground);
        g.fillRect (0, kFooterTop, kWidth, kHeight - kFooterTop);
        g.setColour (theme::kTextMuted);
        g.drawFittedText (text (help_), 20, kFooterTop, kWidth - 56, kHeight - kFooterTop, juce::Justification::centredLeft, 1);
    }

private:
    static constexpr int kDeleteId = 100000;

    static juce::String toJuceName (std::string_view s) { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); }

    void layout()
    {
        previous_.setBounds (268, 11, 28, 26);
        presetBox_.setBounds (300, 11, 230, 26);
        next_.setBounds (534, 11, 28, 26);
        save_.setBounds (568, 11, 54, 26);
        undo_.setBounds (660, 11, 56, 26);
        redo_.setBounds (720, 11, 56, 26);
        a_.setBounds (788, 11, 32, 26);
        b_.setBounds (824, 11, 32, 26);
        bypass_.setBounds (904, 11, 74, 26);
        crossover_.setBounds (0, kHeaderHeight, CrossoverView::kWidth, CrossoverView::kHeight);
        transfer_.setBounds (CrossoverView::kWidth, kHeaderHeight, TransferView::kWidth, TransferView::kHeight);
        for (std::size_t b = 0; b < p::kBands; ++b)
            bands_[b]->setBounds (static_cast<int> (b) * kPanelWidth, kBandsTop,
                                  b + 1 == p::kBands ? kWidth - 2 * kPanelWidth : kPanelWidth, kBandsHeight);
        source_.setBounds (12, kBottomTop + 30, 100, 24);
        targets_[0].setBounds (12, kBottomTop + 60, 48, 24);
        targets_[1].setBounds (64, kBottomTop + 60, 48, 24);
        statusLabel_.setBounds (12, kBottomTop + 86, 190, 18);
        for (int i = 0; i < 4; ++i)
            knobs_[static_cast<std::size_t> (i)]->setBounds (170 + i * 80, kBottomTop + 14, 76, kKnobHeight + 8);
        autoGain_.setBounds (514, kBottomTop + 30, 110, 24);
        quality_.setBounds (514, kBottomTop + 80, 110, 24);
        for (int i = 4; i < 8; ++i)
            knobs_[static_cast<std::size_t> (i)]->setBounds (642 + (i - 4) * 88, kBottomTop + 14, 84, kKnobHeight + 8);
        mixLock_.setBounds (642 + 2 * 88 + 2, kBottomTop + 10, 80, 20);
    }

    void fillPresets()
    {
        auto& store = processor_.getPresets().store();
        presetBox_.clear (juce::dontSendNotification);
        presetBox_.addSectionHeading (strings::kFactory);
        bool user = false;
        listed_ = store.size();
        for (int i = 0; i < listed_; ++i)
        {
            if (! user && ! store.isFactory (i))
            {
                user = true;
                presetBox_.addSectionHeading (strings::kUser);
            }
            presetBox_.addItem (store.get (i).name, i + 1);
        }
        presetBox_.addSeparator();
        presetBox_.addItem (strings::kDelete, kDeleteId);
    }

    void showSave()
    {
        auto& presets = processor_.getPresets();
        dialog_ = std::make_unique<juce::AlertWindow> (strings::kSaveTitle, strings::kSaveMessage,
                                                       juce::MessageBoxIconType::NoIcon, this);
        dialog_->setLookAndFeel (&getLookAndFeel());
        const int current = presets.currentIndex();
        dialog_->addTextEditor ("name", current >= 0 && ! presets.store().isFactory (current) ? presets.currentName() : juce::String());
        dialog_->addButton (strings::kSave, 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog_->addButton (strings::kCancel, 0, juce::KeyPress (juce::KeyPress::escapeKey));
        addAndMakeVisible (*dialog_);
        dialog_->setCentrePosition (kWidth / 2, kHeight / 2);
        dialog_->enterModalState (true, juce::ModalCallbackFunction::create (
            [safe = juce::Component::SafePointer<Content> (this)] (int result)
            {
                if (safe != nullptr && safe->dialog_ != nullptr)
                {
                    const auto name = safe->dialog_->getTextEditorContents ("name");
                    safe->dialog_.reset();
                    if (result == 1)
                        safe->saveAs (name, false);
                }
            }), false);
    }

    // A second Save under the same name overwrites it, after the button says so.
    void saveAs (const juce::String& name, bool overwrite)
    {
        auto& presets = processor_.getPresets();
        auto& store = presets.store();
        const auto values = set_.read();
        const auto error = store.saveUser (name, values, overwrite);
        if (error == PresetStore::Error::nameTaken && ! overwrite)
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withTitle (strings::kSaveTitle)
                                              .withMessage (name)
                                              .withButton (strings::kOverwrite, 1)
                                              .withButton (strings::kCancel, 0)
                                              .withAssociatedComponent (this),
                                          [safe = juce::Component::SafePointer<Content> (this), name] (int result)
                                          {
                                              if (safe != nullptr && result == 1)
                                                  safe->saveAs (name, true);
                                          });
            return;
        }
        if (error != PresetStore::Error::none)
        {
            setHelp ("The preset could not be saved.");
            return;
        }
        const int index = store.indexOfName (name.trim());
        fillPresets();
        if (index >= 0)
        {
            if (overwrite)
                presets.replaced (store.get (index).name, values);
            presets.setCurrent (index);
        }
        refresh();
    }

    void deleteCurrent()
    {
        auto& presets = processor_.getPresets();
        const int current = presets.currentIndex();
        if (current < 0 || presets.store().isFactory (current))
            return;
        const auto name = presets.currentName();
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withTitle (strings::kDelete)
                                          .withMessage (name)
                                          .withButton (strings::kDelete, 1)
                                          .withButton (strings::kCancel, 0)
                                          .withAssociatedComponent (this),
                                      [safe = juce::Component::SafePointer<Content> (this), name] (int result)
                                      {
                                          if (safe == nullptr || result != 1)
                                              return;
                                          auto& session = safe->processor_.getPresets();
                                          const int index = session.store().indexOfName (name);
                                          if (index >= 0 && session.store().remove (index) == PresetStore::Error::none)
                                              session.forget (name);
                                          safe->fillPresets();
                                          safe->refresh();
                                      });
    }

    void showHelp (juce::Component* c)
    {
        for (; c != nullptr && c != this; c = c->getParentComponent())
        {
            if (auto* control = dynamic_cast<ParamControl*> (c))
            {
                const auto i = control->parameterIndex();
                setHelp (i < p::splitLow ? strings::kBandHelp[i % p::kBandFields] : strings::kCommonHelp[i - p::splitLow]);
                return;
            }
            for (auto& band : bands_)
                if (band->isLinkButton (c))
                {
                    setHelp (strings::kLinkHelp);
                    return;
                }
        }
        setHelp (strings::kHelp);
    }

    void setHelp (const char* help)
    {
        if (help_ != help)
        {
            help_ = help;
            repaint (0, kFooterTop, kWidth, kHeight - kFooterTop);
        }
    }

    ContortProcessor& processor_;
    ParameterSet& set_;
    juce::SharedResourcePointer<Fonts> fonts_;
    CrossoverView crossover_;
    TransferView transfer_;
    std::array<std::unique_ptr<BandPanel>, p::kBands> bands_;
    juce::TextButton previous_, next_, save_, undo_, redo_, a_, b_, mixLock_;
    std::array<juce::TextButton, 2> targets_;
    juce::ComboBox presetBox_;
    juce::Label statusLabel_;
    Choice source_;
    Toggle autoGain_;
    Choice quality_;
    Toggle bypass_;
    std::vector<std::unique_ptr<Knob>> knobs_;
    std::unique_ptr<juce::AlertWindow> dialog_;
    const char* help_ = "";
    juce::String status_;
    int listed_ = 0;
};

Editor::Editor (ContortProcessor& owner) : juce::AudioProcessorEditor (owner), owner_ (owner)
{
    setLookAndFeel (&lookAndFeel_);
    setOpaque (true);
    content_ = std::make_unique<Content> (owner);
    addAndMakeVisible (*content_);
    // The sliders built their value labels before joining the editor: rebuild them with its style.
    content_->sendLookAndFeelChange();

    const int saved = owner.getViewState().scalePercent.load();
    const int percent = std::clamp (saved > 0 ? saved : 100, kMinPercent, kMaxPercent);
    setResizable (true, true);
    setResizeLimits (kWidth * kMinPercent / 100, kHeight * kMinPercent / 100,
                     kWidth * kMaxPercent / 100, kHeight * kMaxPercent / 100);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kWidth) / kHeight);
    setSize (kWidth * percent / 100, kHeight * percent / 100);
    opened_ = true;
    startTimerHz (kRefreshHz);
}

Editor::~Editor()
{
    stopTimer();
    content_.reset();
    setLookAndFeel (nullptr);
}

void Editor::timerCallback() { content_->refresh(); }

void Editor::paint (juce::Graphics& g) { g.fillAll (theme::kBackground); }

void Editor::resized()
{
    // A host may ignore the fixed proportions: the whole window stays visible.
    const float scale = std::min (static_cast<float> (getWidth()) / kWidth, static_cast<float> (getHeight()) / kHeight);
    content_->setTransform (juce::AffineTransform::scale (scale));
    if (opened_)
        owner_.getViewState().scalePercent.store (std::clamp (juce::roundToInt (scale * 100.0f), kMinPercent, kMaxPercent));
}

} // namespace contort::ui
