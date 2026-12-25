// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The built-in styles. The applied one is marked, and tagged once a knob differs from it.
#pragma once

#include "Theme.h"

#include "plugin/UiBridge.h"

namespace nefes::ui {

class StyleList : public juce::Component, private juce::ListBoxModel {
public:
    StyleList(UiBridge&, int rowHeight);
    ~StyleList() override;

    void refresh();   // once per UI frame

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    void returnKeyPressed(int row) override;
    juce::String getTooltipForRow(int row) override;
    juce::String getNameForRow(int row) override;
    juce::MouseCursor getMouseCursorForRow(int) override { return juce::MouseCursor::PointingHandCursor; }

    void apply(int row);

    UiBridge& bridge_;
    juce::String current_;
    bool edited_ = false;
    juce::ListBox list_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StyleList)
};

} // namespace nefes::ui
