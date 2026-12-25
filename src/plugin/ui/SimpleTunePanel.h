// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The autotune of the simple view: on/off, key and scale, one slider, and the voice being moved.
#pragma once

#include "Buttons.h"
#include "KeyNotice.h"
#include "KeyPicker.h"
#include "PitchDisplay.h"
#include "StrengthSlider.h"

namespace nefes::ui {

class SimpleTunePanel : public juce::Component {
public:
    explicit SimpleTunePanel(UiBridge&);

    void refresh(const Meters&);

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    juce::AudioProcessorValueTreeState& state_;
    Toggle on_;
    KeyMenu key_;
    MenuChoice scale_;
    KeyNotice notice_;
    PitchDisplay display_;
    StrengthSlider strength_;
    juce::Rectangle<int> keyLabel_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SimpleTunePanel)
};

} // namespace nefes::ui
