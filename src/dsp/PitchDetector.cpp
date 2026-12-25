// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PitchDetector.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace nefes {

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kAnalysisRate = 12000.0;
constexpr double kLowpassHz = 3300.0;
constexpr double kHighpassHz = 50.0;
constexpr double kTiltHz = 1000.0;             // keeps a low first formant from masking a high pitch
constexpr int kHopSteps = 24;                 // 2 ms at the analysis rate
constexpr float kOctaveCost = 0.06f;          // favours the shorter of two equal periods
constexpr float kRankCost = 0.15f;            // the same, when short-listing at coarse resolution
constexpr float kJumpCost = 0.7f;             // per octave of movement between frames
constexpr float kNoisy = 0.03f;               // aperiodicity from which a frame counts as unclear
constexpr float kNoisyOctaveCost = 0.9f;      // added octave cost per unit of aperiodicity beyond that
constexpr float kRegisterCost = 1.0f, kRegisterWidth = 0.6f;    // octaves around the usual pitch are free
constexpr float kRegisterAperiodicity = 0.1f, kRegisterRate = 0.002f;   // 1 s of clear singing
constexpr float kNoPitchCost = 2.0f;          // rarely wins: the voicing decision follows the path
constexpr float kVoiceSwitchCost = 0.10f;
constexpr float kEnterAperiodicity = 0.15f, kLeaveAperiodicity = 0.30f;
// Over the whole window. Weak but lasting evidence is enough; brief evidence alone is not.
constexpr float kEnterSustained = 0.25f, kEnterBoth = 0.30f, kLeaveSustained = 0.50f;
constexpr float kEnterHighRatio = 0.7f, kLeaveHighRatio = 1.6f;
constexpr float kCleanEnough = 0.01f;         // no second opinion needed
constexpr float kUnclear = 0.10f;              // look at the whole window, too
constexpr float kSearchTilt = 0.7f;           // share of the tilt removed for the coarse search
constexpr double kRingDbPerMs = -1.0;         // faster decay is a resonance dying out, not a voice
constexpr float kLeap = 0.6f;                 // octaves in one frame: a tracking change, not singing
constexpr int kEnterFrames = 2;
constexpr float kSilenceRms = 1.8e-4f;        // -75 dBFS
constexpr float kFloorCapRms = 3.2e-3f;       // -50 dBFS
constexpr int kLeaveFrames = 2;

// Sum of squared differences in eight lanes, so the compiler can vectorise it.
float squaredDifference(const float* a, const float* b, int n) noexcept
{
    float lane[8] = {};
    int i = 0;
    for (; i + 8 <= n; i += 8)
        for (int k = 0; k < 8; ++k) {
            const float d = a[i + k] - b[i + k];
            lane[k] += d * d;
        }
    float sum = 0;
    for (; i < n; ++i) sum += (a[i] - b[i]) * (a[i] - b[i]);
    for (float v : lane) sum += v;
    return sum;
}
}

void PitchDetector::prepare(double sampleRate, double minHz, double maxHz, int trackingLag)
{
    sampleRate_ = sampleRate;
    factor_ = std::max(1, static_cast<int>(std::lround(sampleRate / kAnalysisRate)));
    hop_ = factor_ * kHopSteps;
    lag_ = std::clamp(trackingLag, 0, kMaxLag);
    const double rate = sampleRate / factor_;
    minLag_ = std::max(2, static_cast<int>(std::floor(rate / maxHz)) - 1);
    maxLag_ = static_cast<int>(std::ceil(rate / minHz)) + 1;
    half_ = maxLag_ + 2;
    reach_ = (half_ + 1) * factor_;

    // Blackman-windowed sinc, 1 ms either side.
    filterDelay_ = static_cast<int>(std::lround(sampleRate * 0.001));
    const int n = 2 * filterDelay_ + 1;
    taps_.assign(static_cast<std::size_t>(n), 0.0f);
    double sum = 0;
    std::vector<double> t(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double x = i - filterDelay_, w = 2 * kPi * (i + 1) / (n + 1);
        const double sinc = x == 0 ? 2 * kLowpassHz / sampleRate : std::sin(2 * kPi * kLowpassHz * x / sampleRate) / (kPi * x);
        t[static_cast<std::size_t>(i)] = sinc * (0.42 - 0.5 * std::cos(w) + 0.08 * std::cos(2 * w));
        sum += t[static_cast<std::size_t>(i)];
    }
    for (std::size_t i = 0; i < t.size(); ++i) taps_[i] = static_cast<float>(t[i] / sum);
    history_.assign(static_cast<std::size_t>(2 * n), 0.0f);

    // Second-order Butterworth high-pass against rumble.
    const double w = std::tan(kPi * kHighpassHz / sampleRate), norm = 1 / (1 + std::numbers::sqrt2 * w + w * w);
    b0_ = norm; b1_ = -2 * norm; b2_ = norm;
    a1_ = 2 * (w * w - 1) * norm;
    a2_ = (1 - std::numbers::sqrt2 * w + w * w) * norm;

    const auto ring = static_cast<std::int64_t>(sampleRate * 0.15) + 4 * reach_;
    low_.prepare(ring);
    high_.prepare(ring);
    even_.prepare(ring);
    tiltRate_ = static_cast<float>(1.0 - std::exp(-2 * kPi * kTiltHz / sampleRate));
    window_ = reach_ + 4 * factor_;     // room for the refinement to walk
    plain_.assign(static_cast<std::size_t>(2 * window_), 0.0f);
    bright_.assign(static_cast<std::size_t>(2 * window_), 0.0f);
    buffer_.assign(static_cast<std::size_t>(2 * half_ + 2), 0.0f);
    normalised_.assign(static_cast<std::size_t>(maxLag_ + 3), 1.0f);
    reset();
}

