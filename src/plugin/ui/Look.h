// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Draws the few stock JUCE widgets the UI uses: menus, tooltips, text fields, scroll bars.
#pragma once

#include "Theme.h"

namespace nefes::ui {

class Look : public juce::LookAndFeel_V4 {
public:
    Look();

    juce::Font getPopupMenuFont() override;
    void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardHeight,
                                   int& width, int& height) override;
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* textColour) override;

    juce::Rectangle<int> getTooltipBounds(const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent) override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;

    juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;

    void drawTextEditorOutline(juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void fillTextEditorBackground(juce::Graphics&, int width, int height, juce::TextEditor&) override;

    int getDefaultScrollbarWidth() override { return 8; }
    void drawScrollbar(juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                       int thumbStart, int thumbSize, bool mouseOver, bool mouseDown) override;

private:
    const juce::SharedResourcePointer<Typefaces> typefaces_;
};

} // namespace nefes::ui
