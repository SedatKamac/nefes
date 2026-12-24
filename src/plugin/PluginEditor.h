// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "ui/MainView.h"

namespace nefes {

class NefesEditor final : public juce::AudioProcessorEditor {
public:
    explicit NefesEditor(NefesProcessor& p) : AudioProcessorEditor(p), view_(p)
    {
        using ui::MainView;
        addAndMakeVisible(view_);
        setResizable(true, true);
        setResizeLimits(juce::roundToInt(MainView::kDesignWidth * MainView::kMinScale),
                        juce::roundToInt(MainView::kDesignHeight * MainView::kMinScale),
                        juce::roundToInt(MainView::kDesignWidth * MainView::kMaxScale),
                        juce::roundToInt(MainView::kDesignHeight * MainView::kMaxScale));
        getConstrainer()->setFixedAspectRatio(static_cast<double>(MainView::kDesignWidth) / MainView::kDesignHeight);
        setSize(MainView::kDesignWidth, MainView::kDesignHeight);
    }

    void resized() override { view_.setBounds(getLocalBounds()); }

private:
    ui::MainView view_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NefesEditor)
};

} // namespace nefes
