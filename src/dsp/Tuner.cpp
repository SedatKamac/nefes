// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/Tuner.h"

#include <cmath>

namespace nefes {

namespace {
struct Range { double minHz, maxHz; };
constexpr std::array<Range, 4> kRanges {{{65, 1100}, {65, 350}, {100, 600}, {150, 1100}}};
constexpr double kStudioPeriods = 3.0, kLivePeriods = 1.75;     // of the lowest pitch
constexpr double kFilterSeconds = 0.002;
constexpr double kSwitchSeconds = 0.010, kFormantGlideSeconds = 0.010;
constexpr int kStudioTrackingFrames = 3;

float noteToHz(double note) { return static_cast<float>(440.0 * std::exp2((note - 69.0) / 12.0)); }
}

void Tuner::prepare(double sampleRate, int /*maxBlock*/, bool live, int voiceRange)
{
    const Range range = kRanges[static_cast<std::size_t>(std::clamp(voiceRange, 0, 3))];
    const double lowest = live ? range.minHz : kRanges[0].minHz;
    latency_ = static_cast<int>(std::lround(sampleRate * ((live ? kLivePeriods : kStudioPeriods) / lowest + kFilterSeconds)));

    detector_.prepare(sampleRate, range.minHz, range.maxHz, live ? 0 : kStudioTrackingFrames);
    const double frame = detector_.hop() / sampleRate;
    corrector_.prepare(frame);
    keyFinder_.prepare(frame);
    shifter_.prepare(sampleRate, range.minHz, range.maxHz, latency_, detector_.hop());
    input_.prepare(latency_ + static_cast<std::int64_t>(sampleRate * 0.1));
    mixStep_ = static_cast<float>(1.0 / (kSwitchSeconds * sampleRate));
    formantGlide_ = 1.0 - std::exp(-frame / kFormantGlideSeconds);
    reset();
}

void Tuner::reset() noexcept
{
    count_ = 0;
    detector_.reset();
    corrector_.reset();
    keyFinder_.interrupt();     // hosts reset at every start of playback: what was learnt stays
    shifter_.reset();
    input_.clear();
    formant_ = formantTarget_;
    mix_ = mixTarget_;
    fresh_ = true;
    meterHz_ = meterTarget_ = meterCents_ = 0;
    detected_.store(0, std::memory_order_relaxed);
    target_.store(0, std::memory_order_relaxed);
    cents_.store(0, std::memory_order_relaxed);
}

void Tuner::setParams(const ParamValues& p) noexcept
{
    corrector_.setParams(p);
    formantTarget_ = p.get(P::tuneFormant);
    reference_ = 12.0 * std::log2(std::max(1.0f, p.get(P::tuneReference)) / 440.0);
    mixTarget_ = p.on(P::tuneOn) ? 1.0f : 0.0f;
    if (fresh_) {
        formant_ = formantTarget_;
        mix_ = mixTarget_;
    }
}

void Tuner::onFrame() noexcept
{
    const auto& f = detector_.frame();
    const double sung = f.hz > 0 ? 69.0 + 12.0 * std::log2(f.hz / 440.0) : 57.0;
    const auto r = corrector_.process(f.voiced, sung);
    keyFinder_.push(f.voiced, sung - reference_);
    for (int back = corrector_.revised(); back >= 1; --back) shifter_.reviseTrack(back, corrector_.earlier(back).output);
    formant_ += formantGlide_ * (formantTarget_ - formant_);
    shifter_.addTrack({f.time, sung, f.voiced ? r.output : sung, formant_, f.voiced});
    meterHz_ = f.voiced ? f.hz : 0.0f;
    meterTarget_ = f.voiced ? noteToHz(r.output) : 0.0f;
    meterCents_ = f.voiced ? static_cast<float>(100.0 * r.correction) : 0.0f;
}

void Tuner::process(float* mono, int n) noexcept
{
    if (forgetKey_.load(std::memory_order_relaxed)) {
        keyFinder_.forget();
        forgetKey_.store(false, std::memory_order_relaxed);
    }
    fresh_ = false;
    for (int i = 0; i < n; ++i) {
        const float x = std::isfinite(mono[i]) ? mono[i] : 0.0f;
        input_[count_] = x;
        if (detector_.push(x)) onFrame();
        ++count_;
        if (count_ % shifter_.tickLength() == 0)
            shifter_.render(input_, detector_.lowpassed(), detector_.lowpassedEnd(), detector_.stride(), count_);

        const std::int64_t time = count_ - 1 - latency_;
        const float dry = time < 0 ? 0.0f : input_[time];
        const float wet = shifter_.take(input_, time);
        mix_ = mix_ < mixTarget_ ? std::min(mixTarget_, mix_ + mixStep_) : std::max(mixTarget_, mix_ - mixStep_);
        mono[i] = mix_ <= 0.0f ? dry : mix_ >= 1.0f ? wet : dry + mix_ * (wet - dry);
    }
    detected_.store(meterHz_, std::memory_order_relaxed);
    target_.store(meterTarget_, std::memory_order_relaxed);
    cents_.store(meterCents_, std::memory_order_relaxed);
}

} // namespace nefes
