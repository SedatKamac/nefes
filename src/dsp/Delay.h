// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Tempo-synced stereo delay with filtered feedback, ping-pong and ducking. Wet only.
#pragma once

#include "Biquad.h"
#include "Params.h"
#include "Smoother.h"
#include "SpaceUtil.h"

namespace nefes {

class Delay {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;

    // Call once per block. Unknown tempo (zero, negative, NaN) means 120 bpm.
    void setTempo(double bpm) noexcept;

    // l and r hold the send on entry and the wet signal on return. dryKey may be null.
    void process(float* l, float* r, const float* dryKey, int n) noexcept;
    int latencySamples() const noexcept { return 0; }

private:
    void updateTime() noexcept;
    void updateTone() noexcept;
    void clearTails() noexcept;

    double sampleRate_ = 48000.0, bpm_ = 120.0;
    bool synced_ = true, idle_ = false;
    int note_ = 5, tick_ = 0;
    float freeMs_ = 350.0f, feedbackTarget_ = -1.0f, toneTarget_ = -1.0f;

    space::DelayLine lineL_, lineR_;
    space::FadeTap tap_;
    space::Ducker ducker_;
    space::PinkGrid grid_;
    Biquad highpassL_, highpassR_, lowpassL_, lowpassR_;
    Smoother on_, feedback_, sendGain_, tone_, midL_, midR_, side_;
};

} // namespace nefes
