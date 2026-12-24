// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Look-ahead gain: running minimum of the wanted gain, release, then a moving
// average of the same length. The average can never rise above the wanted gain at
// the peak itself, so the ceiling holds without a clipper.
#include "Limiter.h"

namespace nefes {

namespace {
constexpr double kLookaheadMs = 1.5, kReleaseMs = 80.0;
constexpr float kSafetyDb = 0.15f;   // covers what the 4x peak reader can miss near Nyquist
}

void Limiter::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    lookahead_ = static_cast<int>(std::lround(kLookaheadMs * 0.001 * fs_));
    release_ = onePole(kReleaseMs, fs_);
    for (auto& d : delay_) d.assign(static_cast<std::size_t>(latencySamples()), 0.0f);
    queue_.assign(static_cast<std::size_t>(lookahead_) + 3, {});
    average_.assign(static_cast<std::size_t>(lookahead_), 1.0f);
    ceiling_.prepare(fs_, 20.0);
    enabled_.prepare(fs_, 10.0);
    reset();
}

void Limiter::reset() noexcept
{
    for (auto& r : readers_) r.reset();
    for (auto& d : delay_) std::fill(d.begin(), d.end(), 0.0f);
    std::fill(average_.begin(), average_.end(), 1.0f);
    averageSum_ = static_cast<double>(average_.size());
    freshSum_ = 0.0;
    delayPos_ = averagePos_ = head_ = count_ = 0;
    time_ = 0;
    held_ = 1.0;
    ceiling_.reset();
    enabled_.reset();
    meter_.store(0.0f, std::memory_order_relaxed);
}

void Limiter::setParams(const ParamValues& v) noexcept
{
    ceiling_.setTarget(dbToGain(v.get(P::limiterCeiling) - kSafetyDb));
    enabled_.setTarget(v.on(P::limiterOn) ? 1.0f : 0.0f);
}

// Window of lookahead + 2 values: one spare on each side covers peaks that lie
// between two samples. Monotonic queue after D. Lemire (2006).
float Limiter::slidingMinimum(float value) noexcept
{
    const std::size_t size = queue_.size();
    if (count_ > 0 && time_ - queue_[head_].time >= static_cast<unsigned>(lookahead_) + 2u) {
        head_ = head_ + 1 == size ? 0 : head_ + 1;
        --count_;
    }
    while (count_ > 0 && queue_[(head_ + count_ - 1) % size].value >= value) --count_;
    queue_[(head_ + count_) % size] = {value, time_++};
    ++count_;
    return queue_[head_].value;
}

float Limiter::movingAverage(float value) noexcept
{
    averageSum_ += static_cast<double>(value) - average_[averagePos_];
    freshSum_ += value;
    average_[averagePos_] = value;
    if (++averagePos_ == average_.size()) {   // replace the running sum before rounding errors add up
        averagePos_ = 0;
        averageSum_ = freshSum_;
        freshSum_ = 0.0;
    }
    return static_cast<float>(averageSum_ / static_cast<double>(average_.size()));
}

void Limiter::process(float* l, float* r, int n) noexcept
{
    float lowest = 1.0f;
    for (int i = 0; i < n; ++i) {
        const float inL = sanitize(l[i]), inR = r != nullptr ? sanitize(r[i]) : 0.0f;
        const float peakL = readers_[0].push(inL), peakR = r != nullptr ? readers_[1].push(inR) : 0.0f;
        const float peak = std::max(peakL, peakR), ceiling = ceiling_.next();

        const double wanted = slidingMinimum(peak > ceiling ? ceiling / peak : 1.0f);
        held_ = wanted < held_ ? wanted : held_ + release_ * (wanted - held_);
        const float smooth = movingAverage(static_cast<float>(held_));
        const float gain = 1.0f + enabled_.next() * (smooth - 1.0f);
        lowest = std::min(lowest, gain);

        l[i] = gain * delay_[0][delayPos_];
        delay_[0][delayPos_] = inL;
        if (r != nullptr) {
            r[i] = gain * delay_[1][delayPos_];
            delay_[1][delayPos_] = inR;
        }
        if (++delayPos_ == delay_[0].size()) delayPos_ = 0;
    }
    meter_.store(-gainToDb(lowest), std::memory_order_relaxed);
}

} // namespace nefes