void PitchDetector::reset() noexcept
{
    count_ = frames_ = 0;
    historyPos_ = 0;
    z1_ = z2_ = 0;
    std::fill(history_.begin(), history_.end(), 0.0f);
    low_.clear();
    high_.clear();
    even_.clear();
    tilt_ = 0;
    path_.fill({});
    floor_ = kSilenceRms;
    doubt_ = trust_ = 0;
    result_ = {};
    register_ = 0;
}

void PitchDetector::filter(float x) noexcept
{
    const double in = x, out = b0_ * in + z1_;
    z1_ = b1_ * in - a1_ * out + z2_;
    z2_ = b2_ * in - a2_ * out;
    if (std::abs(z1_) < 1e-15) z1_ = 0;
    if (std::abs(z2_) < 1e-15) z2_ = 0;

    // The history is written twice so the newest samples are always contiguous.
    const std::size_t n = taps_.size(), d = static_cast<std::size_t>(filterDelay_);
    history_[historyPos_] = history_[historyPos_ + n] = static_cast<float>(out);
    historyPos_ = historyPos_ + 1 == n ? 0 : historyPos_ + 1;
    const float* h = history_.data() + historyPos_;
    float lane[8] = {};
    std::size_t i = 0;
    for (; i + 8 <= d; i += 8)
        for (std::size_t k = 0; k < 8; ++k) lane[k] += taps_[i + k] * (h[i + k] + h[n - 1 - i - k]);
    float sum = taps_[d] * h[d];
    for (; i < d; ++i) sum += taps_[i] * (h[i] + h[n - 1 - i]);
    for (float v : lane) sum += v;
    const std::int64_t time = count_ - filterDelay_;
    low_[time] = sum;
    tilt_ += tiltRate_ * (sum - tilt_);
    if (std::abs(tilt_) < 1e-15f) tilt_ = 0;
    even_[time] = sum - tilt_;
    high_[time] = h[d] - sum;
}

bool PitchDetector::push(float x) noexcept
{
    filter(x);
    const std::int64_t centre = count_ - filterDelay_ - reach_;
    ++count_;
    if (centre < 0 || centre % hop_ != 0) return false;
    analyse(centre);
    return frames_ > lag_;
}

// Normalised difference between two stretches one lag apart, centred on the frame.
float PitchDetector::difference(const std::vector<float>& x, int lag, int length) const noexcept
{
    const int step = std::max(1, factor_ / 2), start = window_ - (length + lag) / 2;
    const float* a = x.data() + start;
    const float* b = a + lag;
    std::array<float, 4> d {}, e {};
    for (int j = 0; j + 3 * step < length; j += 4 * step)
        for (int k = 0; k < 4; ++k) {
            const float u = a[j + k * step], v = b[j + k * step];
            const auto lane = static_cast<std::size_t>(k);
            d[lane] += (u - v) * (u - v);
            e[lane] += u * u + v * v;
        }
    return (d[0] + d[1] + d[2] + d[3]) / (e[0] + e[1] + e[2] + e[3] + 1e-20f);
}

// Finds the exact period around a coarse one, to a fraction of a sample.
PitchDetector::Dip PitchDetector::refine(const std::vector<float>& x, int around) const noexcept
{
    const int shortest = static_cast<int>(sampleRate_ * 0.008);
    const int length = std::min(std::max(2 * around, shortest), 2 * reach_ - around - 4 * factor_);
    int best = around;
    float low = difference(x, around, length), down = 0, up = 0;
    for (int step = std::max(1, factor_ / 2);; step /= 2) {
        // Walk downhill reusing the point just left behind, then halve the step.
        down = difference(x, best - step, length);
        up = difference(x, best + step, length);
        for (int guard = 0; guard < 3 && std::min(down, up) < low; ++guard) {
            if (down < up) {
                best -= step;
                up = std::exchange(low, down);
                down = difference(x, best - step, length);
            } else {
                best += step;
                down = std::exchange(low, up);
                up = difference(x, best + step, length);
            }
        }
        if (step == 1) break;
    }
    const float curve = down - 2 * low + up;
    const float shift = curve > 1e-12f ? std::clamp(0.5f * (down - up) / curve, -0.5f, 0.5f) : 0.0f;
    return {static_cast<float>(best) + shift, std::max(0.0f, low - 0.25f * (down - up) * shift)};
}

