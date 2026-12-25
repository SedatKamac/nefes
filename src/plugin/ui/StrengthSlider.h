// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Retune Speed for people who do not know the term: from natural on the left to robotic on the right.
// The parameter counts milliseconds, so the slider runs against it.
#pragma once

#include "Texts.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace nefes::ui {

class StrengthSlider : public juce::Slider {
public:
    // Moving the slider while autotune is off calls `turnOn` first.
    StrengthSlider(juce::AudioProcessorValueTreeState&, std::function<void()> turnOn);

    void setDimmed(bool);

    juce::Rectangle<int> trackArea() const;   // where the pointer counts; Look asks for it

    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    double proportionOfLengthToValue(double p) override { return juce::Slider::proportionOfLengthToValue(1.0 - p); }
    double valueToProportionOfLength(double v) override { return 1.0 - juce::Slider::valueToProportionOfLength(v); }
    void startedDragging() override;   // every gesture of the user, also wheel and keys
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

private:
    void moveTo(double proportion);

    std::function<void()> turnOn_;
    bool dimmed_ = false;
    juce::SliderParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StrengthSlider)
};

} // namespace nefes::ui
