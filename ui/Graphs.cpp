// SPDX-License-Identifier: AGPL-3.0-only
#include "Graphs.h"

#include "Fonts.h"
#include "GraphMaths.h"
#include "UiStrings.h"
#include "Theme.h"
#include "Transfer.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

namespace contort::ui
{
namespace
{
namespace p = contort::params;
using strings::text;

constexpr auto kHz = "Hz";
constexpr auto kGainReduction = "GR ";
constexpr auto kDecibels = " dB";
constexpr auto kLowCutTitle = "Low / Mid cutoff";
constexpr auto kHighCutTitle = "Mid / High cutoff";
constexpr auto kSpectraTitle = "Input and output spectra";
constexpr auto kTransferTitle = "Transfer curve";
constexpr auto kBandTitle = " band";
constexpr auto kSeparator = " \xc2\xb7 ";

const juce::Colour kSectionBorder { 0xff373b3d };

// Geometry of docs/ui/studio.html, in pixels at 100 %.
constexpr int kPadding = 14;
constexpr int kPlotTop = 44, kPlotHeight = 174;
constexpr int kZoneTop = 10, kZoneBottomMargin = 24; // inside the crossover plot
constexpr int kGridTop = 33;
constexpr int kGrab = 10; // on each side of a cutoff
constexpr float kSpectrumTop = 34.0f, kSpectrumBottomMargin = 26.0f;
constexpr int kColumnWidth = 2;
constexpr int kColumns = (CrossoverView::kWidth - 2 * kPadding) / kColumnWidth + 1;

constexpr int kFftOrder = 12;
constexpr std::size_t kFftSize = std::size_t { 1 } << kFftOrder;
constexpr std::size_t kBins = kFftSize / 2 + 1;
constexpr float kSpectrumReleaseDb = 2.5f, kReductionReleaseDb = 1.5f; // per refresh

void drawText (juce::Graphics& g, const juce::String& value, juce::Rectangle<float> area,
               const juce::Font& font, juce::Colour colour, juce::Justification justification)
{
    g.setColour (colour);
    g.setFont (font);
    g.drawText (value, area, justification, false);
}

void drawFocusRing (juce::Graphics& g, const juce::Component& c)
{
    if (! c.hasKeyboardFocus (false))
        return;
    g.setColour (theme::kFocusRing);
    g.drawRect (c.getLocalBounds(), 2);
}

double parameterValue (const ContortProcessor& processor, std::size_t index)
{
    auto& processorRef = const_cast<ContortProcessor&> (processor); // the accessor is not const
    return p::sanitise (p::kAll[index], processorRef.getParameterSet().get (index));
}

bool isFine (const juce::ModifierKeys& mods) { return mods.isShiftDown(); }

// -1, +1 for the arrow keys, 0 for any other key.
int arrowDirection (const juce::KeyPress& key, bool horizontal)
{
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown())
        return 0;
    if (key.isKeyCode (juce::KeyPress::upKey) || (horizontal && key.isKeyCode (juce::KeyPress::rightKey)))
        return 1;
    if (key.isKeyCode (juce::KeyPress::downKey) || (horizontal && key.isKeyCode (juce::KeyPress::leftKey)))
        return -1;
    return 0;
}

// What the fields and handles need to know about one cutoff.
struct Cutoff
{
    ContortProcessor& processor;
    std::size_t index;

    double effective() const
    {
        const double high = parameterValue (processor, p::splitHigh);
        return index == p::splitHigh ? high
                                     : graph::effectiveLowHz (parameterValue (processor, p::splitLow), high);
    }

    void write (double hz) const { processor.getParameterSet().write (index, hz); }
    void reset() const { write (p::kAll[index].def); }
    void nudge (int direction, bool fine) const { write (graph::nudgedHz (effective(), direction, fine)); }
};

// Entry in whole hertz. Return or leaving the field commits, Escape reverts, up and down step.
class HzField final : public juce::TextEditor
{
public:
    HzField (Cutoff c, const Fonts& fonts, const char* title, std::function<void()> changed)
        : cutoff (c), onWrite (std::move (changed))
    {
        setTitle (juce::String (title) + ", " + kHz);
        setInputRestrictions (5, "0123456789");
        setSelectAllWhenFocused (true);
        setJustification (juce::Justification::centredRight);
        setFont (fonts.regular (theme::kFontBodyPx));
        setColour (backgroundColourId, theme::kButtonFill);
        setColour (textColourId, theme::kText);
        setColour (outlineColourId, theme::kOutline);
        setColour (focusedOutlineColourId, theme::kFocusRing);
        setColour (highlightColourId, theme::kBandFillActive);
        setColour (highlightedTextColourId, theme::kText);
    }

