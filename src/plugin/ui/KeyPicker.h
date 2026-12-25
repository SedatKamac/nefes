// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The twelve keys side by side, coloured like a keyboard. Dots mark the notes of the scale.
#pragma once

#include "Choice.h"

namespace nefes::ui {

class KeyPicker : public ChoiceBase {
public:
    explicit KeyPicker(juce::AudioProcessorValueTreeState&);

    void setScale(int scale);
    void setAttention(bool);

    juce::String getTooltip() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    int itemAt(juce::Point<int>) const override;
    juce::Rectangle<int> keyArea(int) const;

    int scale_ = 0;
    bool attention_ = false;
};

// The same choice as a menu, for the simple view.
class KeyMenu : public MenuChoice {
public:
    explicit KeyMenu(juce::AudioProcessorValueTreeState&);

private:
    juce::String menuLabel(int) const override;
};

} // namespace nefes::ui
