// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"

namespace nefes {
namespace {

constexpr int kSettleMs = 400;
constexpr int kRoundingSlack = 3;   // pixels

} // namespace

NefesEditor::NefesEditor(juce::AudioProcessor& p, UiBridge& bridge) : AudioProcessorEditor(p), view_(bridge)
{
    addAndMakeVisible(view_);
    setResizable(true, true);
    view_.onDesignSizeChanged = [this] {
        fitWindow();
        startTimer(kSettleMs);
    };
    fitWindow();
    settling_ = false;
}

void NefesEditor::fitWindow()
{
    using ui::MainView;
    settling_ = true;
    const auto design = view_.designSize();
    double scale = scale_;
    if (isShowing())   // the bigger view must not run off the screen
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds()))
            scale = juce::jlimit(MainView::kMinScale, juce::jmax(MainView::kMinScale, scale), juce::jmin(display->userBounds.getWidth() / static_cast<double>(design.x),
                                                                       display->userBounds.getHeight() / static_cast<double>(design.y)));

    const auto scaled = [design](double s) { return juce::Point<int>(juce::roundToInt(design.x * s), juce::roundToInt(design.y * s)); };
    const auto smallest = scaled(MainView::kMinScale), largest = scaled(MainView::kMaxScale), size = scaled(scale);
    // All limits first: the constrainer would otherwise pass through sizes that nobody asked for.
    auto& limits = *getConstrainer();
    limits.setFixedAspectRatio(static_cast<double>(design.x) / design.y);
    limits.setSizeLimits(smallest.x, smallest.y, largest.x, largest.y);
    setSize(size.x, size.y);
    view_.setBounds(getLocalBounds());
}

void NefesEditor::resized()
{
    view_.setBounds(getLocalBounds());
    if (! settling_) scale_ = view_.scale();
}

void NefesEditor::timerCallback()
{
    stopTimer();
    // Some hosts keep their window as it is. Then the view is scaled into the space there is.
    auto* parent = getParentComponent();
    if (parent != nullptr && processor.wrapperType != juce::AudioProcessor::wrapperType_Standalone) {
        const auto space = getLocalArea(parent, parent->getLocalBounds());
        if (std::abs(space.getWidth() - getWidth()) > kRoundingSlack || std::abs(space.getHeight() - getHeight()) > kRoundingSlack)
            setSize(space.getWidth(), space.getHeight());
    }
    settling_ = false;
}

} // namespace nefes
