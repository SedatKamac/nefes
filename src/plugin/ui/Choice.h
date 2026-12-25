// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Controls for choice parameters. ChoiceBase has the behaviour (attachment, keys, wheel,
// accessibility); the subclasses only draw and hit-test.
#pragma once

#include "Texts.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

namespace nefes::ui {

class ChoiceBase : public juce::Component, public juce::SettableTooltipClient {
public:
    ChoiceBase(juce::AudioProcessorValueTreeState&, ParamId);

    int index() const { return index_; }
    void select(int index);
    std::function<void()> onUserChange;   // after a choice made here, not after automation

    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void enablementChanged() override { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

protected:
    virtual juce::String menuLabel(int i) const { return labels_[i]; }
    virtual void activate() {}                                      // Enter
    virtual int itemAt(juce::Point<int>) const { return 0; }        // -1 outside every item

    const juce::StringArray labels_;
    int hovered_ = -1;

private:
    class ValueInterface;

    int index_ = 0;
    juce::ParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChoiceBase)
};

// Shows the current value and opens a menu.
class MenuChoice : public ChoiceBase {
public:
    using ChoiceBase::ChoiceBase;

    void setProminent(bool);   // larger text
    void setAttention(bool);   // saffron outline: this needs a decision

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void activate() override;

    bool prominent_ = false, attention_ = false;
};

// All values side by side, for two to four short names.
class SegmentChoice : public ChoiceBase {
public:
    using ChoiceBase::ChoiceBase;

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    int itemAt(juce::Point<int>) const override;
    juce::Rectangle<int> segment(int) const;
};

} // namespace nefes::ui
