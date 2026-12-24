// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "MainView.h"

namespace nefes::ui {
namespace {

constexpr int kPromptHeight = 88, kChainTop = 406;
constexpr int kStylesWidth = 168, kIoWidth = 82, kGap = 6;
constexpr int kTooltipDelayMs = 1000;

} // namespace

MainView::MainView(UiBridge& bridge)
    : bridge_(bridge), prompt_(bridge), styles_(bridge), tune_(bridge), io_(bridge), chain_(bridge),
      tooltips_(&canvas_, kTooltipDelayMs)
{
    setTitle("Nefes");
    setOpaque(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    canvas_.setLookAndFeel(&look_);
    addAndMakeVisible(canvas_);
    for (auto* c : std::initializer_list<juce::Component*> {&prompt_, &styles_, &tune_, &io_, &chain_})
        canvas_.addAndMakeVisible(*c);

    canvas_.setBounds(0, 0, kDesignWidth, kDesignHeight);
    auto area = canvas_.getLocalBounds();
    auto chainArea = area.withTop(kChainTop).reduced(size::margin, 0);
    chain_.setBounds(chainArea);
    area = area.withBottom(kChainTop - kGap);
    prompt_.setBounds(area.removeFromTop(kPromptHeight));
    area.reduce(size::margin, 0);
    styles_.setBounds(area.removeFromLeft(kStylesWidth));
    area.removeFromLeft(kGap);
    io_.setBounds(area.removeFromRight(kIoWidth));
    area.removeFromRight(kGap);
    tune_.setBounds(area);

    timerCallback();
    startTimerHz(kFramesPerSecond);
    setSize(kDesignWidth, kDesignHeight);
}

MainView::~MainView()
{
    stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();
    canvas_.setLookAndFeel(nullptr);
}

void MainView::paint(juce::Graphics& g) { g.fillAll(colour::ground); }

void MainView::resized()
{
    const float scale = juce::jmin(static_cast<float>(getWidth()) / static_cast<float>(kDesignWidth),
                                   static_cast<float>(getHeight()) / static_cast<float>(kDesignHeight));
    const float x = (static_cast<float>(getWidth()) - static_cast<float>(kDesignWidth) * scale) * 0.5f;
    canvas_.setTransform(juce::AffineTransform::scale(scale).translated(x, 0.0f));
}

void MainView::timerCallback()
{
    const auto meters = bridge_.meters();
    prompt_.refresh();
    styles_.refresh();
    tune_.refresh(meters);
    io_.refresh(meters);
    chain_.refresh(meters);
}

} // namespace nefes::ui
