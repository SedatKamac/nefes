// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Toggle: on/off parameter switch. ActionButton: a plain command. PairSwitch: one of two.
#pragma once

#include "Texts.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace nefes::ui {

// The pill shape of every labelled on/off switch.
void drawSwitch(juce::Graphics&, juce::Rectangle<int> area, bool on, bool over, juce::Colour onColour);

class Toggle : public juce::Button {
public:
    enum class Shape {
        node,       // round switch on the signal line of the chain, no text
        labelled,   // switch with its name
        plain       // switch alone, under a control that carries the name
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

// Two names side by side, the active one filled. A click anywhere changes over.
class PairSwitch : public juce::Button {
public:
    enum class Weight { choice, quiet };   // saffron, or grey where it is not a decision about the sound

    PairSwitch(const juce::String& first, const juce::String& second, const juce::String& title,
               const juce::String& tip, Weight);

private:
    void paintButton(juce::Graphics&, bool over, bool down) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    const juce::StringArray names_;
    const Weight weight_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PairSwitch)
};

// A small cross that puts a notice away.
class CloseButton : public juce::Button {
public:
    CloseButton(const juce::String& title, const juce::String& tip);

    void setInk(juce::Colour);

private:
    void paintButton(juce::Graphics&, bool over, bool down) override;

    juce::Colour ink_ = colour::text;
};

} // namespace nefes::ui