    // Follows the parameter, unless the user is in the middle of typing.
    void sync()
    {
        if (hasKeyboardFocus (true) && getText() != shown)
            return;
        show();
    }

    void close() noexcept { closing = true; }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int direction = arrowDirection (key, false);
        if (direction == 0)
            return juce::TextEditor::keyPressed (key);
        commit();
        cutoff.nudge (direction, isFine (key.getModifiers()));
        written();
        return true;
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        cutoff.reset();
        written();
    }

    void returnPressed() override { commit(); }

    void escapePressed() override
    {
        show();
        selectAll();
    }

    void focusLost (FocusChangeType cause) override
    {
        juce::TextEditor::focusLost (cause);
        if (! closing)
            commit();
    }

private:
    void show()
    {
        const auto value = juce::String (juce::roundToInt (cutoff.effective()));
        if (value != getText())
        {
            setText (value, false);
            if (hasKeyboardFocus (true))
                selectAll();
        }
        shown = value;
    }

    void commit()
    {
        const auto typed = getText();
        if (typed == shown)
            return;
        if (typed.isNotEmpty())
            cutoff.write (typed.getIntValue());
        written();
    }

    void written()
    {
        show();
        selectAll();
        onWrite();
    }

    Cutoff cutoff;
    std::function<void()> onWrite;
    juce::String shown;
    bool closing = false;
};

// The vertical line of one cutoff: drag, arrows, double click.
class Handle final : public juce::Component
{
public:
    Handle (Cutoff c, const char* title, std::function<void()> changed) : cutoff (c), onWrite (std::move (changed))
    {
        setTitle (title);
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    }

    // Ends an open drag: the gesture must not outlive the editor.
    void release()
    {
        if (dragging)
        {
            dragging = false;
            cutoff.processor.getParameterSet().endGesture (cutoff.index);
        }
    }

    void paint (juce::Graphics& g) override
    {
        const float centre = static_cast<float> (getWidth()) * 0.5f;
        g.setColour (theme::kText);
        g.fillRect (centre - 0.75f, 0.0f, 1.5f, static_cast<float> (getHeight()));
        g.fillRect (centre - 5.0f, 0.0f, 10.0f, 8.0f);
        drawFocusRing (g, *this);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        lastX = e.getEventRelativeTo (getParentComponent()).position.x;
        dragX = static_cast<float> (getX()) + static_cast<float> (getWidth()) * 0.5f;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* parent = getParentComponent();
        const float x = e.getEventRelativeTo (parent).position.x;
        const float delta = x - lastX;
        lastX = x;
        if (juce::exactlyEqual (delta, 0.0f) || ! e.mods.isLeftButtonDown())
            return;

        auto& set = cutoff.processor.getParameterSet();
        if (! dragging)
        {
            dragging = true;
            set.beginGesture (cutoff.index);
        }
        dragX += delta * (isFine (e.mods) ? 0.1f : 1.0f);
        const double width = CrossoverView::kWidth - 2 * kPadding;
        set.set (cutoff.index, std::round (graph::hzAtPosition ((static_cast<double> (dragX) - kPadding) / width)));
        onWrite();
    }

    void mouseUp (const juce::MouseEvent&) override { release(); }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        release();
        cutoff.reset();
        onWrite();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int direction = arrowDirection (key, true);
        if (direction == 0)
            return false;
        if (! dragging)
        {
            cutoff.nudge (direction, isFine (key.getModifiers()));
            onWrite();
        }
        return true;
    }

    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Value final : juce::AccessibilityRangedNumericValueInterface
        {
            explicit Value (Handle& h) : handle (h) {}
            bool isReadOnly() const override { return false; }
            double getCurrentValue() const override { return std::round (handle.cutoff.effective()); }

            void setValue (double value) override
            {
                if (handle.dragging)
                    return;
                handle.cutoff.write (std::round (value));
                handle.onWrite();
            }

            AccessibleValueRange getRange() const override
            {
                const auto& info = p::kAll[handle.cutoff.index];
                return { { info.min, info.max }, 1.0 };
            }

            Handle& handle;
        };

        return std::make_unique<juce::AccessibilityHandler> (
            *this, juce::AccessibilityRole::slider, juce::AccessibilityActions {},
            juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
    }

