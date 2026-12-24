// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Calibration.h"

#include <cmath>

namespace nefes {
namespace {

constexpr float kHighestPeakDb = -1.0f;          // the chain is floating point; the limiter guards the output
constexpr float kGateAboveNoiseDb = 8.0f, kGateBelowVoiceDb = 14.0f;
constexpr float kCleanDistanceDb = 30.0f, kNoisyGateRange = 12.0f, kNoisyGateReleaseMs = 250.0f, kNoisyLeveler = 30.0f;

// Nothing changes inside the normal range; the full correction is reached `span` outside it.
struct NormalRange { float low, high, span; };
constexpr NormalRange kMud {0.2f, 0.45f, 0.15f};
// The lower edge lies 2 dB under the normal -14 dB: less de-essing only when the S is clearly soft.
constexpr NormalRange kSibilanceDb {-16.0f, -7.0f, 6.0f};
constexpr float kMaxDeEssRaise = 20.0f, kMaxDeEssCut = 10.0f, kMaxMudChangeDb = 2.0f;

float deviation(float measured, const NormalRange& r)
{
    if (!std::isfinite(measured) || measured == 0.0f) return 0.0f;   // not measured
    const float outside = measured > r.high ? measured - r.high : measured < r.low ? measured - r.low : 0.0f;
    return std::clamp(outside / r.span, -1.0f, 1.0f);
}

bool isUsable(const VocalAnalysis& a)
{
    return a.valid && std::isfinite(a.loudnessDb) && std::isfinite(a.peakDb) && std::isfinite(a.noiseFloorDb);
}

bool isNoisy(const VocalAnalysis& a) { return a.loudnessDb - a.noiseFloorDb < kCleanDistanceDb; }

ParamValues gentleOnNoise(const ParamValues& v)
{
    return v.with(P::gateOn, 1).with(P::gateRange, std::min(v.get(P::gateRange), kNoisyGateRange)).with(P::gateRelease, kNoisyGateReleaseMs)
        .with(P::levelerAmount, std::min(v.get(P::levelerAmount), kNoisyLeveler));
}

} // namespace

Fit fitStyle(const ParamValues& style, const VocalAnalysis& a)
{
    if (!isUsable(a)) return {style, false, false};
    const float sharp = deviation(a.sibilanceDb, kSibilanceDb);
    const float deEss = style.get(P::deessAmount) + sharp * (sharp > 0 ? kMaxDeEssRaise : kMaxDeEssCut);
    const float mud = style.get(P::eqMudGain) - kMaxMudChangeDb * deviation(a.mudRatio, kMud);
    const ParamValues v = style.with(P::deessAmount, deEss).with(P::eqMudGain, mud);
    const bool noisy = isNoisy(a);
    return {noisy ? gentleOnNoise(v) : v, true, noisy};
}

AssistResult calibrate(const ParamValues& current, const VocalAnalysis& analysis)
{
    if (!isUsable(analysis)) return {current, "", "Sesini yeterince duyamadım. Birkaç saniye normal seviyede söyleyip tekrar dene.", false};
    const float gain = std::min(kWorkingLoudnessDb - analysis.loudnessDb, kHighestPeakDb - analysis.peakDb);
    ParamValues v = current.with(P::inputGain, gain);
    // Above the noise, but never inside the voice.
    v = v.with(P::gateThreshold, v.get(P::inputGain) + std::min(analysis.noiseFloorDb + kGateAboveNoiseDb, analysis.loudnessDb - kGateBelowVoiceDb));
    const bool noisy = isNoisy(analysis);
    if (noisy) v = gentleOnNoise(v);
    std::string message = "Seviyeyi sesine göre ayarladım.";
    if (noisy) message += std::string(" ") + kNoisyMessage;
    else message += " Şimdi bir tarz yazabilirsin, örneğin \"karanlık trap\".";
    return {v, "", message, true};
}

} // namespace nefes
