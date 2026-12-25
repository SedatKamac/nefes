// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Look.h"

#include "StrengthSlider.h"

namespace nefes::ui {
namespace {

constexpr float kTooltipWidth = 280.0f;
constexpr int kTooltipPadding = 9, kTooltipGap = 5;
constexpr int kLargestAnchor = 130;   // around bigger components the tip follows the pointer
constexpr int kListColumn = 40;

juce::TextLayout layoutTooltip(const juce::String& text)
{
    juce::AttributedString s;
    s.setWordWrap(juce::AttributedString::byWord);
    s.setLineSpacing(2.0f);
    s.append(text, font(size::body), colour::ink);
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths(s, kTooltipWidth);
    return layout;
}

} // namespace

Look::Look()
{
    setDefaultSansSerifTypeface(typefaces_->regular);
    setColour(juce::PopupMenu::backgroundColourId, colour::raised);
    setColour(juce::TextEditor::textColourId, colour::text);
    setColour(juce::TextEditor::highlightColourId, colour::saffron);
    setColour(juce::TextEditor::highlightedTextColourId, colour::ink);
    setColour(juce::CaretComponent::caretColourId, colour::saffron);
}

juce::Font Look::getPopupMenuFont() { return font(size::prompt - 2.0f); }

void Look::getIdealPopupMenuItemSize(const juce::String& text, bool, int, int& width, int& height)
{
    height = 30;
    width = juce::GlyphArrangement::getStringWidthInt(getPopupMenuFont(), text) + 52;
}

void Look::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.fillAll(colour::raised);
    g.setColour(colour::track);
    g.drawRect(0, 0, width, height);
}

void Look::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool, bool, bool isHighlighted,
                             bool isTicked, bool, const juce::String& text, const juce::String&,
                             const juce::Drawable*, const juce::Colour*)
{
    if (isHighlighted) {
        g.setColour(colour::hover);
        g.fillRect(area.reduced(1, 0));
    }
    if (isTicked) {
        g.setColour(colour::saffron);
        g.fillRect(area.withWidth(4).translated(1, 0).reduced(0, 4));
    }
    drawText(g, text, area.withTrimmedLeft(16), isTicked ? colour::saffron : colour::text,
             size::prompt - 2.0f, juce::Justification::centredLeft, isTicked);
}

juce::Rectangle<int> Look::getTooltipBounds(const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const auto layout = layoutTooltip(tip);
    const int w = juce::roundToInt(std::ceil(layout.getWidth())) + 2 * kTooltipPadding;
    const int h = juce::roundToInt(std::ceil(layout.getHeight())) + 2 * kTooltipPadding;
    // Next to the control instead of at the pointer, so the control and its row stay readable.
    auto anchor = juce::Rectangle<int>(pos.x, pos.y, 1, 1).expanded(8);
    if (const auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse())
        if (const auto* canvas = under->findParentComponentOfClass<Canvas>()) {
            const auto area = canvas->getLocalArea(under, under->getLocalBounds());
            if (area.getHeight() <= kLargestAnchor && area.contains(pos)) anchor = area;
        }

    const bool isWideRow = anchor.getX() < kListColumn && anchor.getWidth() > anchor.getHeight() * 3;
    if (isWideRow && anchor.getRight() < parent.getCentreX())   // a style: keep the list free
        return juce::Rectangle<int>(anchor.getRight() + kTooltipGap, anchor.getY(), w, h).constrainedWithin(parent);

    const int x = (anchor.getWidth() > w ? pos.x : anchor.getCentreX()) - w / 2;
    const int above = anchor.getY() - kTooltipGap - h, below = anchor.getBottom() + kTooltipGap;
    const bool useAbove = above >= parent.getY() && (pos.y > parent.getCentreY() || below + h > parent.getBottom());
    return juce::Rectangle<int>(x, useAbove ? above : below, w, h).constrainedWithin(parent);
}

void Look::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
{
    g.fillAll(colour::paper);
    layoutTooltip(text).draw(g, juce::Rectangle<int>(width, height).reduced(kTooltipPadding).toFloat());
}

juce::Slider::SliderLayout Look::getSliderLayout(juce::Slider& slider)
{
    if (const auto* strength = dynamic_cast<const StrengthSlider*>(&slider)) return {strength->trackArea(), {}};
    return LookAndFeel_V4::getSliderLayout(slider);
}

void Look::fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour(editor.findColour(juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), size::corner);
}

void Look::drawTextEditorOutline(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (! editor.hasKeyboardFocus(true)) return;
    g.setColour(colour::saffron);
    g.drawRoundedRectangle(juce::Rectangle<int>(width, height).toFloat().reduced(1.0f), size::corner, 2.0f);
}

void Look::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                         int thumbStart, int thumbSize, bool mouseOver, bool mouseDown)
{
    const auto thumb = vertical ? juce::Rectangle<int>(x, thumbStart, width, thumbSize)
                                : juce::Rectangle<int>(thumbStart, y, thumbSize, height);
    g.setColour(mouseOver || mouseDown ? colour::soft : colour::track);
    g.fillRoundedRectangle(thumb.toFloat().reduced(2.0f), 2.0f);
}

} // namespace nefes::ui