private:
    Cutoff cutoff;
    std::function<void()> onWrite;
    float lastX = 0.0f, dragX = 0.0f;
    bool dragging = false;
};

// A button that also answers to the space bar.
class KeyButton : public juce::Button
{
public:
    explicit KeyButton (const juce::String& title) : juce::Button (title) { setTitle (title); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.isKeyCode (juce::KeyPress::spaceKey))
        {
            triggerClick();
            return true;
        }
        return juce::Button::keyPressed (key);
    }
};

// Click target of one band; the parent draws the zone itself, under the grid and the spectra.
class Zone final : public KeyButton
{
public:
    using KeyButton::KeyButton;
    void paintButton (juce::Graphics& g, bool, bool) override { drawFocusRing (g, *this); }
};

class SpectraToggle final : public KeyButton
{
public:
    explicit SpectraToggle (const Fonts& f) : KeyButton (strings::text (strings::kInOut)), fonts (f)
    {
        setDescription (kSpectraTitle);
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const bool on = getToggleState();
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (on ? theme::kButtonOn : theme::kButtonFill);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (highlighted ? theme::kFocusRing : theme::kOutline);
        g.drawRoundedRectangle (area, 4.0f, 1.0f);
        drawText (g, getButtonText(), area,
                  on ? fonts.semiBold (theme::kFontBodyPx) : fonts.regular (theme::kFontBodyPx),
                  on ? theme::kButtonOnText : theme::kText, juce::Justification::centred);
        if (hasKeyboardFocus (false))
        {
            g.setColour (theme::kFocusRing);
            g.drawRoundedRectangle (area.reduced (2.0f), 3.0f, 1.0f);
        }
    }

private:
    const Fonts& fonts;
};

juce::Rectangle<int> crossoverPlot()
{
    return { kPadding, kPlotTop, CrossoverView::kWidth - 2 * kPadding, kPlotHeight };
}

float xOfHz (double hz)
{
    const auto plot = crossoverPlot();
    return static_cast<float> (plot.getX() + graph::positionOfHz (hz) * plot.getWidth());
}

} // namespace

//==============================================================================
struct CrossoverView::Impl
{
    // Everything paint() reads besides the spectra; a change means a repaint.
    struct State
    {
        double low = 0, high = 0, requestedLow = 0;
        int selected = 0;
        bool full = false;
        float reduction = 0;

        bool operator== (const State& o) const
        {
            return juce::exactlyEqual (low, o.low) && juce::exactlyEqual (high, o.high)
                   && juce::exactlyEqual (requestedLow, o.requestedLow) && selected == o.selected
                   && full == o.full && juce::exactlyEqual (reduction, o.reduction);
        }
    };

    struct Spectrum
    {
        std::array<float, kFftSize> ring {};
        std::array<float, kColumns> levels {};
        int idle = 0; // refreshes since the last transform

        Spectrum() { levels.fill (graph::kSpectrumFloorDb); }
    };

    // Stops the analysis as soon as the view disappears, even if refresh() is no longer called.
    struct Watcher final : juce::ComponentMovementWatcher
    {
        Watcher (CrossoverView& v, Impl& i) : juce::ComponentMovementWatcher (&v), view (v), impl (i) {}

        using juce::ComponentMovementWatcher::componentMovedOrResized;
        using juce::ComponentMovementWatcher::componentVisibilityChanged;
        void componentMovedOrResized (bool, bool) override {}
        void componentPeerChanged() override { componentVisibilityChanged(); }

        void componentVisibilityChanged() override
        {
            if (! view.isShowing())
                impl.stopAnalysis();
        }

        CrossoverView& view;
        Impl& impl;
    };

