// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The whole interface. The editor hosts it and gives it any size; the content is laid out
// once at the design size of the current view and scaled. The bridge must outlive the view.
#pragma once

#include "Look.h"
#include "PromptBar.h"
#include "Views.h"

#include <functional>
#include <memory>

namespace nefes::ui {

class MainView : public juce::Component, private juce::Timer {
public:
    static constexpr double kMinScale = 0.7, kMaxScale = 2.0;

    explicit MainView(UiBridge&);
    ~MainView() override;

    static juce::Point<int> designSize(bool advanced);
    juce::Point<int> designSize() const { return designSize(advancedShown_); }
    double scale() const;                         // what the current bounds allow

    std::function<void()> onDesignSizeChanged;    // the other view is shown and wants another window

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showView(bool advanced);

    UiBridge& bridge_;
    Look look_;              // first in, last out: everything below draws with it
    Canvas canvas_;
    PromptBar prompt_;
    std::unique_ptr<View> simple_, advanced_;   // built when first shown
    bool advancedShown_ = false;
    juce::TooltipWindow tooltips_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainView)
};

} // namespace nefes::ui
