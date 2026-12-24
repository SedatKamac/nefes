// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "StyleList.h"

namespace nefes::ui {
namespace {

constexpr int kRowHeight = 28, kTitleHeight = 28;

const Style* styleAt(int row)
{
    const auto& all = styles();
    return juce::isPositiveAndBelow(row, static_cast<int>(all.size())) ? &all[static_cast<std::size_t>(row)] : nullptr;
}

} // namespace

StyleList::StyleList(UiBridge& bridge) : bridge_(bridge)
{
    setTitle(tr("Stiller"));
    current_ = bridge_.currentStyleId();
    edited_ = bridge_.isStyleEdited();
    list_.setModel(this);
    list_.setTitle(tr("Stiller"));
    list_.setRowHeight(kRowHeight);
    list_.setColour(juce::ListBox::backgroundColourId, colour::ground);
    list_.setColour(juce::ListBox::outlineColourId, colour::ground);
    addAndMakeVisible(list_);
}

StyleList::~StyleList() { list_.setModel(nullptr); }

void StyleList::refresh()
{
    const auto id = bridge_.currentStyleId();
    const bool edited = bridge_.isStyleEdited();
    if (id == current_ && edited == edited_) return;
    current_ = id;
    edited_ = edited;
    list_.updateContent();
    list_.repaint();
}

void StyleList::paint(juce::Graphics& g)
{
    drawText(g, tr("Stiller"), getLocalBounds().removeFromTop(kTitleHeight).withTrimmedLeft(10), colour::text,
             size::section, juce::Justification::centredLeft, true);
}

void StyleList::resized() { list_.setBounds(getLocalBounds().withTrimmedTop(kTitleHeight)); }

int StyleList::getNumRows() { return static_cast<int>(styles().size()); }

void StyleList::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    const auto* style = styleAt(row);
    if (style == nullptr) return;
    const juce::Rectangle<int> area(0, 0, width, height);
    const bool isCurrent = current_ == style->id;
    if (isCurrent) {
        g.setColour(colour::raised);
        g.fillRect(area);
        g.setColour(colour::saffron);
        g.fillRect(area.withWidth(4));
    }

    auto textArea = area.withTrimmedLeft(10).withTrimmedRight(4);
    if (isCurrent && edited_) {
        drawText(g, tr("düzenlendi"), textArea.removeFromBottom(12).translated(0, -1), colour::saffron, size::axis);
        textArea.removeFromTop(1);
    }
    drawText(g, tr(style->name), textArea, isCurrent ? colour::text : colour::soft, size::body,
             juce::Justification::centredLeft, isCurrent);
    if (selected && showsFocus(list_)) drawFocusRing(g, area.toFloat());
}

void StyleList::apply(int row)
{
    if (const auto* style = styleAt(row)) bridge_.applyStyle(style->id);
    refresh();
}

void StyleList::listBoxItemClicked(int row, const juce::MouseEvent&) { apply(row); }
void StyleList::returnKeyPressed(int row) { apply(row); }

juce::String StyleList::getTooltipForRow(int row)
{
    const auto* style = styleAt(row);
    return style != nullptr ? tr(style->descriptionTr) : juce::String();
}

juce::String StyleList::getNameForRow(int row)
{
    const auto* style = styleAt(row);
    if (style == nullptr) return {};
    auto name = tr(style->name);
    if (current_ == style->id) name << (edited_ ? tr(", seçili, düzenlendi") : tr(", seçili"));
    return name;
}

} // namespace nefes::ui