    Impl (CrossoverView& v, ContortProcessor& pr)
        : view (v), processor (pr),
          lowField ({ pr, p::splitLow }, *fonts, kLowCutTitle, [this] { update(); }),
          highField ({ pr, p::splitHigh }, *fonts, kHighCutTitle, [this] { update(); }),
          toggle (*fonts),
          zones { { Zone { text (strings::kBandNames[0]) + kBandTitle },
                    Zone { text (strings::kBandNames[1]) + kBandTitle },
                    Zone { text (strings::kBandNames[2]) + kBandTitle } } },
          lowHandle ({ pr, p::splitLow }, kLowCutTitle, [this] { update(); }),
          highHandle ({ pr, p::splitHigh }, kHighCutTitle, [this] { update(); }),
          watcher (v, *this)
    {
        view.setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
        view.setTitle (text (strings::kCrossovers));
        view.addAndMakeVisible (lowField);
        view.addAndMakeVisible (highField);
        view.addAndMakeVisible (toggle);
        for (std::size_t b = 0; b < zones.size(); ++b)
        {
            auto& zone = zones[b];
            zone.setRadioGroupId (1, juce::dontSendNotification);
            zone.setClickingTogglesState (true);
            zone.onClick = [this, b]
            {
                processor.getViewState().selectedBand.store (static_cast<int> (b));
                update();
            };
            view.addAndMakeVisible (zone);
        }
        view.addAndMakeVisible (lowHandle); // above the zones
        view.addAndMakeVisible (highHandle);
        toggle.onClick = [this]
        {
            processor.getViewState().spectrum.store (toggle.getToggleState());
            update();
        };

        for (std::size_t i = 0; i < kFftSize; ++i)
            window[i] = static_cast<float> (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi
                                                                  * static_cast<double> (i) / kFftSize));
    }

    ~Impl()
    {
        lowField.close();
        highField.close();
        lowHandle.release();
        highHandle.release();
        stopAnalysis();
    }

    void stopAnalysis()
    {
        processor.getMeters().analyse.store (false);
        analysing = false;
    }

    // Controls and everything that follows parameters and view state.
    void update()
    {
        State next;
        next.requestedLow = parameterValue (processor, p::splitLow);
        next.high = parameterValue (processor, p::splitHigh);
        next.low = graph::effectiveLowHz (next.requestedLow, next.high);
        next.selected = juce::jlimit (0, 2, processor.getViewState().selectedBand.load());
        next.full = parameterValue (processor, p::duckTarget) >= 0.5;
        next.reduction = parameterValue (processor, p::bypass) >= 0.5 ? 0.0f : reduction;

        lowField.sync();
        highField.sync();
        toggle.setToggleState (processor.getViewState().spectrum.load(), juce::dontSendNotification);
        zones[static_cast<std::size_t> (next.selected)].setToggleState (true, juce::dontSendNotification);
        layoutPlot (next);

        if (! (next == state))
        {
            state = next;
            view.repaint();
        }
    }

    void layoutPlot (const State& s)
    {
        const auto plot = crossoverPlot();
        const int lowX = juce::roundToInt (xOfHz (s.low)), highX = juce::roundToInt (xOfHz (s.high));
        const std::array<int, 4> edges { plot.getX(), lowX, highX, plot.getRight() };
        const int top = plot.getY() + kZoneTop, height = plot.getHeight() - kZoneTop - kZoneBottomMargin;
        for (std::size_t b = 0; b < zones.size(); ++b)
            zones[b].setBounds (edges[b], top, juce::jmax (0, edges[b + 1] - edges[b]), height);
        lowHandle.setBounds (lowX - kGrab, plot.getY() + 6, 2 * kGrab, height + 4);
        highHandle.setBounds (highX - kGrab, plot.getY() + 6, 2 * kGrab, height + 4);
    }

    void refresh()
    {
        auto& meters = processor.getMeters();
        const float taken = meters.reductionDb.exchange (0.0f);
        reduction = std::max (std::isfinite (taken) ? juce::jlimit (0.0f, 36.0f, taken) : 0.0f,
                              reduction - kReductionReleaseDb);
        if (reduction < 0.05f)
            reduction = 0.0f;
        update();
        refreshSpectra();
    }

    void clearSpectra()
    {
        bool changed = false;
        for (auto& s : spectra)
            for (auto& level : s.levels)
            {
                changed = changed || level > graph::kSpectrumFloorDb;
                level = graph::kSpectrumFloorDb;
            }
        if (changed)
            view.repaint (crossoverPlot());
    }

    void refreshSpectra()
    {
        auto& meters = processor.getMeters();
        if (! view.isShowing() || ! processor.getViewState().spectrum.load())
        {
            stopAnalysis();
            clearSpectra();
            return;
        }

        if (! analysing)
        {
            // What is queued, and the half-filled packet behind it, date from before the pause.
            while (meters.fifo.pop (packet)) {}
            meters.analyse.store (true);
            analysing = true;
            discardNext = true;
            filled = 0;
            return;
        }

        const double rate = meters.sampleRate.load();
        if (! juce::exactlyEqual (rate, sampleRate))
        {
            sampleRate = rate;
            filled = 0;
        }

        bool fresh = false;
        for (std::size_t n = 0; n < AnalysisFifo::kPackets && meters.fifo.pop (packet); ++n)
        {
            if (discardNext)
            {
                discardNext = false;
                continue;
            }
            if (filled > 0 && packet.sequence != lastSequence + 1u)
                filled = 0;
            lastSequence = packet.sequence;
            for (std::size_t i = 0; i < AnalysisFifo::kFrames; ++i)
            {
                spectra[0].ring[writeIndex] = packet.input[i];
                spectra[1].ring[writeIndex] = packet.output[i];
                writeIndex = (writeIndex + 1) % kFftSize;
            }
            filled = std::min (kFftSize, filled + AnalysisFifo::kFrames);
            fresh = true;
        }

        // Without new audio (stopped host, or still gathering 4096 samples) the curves fall away.
        bool changed = false;
        for (auto& s : spectra)
            changed = analyse (s, fresh && filled == kFftSize && sampleRate > 0.0) || changed;
        if (changed)
            view.repaint (crossoverPlot());
    }

    bool analyse (Spectrum& s, bool transform)
    {
        std::array<float, kColumns> next;
        next.fill (graph::kSpectrumFloorDb);

        if (transform)
        {
            for (std::size_t i = 0; i < kFftSize; ++i)
            {
                const float sample = s.ring[(writeIndex + i) % kFftSize];
                work[i] = std::isfinite (sample) ? sample * window[i] : 0.0f;
            }
            std::fill (work.begin() + static_cast<std::ptrdiff_t> (kFftSize), work.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (work.data(), true);

            const double binHz = sampleRate / static_cast<double> (kFftSize);
            const double width = crossoverPlot().getWidth();
            for (std::size_t k = 0; k < next.size(); ++k)
            {
                const double x = static_cast<double> (k) * kColumnWidth;
                const double half = 0.5 * kColumnWidth;
                const double first = graph::hzAtPosition ((x - half) / width) / binHz;
                if (first > static_cast<double> (kBins - 1))
                    break; // above Nyquist
                const double last = graph::hzAtPosition ((x + half) / width) / binHz;
                // A full-scale sine reads 0 dB through the Hann window.
                const float amplitude = graph::magnitudeBetween (work.data(), kBins, first, last)
                                        * (4.0f / static_cast<float> (kFftSize));
                next[k] = juce::jlimit (graph::kSpectrumFloorDb, 0.0f,
                                        juce::Decibels::gainToDecibels (amplitude, graph::kSpectrumFloorDb));
            }
        }
        else if (filled == kFftSize && ++s.idle < kIdleRefreshes)
        {
            return false; // large host blocks leave some refreshes empty
        }

        if (transform)
            s.idle = 0;

        bool changed = false;
        for (std::size_t k = 0; k < next.size(); ++k)
        {
            const float level = std::max (next[k], s.levels[k] - kSpectrumReleaseDb);
            if (std::abs (level - s.levels[k]) > 0.2f
                || (level <= graph::kSpectrumFloorDb && s.levels[k] > graph::kSpectrumFloorDb))
            {
                s.levels[k] = level;
                changed = true;
            }
        }
        return changed;
    }

    void paintSpectrum (juce::Graphics& g, const Spectrum& s, juce::Colour colour, float thickness) const
    {
        if (std::all_of (s.levels.begin(), s.levels.end(),
                         [] (float level) { return level <= graph::kSpectrumFloorDb; }))
            return;

        const auto plot = crossoverPlot().toFloat();
        const float top = plot.getY() + kSpectrumTop, bottom = plot.getBottom() - kSpectrumBottomMargin;
        juce::Path path;
        for (std::size_t k = 0; k < s.levels.size(); ++k)
        {
            const float x = std::min (plot.getRight(), plot.getX() + static_cast<float> (k) * kColumnWidth);
            const float y = juce::jmap (s.levels[k], graph::kSpectrumFloorDb, 0.0f, bottom, top);
            if (k == 0)
                path.startNewSubPath (x, y);
            else
                path.lineTo (x, y);
        }
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (thickness));
    }

    void paint (juce::Graphics& g) const
    {
        g.fillAll (theme::kGraphBackground);
        g.setColour (kSectionBorder);
        g.fillRect (view.getWidth() - 1, 0, 1, view.getHeight());

        const auto small = fonts->regular (theme::kFontSmallPx);
        const auto body = fonts->regular (theme::kFontBodyPx);

        // Title row.
        drawText (g, text (strings::kCrossovers).toUpperCase(), { float (kPadding), 12.0f, 160.0f, 24.0f },
                  fonts->semiBold (theme::kFontSmallPx).withExtraKerningFactor (1.6f / theme::kFontSmallPx),
                  theme::kTextSecondary, juce::Justification::centredLeft);
        const auto label = [&] (const juce::String& value, const juce::Component& field, bool before)
        {
            const auto f = field.getBounds().toFloat();
            const auto area = before ? juce::Rectangle<float> (f.getX() - 40.0f, f.getY(), 36.0f, f.getHeight())
                                     : juce::Rectangle<float> (f.getRight() + 4.0f, f.getY(), 24.0f, f.getHeight());
            drawText (g, value, area, body, theme::kText,
                      before ? juce::Justification::centredRight : juce::Justification::centredLeft);
        };
        label (text (strings::kLowCut), lowField, true);
        label (kHz, lowField, false);
        label (text (strings::kHighCut), highField, true);
        label (kHz, highField, false);

        // Zones and their names.
        const auto plot = crossoverPlot().toFloat();
        const float zoneTop = plot.getY() + kZoneTop, zoneBottom = plot.getBottom() - kZoneBottomMargin;
        const std::array<float, 4> edges { plot.getX(), xOfHz (state.low), xOfHz (state.high), plot.getRight() };
        for (int b = 0; b < 3; ++b)
        {
            const auto i = static_cast<std::size_t> (b);
            const bool selected = b == state.selected;
            const juce::Rectangle<float> zone (edges[i], zoneTop, edges[i + 1] - edges[i], zoneBottom - zoneTop);
            g.setColour (selected ? theme::kBandFillActive : theme::kBandFill);
            g.fillRect (zone);

            const auto font = selected ? fonts->semiBold (theme::kFontSmallPx) : small;
            const auto name = text (strings::kBandNames[i]);
            const auto row = zone.withHeight (22.0f).translated (0.0f, 4.0f);
            drawText (g, name, row, font, theme::kText, juce::Justification::centred);
            if (selected)
            {
                // Drawn, not typed: the embedded font may lack the triangle of the mock-up.
                const float x = row.getCentreX() - juce::GlyphArrangement::getStringWidth (font, name) * 0.5f - 11.0f;
                const float y = row.getCentreY();
                juce::Path marker;
                marker.addTriangle (x, y - 4.0f, x + 7.0f, y, x, y + 4.0f);
                g.setColour (theme::kText);
                g.fillPath (marker);
            }

            // Gain reduction of the ducking: 1 px per dB, growing upwards from the zone floor.
            if ((b == 0 || state.full) && state.reduction > 0.0f)
            {
                g.setColour (theme::kReduction);
                g.fillRect (zone.getX(), zoneBottom - 1.0f - state.reduction, zone.getWidth(), 1.0f + state.reduction);
            }
        }
        if (state.reduction > 0.0f)
            drawText (g, kGainReduction + juce::String (state.reduction, 1) + kDecibels,
                      { edges[0] + 4.0f, zoneTop + 24.0f, 90.0f, 16.0f }, small, theme::kReduction,
                      juce::Justification::centredLeft);

        // Grid.
        for (const int hz : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
        {
            const float x = xOfHz (hz);
            g.setColour (theme::kGrid);
            g.fillRect (std::min (x, plot.getRight() - 1.0f), plot.getY() + kGridTop, 1.0f,
                        zoneBottom - plot.getY() - kGridTop);
            const float centre = juce::jlimit (plot.getX() + 12.0f, plot.getRight() - 12.0f, x);
            drawText (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz),
                      { centre - 18.0f, plot.getBottom() - 18.0f, 36.0f, 16.0f }, small, theme::kTextMuted,
                      juce::Justification::centred);
        }

        paintSpectrum (g, spectra[0], theme::kDry, 1.0f);
        paintSpectrum (g, spectra[1], theme::kEffect, 2.0f);

        // The requested low cutoff, when automation has crossed it and the handle shows another.
        if (state.requestedLow - state.low > 0.5)
        {
            const float x = xOfHz (state.requestedLow);
            const float dashes[] { 3.0f, 3.0f };
            g.setColour (theme::kTextMuted);
            g.drawDashedLine ({ x, zoneTop, x, zoneBottom }, dashes, 2, 1.0f);
            juce::Path marker;
            marker.addTriangle (x - 5.0f, plot.getY() + 2.0f, x + 5.0f, plot.getY() + 2.0f, x, zoneTop);
            g.fillPath (marker);
        }
    }

    static constexpr int kIdleRefreshes = 6; // 200 ms at 30 Hz

    CrossoverView& view;
    ContortProcessor& processor;
    juce::SharedResourcePointer<Fonts> fonts;
    HzField lowField, highField;
    SpectraToggle toggle;
    std::array<Zone, 3> zones;
    Handle lowHandle, highHandle;

    State state;
    float reduction = 0.0f;

    juce::dsp::FFT fft { kFftOrder };
    std::array<float, kFftSize> window {};
    std::array<float, 2 * kFftSize> work {};
    std::array<Spectrum, 2> spectra; // input, output
    AnalysisFifo::Packet packet;
    std::size_t writeIndex = 0, filled = 0;
    unsigned lastSequence = 0;
    double sampleRate = 0.0;
    bool analysing = false, discardNext = false;

    Watcher watcher;
};