void PitchDetector::analyse(std::int64_t centre) noexcept
{
    const Analysis& before = path_[static_cast<std::size_t>((frames_ + kMaxLag) % (kMaxLag + 1))];
    Analysis& now = path_[static_cast<std::size_t>(frames_ % (kMaxLag + 1))];
    now = {};
    now.time = centre;

    double low = 0, high = 0;
    const int span = hop_ * 2, step = std::max(1, factor_ / 2);
    int used = 0;
    for (int i = -span; i < span; i += step, ++used) {
        low += static_cast<double>(low_[centre + i]) * low_[centre + i];
        high += static_cast<double>(high_[centre + i]) * high_[centre + i];
    }
    now.level = static_cast<float>(std::sqrt(low / used));
    now.highRatio = static_cast<float>(high / (low + 1e-20));

    if (now.level > kSilenceRms) {
        for (int i = -half_; i <= half_; ++i) buffer_[static_cast<std::size_t>(i + half_)] = low_[centre + i * factor_] + kSearchTilt * (even_[centre + i * factor_] - low_[centre + i * factor_]);
        for (int i = -window_; i <= reach_; ++i) {
            plain_[static_cast<std::size_t>(i + window_)] = low_[centre + i];
            bright_[static_cast<std::size_t>(i + window_)] = even_[centre + i];
        }
        double cumulative = 0;
        normalised_[0] = 1;
        for (int lag = 1; lag <= maxLag_ + 1; ++lag) {
            const float* a = buffer_.data() + half_ - (maxLag_ + lag) / 2;
            const float d = squaredDifference(a, a + lag, maxLag_);
            cumulative += d;
            normalised_[static_cast<std::size_t>(lag)] = cumulative > 0 ? static_cast<float>(d * lag / cumulative) : 1.0f;
        }
        for (int lag = minLag_; lag <= maxLag_; ++lag) {
            const float* v = normalised_.data() + lag;
            if (v[0] > 0.8f || v[-1] < v[0] || v[1] <= v[0]) continue;
            const float rank = v[0] + kRankCost * std::log2(static_cast<float>(lag) / static_cast<float>(minLag_));
            int slot = now.count;
            if (now.count == kCandidates) {
                slot = 1;
                for (int i = 2; i < kCandidates; ++i) if (now.list[static_cast<std::size_t>(i)].cost > now.list[static_cast<std::size_t>(slot)].cost) slot = i;
                if (now.list[static_cast<std::size_t>(slot)].cost <= rank) continue;
            } else {
                ++now.count;
            }
            now.list[static_cast<std::size_t>(slot)].period = static_cast<float>(lag);
            now.list[static_cast<std::size_t>(slot)].cost = rank;
        }
        float cleanest = 1.0f;
        for (int i = 1; i < now.count; ++i) {
            auto& c = now.list[static_cast<std::size_t>(i)];
            // Breath hides the upper band, a low first formant hides the lower one:
            // trust whichever view of the signal is cleaner.
            const int around = static_cast<int>(std::lround(c.period * static_cast<float>(factor_)));
            const Dip plain = refine(plain_, around);
            const Dip bright = plain.depth < kCleanEnough ? plain : refine(bright_, around);
            const Dip& best = plain.depth < bright.depth ? plain : bright;
            c.period = best.period;
            c.aperiodicity = c.sustained = best.depth;
            if (best.depth > kUnclear) c.sustained = overWholeWindow(&best == &plain ? plain_ : bright_, best.period);
            c.cost = c.sustained;
            cleanest = std::min(cleanest, c.cost);
        }
        rank(now, cleanest);
    }
    now.list[0].cost = kNoPitchCost;
    connect(now, before);
    ++frames_;
    if (frames_ > lag_) decide();
}

// The same difference over everything in reach: steadier than a short window when noise
// is mixed in, and whispered resonances, which soon lose their rhythm, fail it.
float PitchDetector::overWholeWindow(const std::vector<float>& x, float period) const noexcept
{
    const int lag = static_cast<int>(std::lround(period));
    return difference(x, lag, 2 * reach_ - lag - 2);
}

