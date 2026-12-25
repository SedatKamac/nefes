// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The five large dials of the simple view, and the reverb that steps back by itself.
// One dial is one parameter. Its switch is the module's own on/off.
#pragma once

#include "Buttons.h"
#include "Knob.h"

#include <memory>
#include <vector>

namespace nefes::ui {

// On while Reverb Duck is above zero. Switching it on again brings back the last amount.
class DuckSwitch : public juce::Button {
public:
    explicit DuckSwitch(juce::AudioProcessorValueTreeState&);

private:
    void paintButton(juce::Graphics&, bool over, bool down) override;

    float lastAmount_;
    juce::ParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DuckSwitch)
};

class SimpleDials : public juce::Component {
public:
    explicit SimpleDials(juce::AudioProcessorValueTreeState&);

    void refresh();   // once per UI frame

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Dial {
        ParamId module;
        std::unique_ptr<Knob> knob;
        std::unique_ptr<Toggle> on;   // empty where a switch would turn off more than the dial says
    };

    juce::AudioProcessorValueTreeState& state_;
    std::vector<Dial> dials_;
    DuckSwitch duck_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SimpleDials)
};

} // namespace nefes::ui