CrossoverView::CrossoverView (ContortProcessor& processor) : impl_ (std::make_unique<Impl> (*this, processor))
{
    setOpaque (true);
    setSize (kWidth, kHeight);
    impl_->update();
}

CrossoverView::~CrossoverView() = default;

void CrossoverView::refresh() { impl_->refresh(); }
void CrossoverView::paint (juce::Graphics& g) { impl_->paint (g); }

void CrossoverView::resized()
{
    impl_->lowField.setBounds (244, 12, 64, 26);
    impl_->highField.setBounds (380, 12, 64, 26);
    impl_->toggle.setBounds (kWidth - kPadding - 64, 12, 64, 26);
    impl_->layoutPlot (impl_->state);
}

//==============================================================================
struct TransferView::Impl
{
    static constexpr int kSamples = 501;

    struct State
    {
        int band = -1, type = 0;
        double driveDb = 0, character = 0;

        bool operator== (const State& o) const
        {
            return band == o.band && type == o.type && juce::exactlyEqual (driveDb, o.driveDb)
                   && juce::exactlyEqual (character, o.character);
        }
    };

    static juce::Rectangle<float> plot()
    {
        return { float (kPadding), 30.0f, float (TransferView::kWidth - 2 * kPadding), float (kPlotHeight) };
    }