// Noise shaped by the first formant often repeats better over two or three periods than
// over one. The less clear the frame, the more it leans on the shorter period and on the
// range this voice was last heard in; clear frames decide for themselves.
void PitchDetector::rank(Analysis& now, float cleanest) const noexcept
{
    const float octave = kOctaveCost + kNoisyOctaveCost * std::max(0.0f, cleanest - kNoisy);
    const float familiar = register_ > 0 ? kRegisterCost * std::clamp((cleanest - kNoisy) * 5, 0.0f, 1.0f) : 0.0f;
    for (int i = 1; i < now.count; ++i) {
        auto& c = now.list[static_cast<std::size_t>(i)];
        const float height = std::log2(c.period);
        c.cost += octave * (height - std::log2(static_cast<float>(minLag_ * factor_)))
                + familiar * std::max(0.0f, std::abs(height - register_) - kRegisterWidth);
    }
}

void PitchDetector::connect(Analysis& now, const Analysis& before) const noexcept
{
    float least = 1e9f;
    for (int i = 0; i < now.count; ++i) {
        auto& c = now.list[static_cast<std::size_t>(i)];
        float best = 1e9f;
        for (int k = 0; k < before.count; ++k) {
            const auto& b = before.list[static_cast<std::size_t>(k)];
            const float move = (i == 0) != (k == 0) ? kVoiceSwitchCost
                             : i == 0 ? 0.0f : kJumpCost * std::abs(std::log2(c.period / b.period));
            if (b.cost + move < best) { best = b.cost + move; c.from = k; }
        }
        c.cost += best;
        least = std::min(least, c.cost);
    }
    for (int i = 0; i < now.count; ++i) now.list[static_cast<std::size_t>(i)].cost -= least;
}

// Level change around a frame. In vocal fry each pulse leaves a formant ringing
// that looks periodic for a few milliseconds but dies far faster than any note.
double PitchDetector::slopeDbPerMs(std::int64_t centre) const noexcept
{
    const int span = std::min(static_cast<int>(sampleRate_ * 0.005), reach_), step = std::max(1, factor_ / 2);
    double before = 1e-20, after = 1e-20;
    for (int i = 1; i < span; i += step) {
        before += static_cast<double>(low_[centre - i]) * low_[centre - i];
        after += static_cast<double>(low_[centre + i]) * low_[centre + i];
    }
    return 10 * std::log10(after / before) / (span / sampleRate_ * 1000);
}

void PitchDetector::decide() noexcept
{
    const auto at = [this](std::int64_t i) -> const Analysis& { return path_[static_cast<std::size_t>(i % (kMaxLag + 1))]; };
    const Analysis& last = at(frames_ - 1);
    int state = 0;
    for (int i = 1; i < last.count; ++i)
        if (last.list[static_cast<std::size_t>(i)].cost < last.list[static_cast<std::size_t>(state)].cost) state = i;
    for (int i = 0; i < lag_; ++i) state = at(frames_ - 1 - i).list[static_cast<std::size_t>(state)].from;

    const Analysis& a = at(frames_ - 1 - lag_);
    const Candidate& c = a.list[static_cast<std::size_t>(state)];

    // Background level: falls at once, rises about 2 dB per second, never above -50 dBFS.
    floor_ = std::clamp(std::min(floor_ * 1.0005f, a.level), kSilenceRms * 0.5f, kFloorCapRms);

    const bool audible = a.level > kSilenceRms && a.level > 2.0f * floor_;
    const bool pitched = state != 0 && audible;
    result_.time = a.time;
    result_.aperiodicity = state == 0 ? 1.0f : c.aperiodicity;
    if (!result_.voiced) {
        const bool periodic = c.sustained < kEnterSustained || (c.aperiodicity < kEnterAperiodicity && c.sustained < kEnterBoth);
        const bool good = pitched && periodic && a.highRatio < kEnterHighRatio && slopeDbPerMs(a.time) > kRingDbPerMs;
        trust_ = good ? trust_ + 1 : 0;
        result_.voiced = trust_ >= kEnterFrames;
        doubt_ = 0;
    } else {
        const bool weak = !pitched || (c.aperiodicity > kLeaveAperiodicity && c.sustained > kLeaveSustained) || a.highRatio > kLeaveHighRatio;
        doubt_ = weak ? doubt_ + 1 : 0;
        const bool leap = state != 0 && std::abs(std::log2(static_cast<float>(sampleRate_) / (c.period * result_.hz))) > kLeap;
        if (leap || doubt_ >= kLeaveFrames) {
            result_.voiced = false;
            trust_ = 0;
        }
    }
    if (result_.voiced && state != 0) result_.hz = static_cast<float>(sampleRate_ / c.period);
    if (result_.voiced && c.aperiodicity < kRegisterAperiodicity) {
        const float now = std::log2(c.period);
        register_ = register_ > 0 ? register_ + kRegisterRate * (now - register_) : now;
    }
}

} // namespace nefes
