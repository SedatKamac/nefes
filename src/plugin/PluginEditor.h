// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "UiBridge.h"
#include "ui/MainView.h"

namespace nefes {

// The window. It takes the size of the current view times the scale the user has chosen.
class NefesEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    NefesEditor(juce::AudioProcessor&, UiBridge&);

    void resized() override;

private:
    void fitWindow();
    void timerCallback() override;   // has the host followed?

    ui::MainView view_;
    double scale_ = 1.0;             // the user's choice, kept while a host forces another one
    bool settling_ = false;          // sizes that arrive now are not the user's

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NefesEditor)
};

} // namespace nefes