    // x: pre-Drive input from -1 to 1; y: shaper output from -2 to 2.
    static juce::Point<float> toPlot (double x, double y)
    {
        const auto area = plot();
        return { area.getCentreX() + static_cast<float> (x) * area.getWidth() * 0.5f,
                 area.getCentreY() - static_cast<float> (y) * area.getHeight() * 0.25f };
    }

    explicit Impl (ContortProcessor& pr) : processor (pr) {}

    bool update()
    {
        State next;
        next.band = juce::jlimit (0, 2, processor.getViewState().selectedBand.load());
        const auto band = static_cast<std::size_t> (next.band);
        const auto value = [&] (p::BandField f) { return parameterValue (processor, p::bandIndex (band, f)); };
        next.type = static_cast<int> (value (p::BandField::type));
        next.driveDb = value (p::BandField::drive) + parameterValue (processor, p::globalDrive);
        next.character = value (p::BandField::character);

        const auto& meters = processor.getMeters();
        const float in = meters.pointIn[band].load(), out = meters.pointOut[band].load();
        const auto nextPoint = toPlot (std::isfinite (in) ? juce::jlimit (-1.0f, 1.0f, in) : 0.0f,
                                       std::isfinite (out) ? juce::jlimit (-2.0f, 2.0f, out) : 0.0f);

        bool changed = false;
        if (! (next == state))
        {
            state = next;
            buildCurve();
            changed = true;
        }
        if (changed || nextPoint.getDistanceFrom (point) > 0.25f)
        {
            point = nextPoint;
            changed = true;
        }
        return changed;
    }

