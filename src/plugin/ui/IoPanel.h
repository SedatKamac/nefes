// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Input and output: level meter and gain for each.
#pragma once

#include "Knob.h"
#include "Meter.h"

#include "plugin/UiBridge.h"

namespace nefes::ui {

class IoPanel : public juce::Component {
public:
    explicit IoPanel(UiBridge&);

    void refresh(const Meters&);
    void resized() override;

private:
    LevelMeter inputMeter_, outputMeter_;
    Knob inputGain_, outputGain_;
};

} // namespace nefes::ui
