// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Plate, hall and room reverb with pre-delay, send filtering and ducking. Wet only.
#pragma once

#include "Biquad.h"
#include "Params.h"
#include "ReverbTanks.h"
#include "Smoother.h"
#include "SpaceUtil.h"

#include <array>

namespace nefes {

class Reverb {
public:
    Reverb() = default;
    Reverb(const Reverb&) = delete;              // the tanks point into this object
    Reverb& operator=(const Reverb&) = delete;

    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;

    // l and r hold the send on entry and the wet signal on return. dryKey may be null.
    void process(float* l, float* r, const float* dryKey, int n) noexcept;
    int latencySamples() const noexcept { return 0; }

private:
    // Two complete reverbs, so that a change of type or size can crossfade.
    struct Engine {
        int type = 0;
        bool compact = false;
        space::PlateTank plate;
        space::NetworkTank network;
    };

    bool wantsCompact(bool isCompact) const noexcept;
    void startEngine(Engine& e) noexcept;
    void designEngine(Engine& e, bool glide) noexcept;
    static void renderEngine(Engine& e, float inL, float inR, float& outL, float& outR) noexcept;
    void updateSendFilter() noexcept;
    void clearTails() noexcept;
    void tick() noexcept;

    double sampleRate_ = 48000.0, logDecay_ = 0.0, logDecayTarget_ = 0.0, decayCoeff_ = 1.0;
    int type_ = 0, tick_ = 0;
    std::size_t active_ = 0;
    bool idle_ = false, primed_ = false;
    float fade_ = 1.0f, fadeStep_ = 1.0f;   // 1 = only the active engine sounds

    std::array<Engine, 2> engines_;
    space::PinkGrid grid_;
    space::DecaySpec spec_;
    space::DelayLine preL_, preR_;
    space::FadeTap preTap_;
    space::Ducker ducker_;
    Biquad highpassL_, highpassR_, lowpassL_, lowpassR_, presenceL_, presenceR_;
    Smoother on_, tone_;
};

} // namespace nefes