    void buildCurve()
    {
        const contort::Transfer transfer (static_cast<contort::Type> (state.type), state.driveDb, state.character);
        curve.clear();
        for (int i = 0; i < kSamples; ++i)
        {
            const double x = 2.0 * i / (kSamples - 1) - 1.0;
            // At rest: no band-pass contribution, gate open.
            const auto at = toPlot (x, juce::jlimit (-2.0, 2.0, transfer (x, 0.0, 1.0)));
            if (i == 0)
                curve.startNewSubPath (at);
            else
                curve.lineTo (at);
        }
    }

    juce::String title() const
    {
        return text (strings::kBandNames[static_cast<std::size_t> (state.band)]).toUpperCase() + text (kSeparator)
               + text (p::kTypeNames[static_cast<std::size_t> (state.type)].data());
    }

    juce::String drive() const
    {
        const double shown = std::abs (state.driveDb) < 0.05 ? 0.0 : state.driveDb;
        return juce::String (shown, 1) + kDecibels;
    }

    juce::String character() const { return "Character " + juce::String (state.character, 0) + "%"; }

    const char* footnote() const
    {
        switch (static_cast<contort::Type> (state.type))
        {
            case contort::Type::Fuzz: return strings::kGateOpen;
            case contort::Type::Overdrive: return strings::kBandPassAtRest;
            case contort::Type::Saturation:
            case contort::Type::Distortion: break;
        }
        return strings::kStaticTransfer;
    }

