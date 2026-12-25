// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Views.h"

namespace nefes::ui {
namespace {

constexpr int kGap = 6;
constexpr int kStylesWidth = 168, kIoWidth = 82;
constexpr int kChainHeight = 254;
constexpr int kSimpleRow = 40, kSimpleStylesWidth = 178, kSimpleDialsHeight = 212;
constexpr int kAdvancedRow = 28;

} // namespace

SimpleView::SimpleView(UiBridge& bridge)
    : styles_(bridge, kSimpleRow), tune_(bridge), dials_(bridge.parameters()), io_(bridge)
{
    int order = 0;   // Tab goes through the sound first; by position the levels would come before the dials
    for (auto* c : std::initializer_list<juce::Component*> {&styles_, &tune_, &dials_, &io_}) {
        addAndMakeVisible(*c);
        c->setExplicitFocusOrder(++order);
    }
}

void SimpleView::refresh(const Meters& meters)
{
    styles_.refresh();
    tune_.refresh(meters);
    dials_.refresh();
    io_.refresh(meters);
}

void SimpleView::resized()
{
    auto area = getLocalBounds().reduced(size::margin, 0).withTrimmedBottom(size::margin);
    styles_.setBounds(area.removeFromLeft(kSimpleStylesWidth));
    area.removeFromLeft(kGap);
    io_.setBounds(area.removeFromRight(kIoWidth));
    area.removeFromRight(kGap);
    dials_.setBounds(area.removeFromBottom(kSimpleDialsHeight));
    area.removeFromBottom(kGap);
    tune_.setBounds(area);
}

AdvancedView::AdvancedView(UiBridge& bridge) : styles_(bridge, kAdvancedRow), tune_(bridge), io_(bridge), chain_(bridge)
{
    for (auto* c : std::initializer_list<juce::Component*> {&styles_, &tune_, &io_, &chain_}) addAndMakeVisible(*c);
}

void AdvancedView::refresh(const Meters& meters)
{
    styles_.refresh();
    tune_.refresh(meters);
    io_.refresh(meters);
    chain_.refresh(meters);
}

void AdvancedView::resized()
{
    auto area = getLocalBounds().reduced(size::margin, 0);
    chain_.setBounds(area.removeFromBottom(kChainHeight));
    area.removeFromBottom(kGap);
    styles_.setBounds(area.removeFromLeft(kStylesWidth));
    area.removeFromLeft(kGap);
    io_.setBounds(area.removeFromRight(kIoWidth));
    area.removeFromRight(kGap);
    tune_.setBounds(area);
}

} // namespace nefes::ui
