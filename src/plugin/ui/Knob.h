// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Rotary control bound to one continuous parameter.
// Drag vertically (Shift: fine), wheel, double-click for the default, click the value or
// press Enter to type, arrow keys, Page Up/Down, Home/End, Delete for the default.
#pragma once

#include "Texts.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

namespace nefes::ui {

class Knob : public juce::Component, public juce::SettableTooltipClient {
public:
    Knob(juce::AudioProcessorValueTreeState&, ParamId, juce::Colour valueColour, bool isHero = false);
    ~Knob() override;

    // A dimmed knob belongs to a switched-off module. It still works.
    void setDimmed(bool);

    // Other words for the same parameter. Turning the knob while it is dimmed calls `turnOn` first,
    // and until then it reads "Kapalı" instead of its value.
    void setSimple(const ControlText&, std::function<void()> turnOn);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    void enablementChanged() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    class ValueInterface;

    void onParameter(float value);
    void setProportion(float proportion);   // one complete gesture
    void setValue(float value);
    void resetToDefault();
    void openEditor();
    void closeEditor(bool accept);
    void wakeModule();
    juce::String valueText() const;
    float proportion() const { return parameter_.convertTo0to1(value_); }

    juce::RangedAudioParameter& parameter_;
    const ParamId id_;
    const juce::Colour colour_;
    const bool hero_;
    ControlText text_;
    std::function<void()> turnOn_;

    float value_ = 0.0f;
    float dragProportion_ = 0.0f;
    int lastDragY_ = 0;
    bool dragging_ = false, dragStartedOnValue_ = false, hovered_ = false, dimmed_ = false;

    juce::Rectangle<int> labelArea_, dialArea_, valueArea_;
    std::unique_ptr<juce::TextEditor> editor_;
    juce::ParameterAttachment attachment_;   // last: stops callbacks before anything else goes

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Knob)
};

} // namespace nefes::ui