    void paint (juce::Graphics& g) const
    {
        g.fillAll (theme::kGraphBackground);

        const auto small = fonts->regular (theme::kFontSmallPx);
        const auto area = plot();
        const juce::Rectangle<float> header (area.getX(), 10.0f, area.getWidth(), 18.0f);
        const juce::Rectangle<float> footer (area.getX(), area.getBottom() + 4.0f, area.getWidth(), 16.0f);

        drawText (g, title(), header,
                  fonts->semiBold (theme::kFontSmallPx).withExtraKerningFactor (1.6f / theme::kFontSmallPx),
                  theme::kTextSecondary, juce::Justification::centredLeft);
        drawText (g, drive(), header, small, theme::kTextMuted, juce::Justification::centredRight);
        drawText (g, text (strings::kAxes), footer, small, theme::kTextMuted, juce::Justification::centredLeft);
        drawText (g, text (footnote()), footer, small, theme::kTextMuted, juce::Justification::centredRight);

        g.setColour (theme::kGrid);
        g.fillRect (area.getX(), area.getCentreY() - 0.5f, area.getWidth(), 1.0f);
        g.fillRect (area.getCentreX() - 0.5f, area.getY(), 1.0f, area.getHeight());

        const float dashes[] { 4.0f, 4.0f };
        g.setColour (theme::kTextSecondary);
        g.drawDashedLine ({ toPlot (-1.0, -1.0), toPlot (1.0, 1.0) }, dashes, 2, 1.0f);

        g.setColour (theme::kEffect);
        g.strokePath (curve, juce::PathStrokeType (2.0f));

        g.setColour (theme::kReduction);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (point));
    }

    ContortProcessor& processor;
    juce::SharedResourcePointer<Fonts> fonts;
    State state;
    juce::Path curve;
    juce::Point<float> point;
};

TransferView::TransferView (ContortProcessor& processor) : impl_ (std::make_unique<Impl> (processor))
{
    setOpaque (true);
    setSize (kWidth, kHeight);
    setTitle (kTransferTitle);
    refresh();
}

TransferView::~TransferView() = default;

void TransferView::refresh()
{
    const int band = impl_->state.band, type = impl_->state.type;
    const double drive = impl_->state.driveDb;
    const double character = impl_->state.character;
    if (! impl_->update())
        return;
    // Screen readers get what the title row shows; the moving point is not worth announcing.
    if (band != impl_->state.band || type != impl_->state.type || ! juce::exactlyEqual (drive, impl_->state.driveDb)
        || ! juce::exactlyEqual (character, impl_->state.character))
        setDescription (impl_->title() + ", " + impl_->drive() + ", " + impl_->character() + ", "
                        + text (impl_->footnote()));
    repaint();
}

void TransferView::paint (juce::Graphics& g) { impl_->paint (g); }

} // namespace contort::ui
