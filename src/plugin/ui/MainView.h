// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The whole interface. The editor hosts it and gives it any size; the content is laid out
// once at the design size and scaled. The bridge must outlive the view.
#pragma once

#include "ChainPanel.h"
#include "IoPanel.h"
#include "Look.h"
#include "PromptBar.h"
#include "StyleList.h"
#include "TunePanel.h"

namespace nefes::ui {

class MainView : public juce::Component, private juce::Timer {
public:
    static constexpr int kDesignWidth = size::designWidth, kDesignHeight = size::designHeight;
    static constexpr double kMinScale = 0.7, kMaxScale = 2.0;

    explicit MainView(UiBridge&);
    ~MainView() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    UiBridge& bridge_;
    Look look_;              // first in, last out: everything below draws with it
    Canvas canvas_;
    PromptBar prompt_;
    StyleList styles_;
    TunePanel tune_;
    IoPanel io_;
    ChainPanel chain_;
    juce::TooltipWindow tooltips_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainView)
};

} // namespace nefes::ui
