// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Meters fed from the 30 Hz UI timer. They repaint only the strip that changed.
#pragma once

#include "Theme.h"

namespace nefes::ui {

inline constexpr int kFramesPerSecond = 30;

// Vertical peak meter, -60 to 0 dBFS, with a clip mark that stays until clicked.
class LevelMeter : public juce::Component, public juce::SettableTooltipClient {
public:
    LevelMeter(const juce::String& title, juce::Colour);

    void setLevel(float db);

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> barArea() const;
    int yFor(float db) const;

    const juce::Colour colour_;
    float shown_ = -100.0f;
    bool clipped_ = false;
};

// Horizontal gain-reduction meter, 0 to 20 dB, with its value in text.
class ReductionMeter : public juce::Component, public juce::SettableTooltipClient {
public:
    ReductionMeter();

    void setReduction(float db);

    void paint(juce::Graphics&) override;

private:
    float shown_ = 0.0f;
};

} // namespace nefes::ui
