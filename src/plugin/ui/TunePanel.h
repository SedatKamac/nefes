// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The autotune: on/off, key and scale, pitch display, and its knobs.
#pragma once

#include "Buttons.h"
#include "KeyNotice.h"
#include "KeyPicker.h"
#include "Knob.h"
#include "PitchDisplay.h"

namespace nefes::ui {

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
    KeyNotice notice_;
    Knob speed_, humanize_, amount_, transpose_, formant_, reference_;
    MenuChoice range_;
    SegmentChoice latency_;
    juce::Rectangle<int> rangeLabel_, latencyLabel_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TunePanel)
};

} // namespace nefes::ui
