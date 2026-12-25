// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "MainView.h"

namespace nefes::ui {
namespace {

constexpr int kTooltipDelayMs = 1000;

} // namespace

MainView::MainView(UiBridge& bridge) : bridge_(bridge), prompt_(bridge), tooltips_(&canvas_, kTooltipDelayMs)
{
    setTitle("Nefes");
    setOpaque(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    canvas_.setLookAndFeel(&look_);
    addAndMakeVisible(canvas_);
    canvas_.addAndMakeVisible(prompt_);

    showView(bridge_.isAdvancedView());
    timerCallback();
    startTimerHz(kFramesPerSecond);
}

MainView::~MainView()
{
    stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();
    canvas_.setLookAndFeel(nullptr);
}

juce::Point<int> MainView::designSize(bool advanced)
{
    return advanced ? juce::Point<int> {size::advancedWidth, size::advancedHeight}
                    : juce::Point<int> {size::simpleWidth, size::simpleHeight};
}

void MainView::showView(bool advanced)
{
    juce::PopupMenu::dismissAllActiveMenus();
    auto& next = advanced ? advanced_ : simple_;
    if (next == nullptr) {
        if (advanced) next = std::make_unique<AdvancedView>(bridge_);
        else next = std::make_unique<SimpleView>(bridge_);
        canvas_.addChildComponent(*next);
    }
    advancedShown_ = advanced;
    if (simple_ != nullptr) simple_->setVisible(! advanced);
    if (advanced_ != nullptr) advanced_->setVisible(advanced);

    const auto size = designSize();
    const auto layout = advanced ? PromptBar::Layout::oneRow : PromptBar::Layout::twoRows;
    canvas_.setSize(size.x, size.y);
    auto area = canvas_.getLocalBounds();
    prompt_.setBounds(area.removeFromTop(PromptBar::heightOf(layout)));
    prompt_.setLayout(layout);
    next->setBounds(area);
    resized();
}

double MainView::scale() const
{
    const auto size = designSize();
    return juce::jmin(static_cast<double>(getWidth()) / size.x, static_cast<double>(getHeight()) / size.y);
}

void MainView::paint(juce::Graphics& g) { g.fillAll(colour::ground); }

void MainView::resized()
{
    if (getLocalBounds().isEmpty()) return;
    // The window may have another shape when the host does not let us change it.
    const auto size = designSize();
    const double s = scale();
    canvas_.setTransform(juce::AffineTransform::scale(static_cast<float>(s))
                             .translated(static_cast<float>((getWidth() - size.x * s) * 0.5),
                                         static_cast<float>((getHeight() - size.y * s) * 0.5)));
}

void MainView::timerCallback()
{
    // The bridge decides, because a loaded project may bring its own choice.
    if (bridge_.isAdvancedView() != advancedShown_) {
        showView(bridge_.isAdvancedView());
        if (onDesignSizeChanged) onDesignSizeChanged();
    }
    const auto meters = bridge_.meters();
    prompt_.refresh();
    // The hidden view keeps up as well, so its pitch history has no hole. It paints nothing.
    for (auto* v : {simple_.get(), advanced_.get()})
        if (v != nullptr) v->refresh(meters);
}

} // namespace nefes::ui
