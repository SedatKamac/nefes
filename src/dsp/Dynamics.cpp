// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Feed-forward, log-domain design after D. Giannoulis, M. Massberg, J. D. Reiss,
// "Digital Dynamic Range Compressor Design" (JAES, 2012).
#include "Dynamics.h"

namespace nefes {

namespace {
// Leveler: at full amount a voice at -18 dBFS RMS passes at unity.
constexpr float kLevelerThresholdDb = -26.0f, kLevelerRatio = 4.0f, kLevelerKneeDb = 10.0f, kLevelerLiftDb = 6.0f;
constexpr double kLevelerRmsMs = 25.0;                   // one-pole equivalent of a 50 ms window
constexpr double kLevelerAttackMs = 30.0, kLevelerFastMs = 300.0, kLevelerSlowMs = 1500.0;
constexpr float kKneeDb = 6.0f;
constexpr double kRmsMs = 5.0;                           // one-pole equivalent of a 10 ms window
constexpr double kPeakDecayMs = 10.0;
constexpr float kPeakOffsetDb = 6.0f;                    // peaks count once they stand 6 dB above the RMS

float curve(float overDb, float slope, float kneeDb) noexcept
{
    if (2.0f * overDb <= -kneeDb) return 0.0f;
    if (2.0f * overDb >= kneeDb) return slope * overDb;
    const float t = overDb + 0.5f * kneeDb;
    return slope * t * t / (2.0f * kneeDb);
}
}

float Dynamics::staticReductionDb(float levelDb, float thresholdDb, float ratio, float kneeDb) noexcept
{
    return curve(levelDb - thresholdDb, 1.0f - 1.0f / ratio, kneeDb);
}

void Dynamics::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    levelerRms_ = onePole(kLevelerRmsMs, fs_);
    levelerAttack_ = onePole(kLevelerAttackMs, fs_);
    levelerFast_ = onePole(kLevelerFastMs, fs_);
    levelerSlow_ = onePole(kLevelerSlowMs, fs_);
    rms_ = onePole(kRmsMs, fs_);
    peakDecay_ = 1.0 - onePole(kPeakDecayMs, fs_);
    for (Smoother* s : {&threshold_, &slope_, &makeup_, &mix_, &leveler_}) s->prepare(fs_, 20.0);
    enabled_.prepare(fs_, 10.0);
    reset();
}

void Dynamics::reset() noexcept
{
    levelerPower_ = power_ = peak_ = fastDb_ = slowDb_ = reductionDb_ = 0.0;
    for (Smoother* s : {&threshold_, &slope_, &makeup_, &mix_, &leveler_, &enabled_}) s->reset();
    meter_.store(0.0f, std::memory_order_relaxed);
    levelerMeter_.store(0.0f, std::memory_order_relaxed);
}

void Dynamics::setParams(const ParamValues& v) noexcept
{
    threshold_.setTarget(v.get(P::compThreshold));
    slope_.setTarget(1.0f - 1.0f / std::max(1.0f, v.get(P::compRatio)));
    makeup_.setTarget(v.get(P::compMakeup));
    mix_.setTarget(v.get(P::compMix) * 0.01f);
    leveler_.setTarget(v.get(P::levelerAmount) * 0.01f);
    enabled_.setTarget(v.on(P::compOn) ? 1.0f : 0.0f);
    attack_ = onePole(v.get(P::compAttack), fs_);
    release_ = onePole(v.get(P::compRelease), fs_);
}

void Dynamics::process(float* mono, int n) noexcept
{
    float deepest = 0.0f, liftDb = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float x = sanitize(mono[i]);
        const float on = enabled_.next();

        // Leveler. Two parallel releases give a quick first recovery and a slow tail.
        levelerPower_ += levelerRms_ * (double(x) * x + 1.0e-20 - levelerPower_);
        const double slow = staticReductionDb(powerToDb(levelerPower_), kLevelerThresholdDb, kLevelerRatio, kLevelerKneeDb);
        fastDb_ += (slow > fastDb_ ? levelerAttack_ : levelerFast_) * (slow - fastDb_);
        slowDb_ += (slow > slowDb_ ? levelerAttack_ : levelerSlow_) * (slow - slowDb_);
        liftDb = leveler_.next() * (kLevelerLiftDb - static_cast<float>(0.5 * (fastDb_ + slowDb_)));
        const float levelerGain = dbToGain(liftDb);

        // Compressor.
        const double s = double(x) * levelerGain;
        power_ += rms_ * (s * s + 1.0e-20 - power_);
        peak_ = std::max(std::abs(s), peak_ * peakDecay_ + 1.0e-20);
        const float level = std::max(powerToDb(power_), gainToDb(static_cast<float>(peak_)) - kPeakOffsetDb);
        const double wanted = curve(level - threshold_.next(), slope_.next(), kKneeDb);
        reductionDb_ += (wanted > reductionDb_ ? attack_ : release_) * (wanted - reductionDb_);
        const float reduction = static_cast<float>(reductionDb_), mix = mix_.next();
        const float compGain = 1.0f - mix + mix * dbToGain(makeup_.next() - reduction);

        deepest = std::max(deepest, reduction * on);
        mono[i] = on <= 0.0f ? x : x * (1.0f + on * (levelerGain * compGain - 1.0f));
    }
    meter_.store(deepest, std::memory_order_relaxed);
    levelerMeter_.store(liftDb * enabled_.current(), std::memory_order_relaxed);
}

} // namespace nefes
