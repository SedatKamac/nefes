// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Toggle: on/off parameter switch. ActionButton: a plain command.
#pragma once

#include "Texts.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace nefes::ui {

class Toggle : public juce::Button {
public:
    enum class Shape {
        node,       // round switch on the signal line of the chain, no text
        labelled    // switch with its name
    };

    Toggle(juce::AudioProcessorValueTreeState&, ParamId, juce::Colour onColour, Shape);

private:
    void paintButton(juce::Graphics&, bool over, bool down) override;
    void paintNode(juce::Graphics&, bool over) const;
    void paintLabelled(juce::Graphics&, bool over) const;

    const juce::Colour colour_;
    const Shape shape_;
    juce::ButtonParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Toggle)
};

class ActionButton : public juce::Button {
public:
    enum class Style { primary, plain, onSaffron };

    ActionButton(const juce::String& name, const juce::String& tip, Style);

    // A bar that fills the button from the left while something is running. Negative hides it.
    void setProgress(float zeroToOne);

private:
    void paintButton(juce::Graphics&, bool over, bool down) override;

    const Style style_;
    float progress_ = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ActionButton)
};

} // namespace nefes::ui
