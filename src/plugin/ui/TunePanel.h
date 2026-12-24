// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The autotune: on/off, key and scale, pitch display, and its knobs.
#pragma once

#include "Buttons.h"
#include "KeyPicker.h"
#include "Knob.h"
#include "PitchDisplay.h"

namespace nefes::ui {

// Asks for a key while autotune is on but still Chromatic.
class KeyPrompt : public juce::Component {
public:
    explicit KeyPrompt(juce::AudioProcessorValueTreeState&);

    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<void()> onDismiss;

private:
    ActionButton major_, minor_, keep_;
};

class TunePanel : public juce::Component {
public:
    explicit TunePanel(UiBridge&);

    void refresh(const Meters&);

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    juce::AudioProcessorValueTreeState& state_;
    Toggle on_;
    KeyPicker key_;
    MenuChoice scale_;
    PitchDisplay display_;
    KeyPrompt prompt_;
    Knob speed_, humanize_, amount_, transpose_, formant_, reference_;
    MenuChoice range_;
    SegmentChoice latency_;
    juce::Rectangle<int> rangeLabel_, latencyLabel_;
    bool chromaticAccepted_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TunePanel)
};

} // namespace nefes::ui
