// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PsolaShifter.h"

#include <cmath>
#include <numbers>

namespace nefes {

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kSearch = 0.20;            // of a period, either side of the prediction
constexpr double kShiftRate = 0.02;         // window recentring per period
constexpr double kMaxShift = 0.5;
constexpr double kGainGlide = 0.35;         // per grain
constexpr std::array<double, 5> kTableSpeed {1.0, 1.15, 1.33, 1.6, 2.0};

double besselI0(double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 30; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
    return sum;
}

// Rising raised cosine, 0 at x = 0 and 1 at x = 1.
double rise(double x) noexcept { return 0.5 - 0.5 * std::cos(kPi * std::clamp(x, 0.0, 1.0)); }
}

void PsolaShifter::prepare(double sampleRate, double minHz, double maxHz, int latency, int hop)
{
    sampleRate_ = sampleRate;
    minPeriod_ = sampleRate / maxHz * 0.9;
    maxPeriod_ = sampleRate / minHz * 1.05;
    latency_ = latency;
    hop_ = hop;
    tick_ = std::max(1, hop / 4);

    // Kaiser-windowed sinc, one table per read speed so faster reads do not alias.
    tables_.assign(static_cast<std::size_t>(kTables * (kPhases + 1) * kTaps), 0.0f);
    for (int t = 0; t < kTables; ++t)
        for (int p = 0; p <= kPhases; ++p) {
            float* h = tables_.data() + (t * (kPhases + 1) + p) * kTaps;
            const double cut = 1.0 / kTableSpeed[static_cast<std::size_t>(t)], frac = static_cast<double>(p) / kPhases;
            double sum = 0;
            std::array<double, kTaps> v {};
            for (int i = 0; i < kTaps; ++i) {
                const double x = i - (kTaps / 2 - 1) - frac, u = x / (kTaps / 2);
                const double sinc = std::abs(x) < 1e-12 ? 1.0 : std::sin(kPi * cut * x) / (kPi * cut * x);
                v[static_cast<std::size_t>(i)] = std::abs(u) > 1 ? 0 : sinc * besselI0(7 * std::sqrt(1 - u * u)) / besselI0(7);
                sum += v[static_cast<std::size_t>(i)];
            }
            for (int i = 0; i < kTaps; ++i) h[i] = static_cast<float>(v[static_cast<std::size_t>(i)] / sum);
        }

    const auto ring = static_cast<std::int64_t>(latency + 4 * maxPeriod_) + 256;
    wet_.prepare(ring);
    dry_.prepare(ring);
    reset();
}

void PsolaShifter::reset() noexcept
{
    wet_.clear();
    dry_.clear();
    tracks_ = markCount_ = 0;
    rendered_ = -latency_;
    state_ = State::idle;
    grains_.fill({});
    last_ = {};
    gain_ = 1;
    fadeOutTo_ = -1e18;
}

void PsolaShifter::addTrack(const Track& t) noexcept { track_[static_cast<std::size_t>(tracks_++ % kTrack)] = t; }

void PsolaShifter::reviseTrack(int back, double wanted) noexcept
{
    if (back <= tracks_) track_[static_cast<std::size_t>((tracks_ - back) % kTrack)].wanted = wanted;
}

double PsolaShifter::periodOf(double note) const noexcept
{
    return sampleRate_ / (440.0 * std::exp2((note - 69.0) / 12.0));
}

// Interpolated pitch track; the newest entry is held into the future.
PsolaShifter::Point PsolaShifter::trackAt(double time) const noexcept
{
    if (tracks_ == 0) return {57, 57, 0, false};
    const auto entry = [this](std::int64_t i) -> const Track& { return track_[static_cast<std::size_t>(i % kTrack)]; };
    const Track& newest = entry(tracks_ - 1);
    const double back = (static_cast<double>(newest.time) - time) / hop_;
    if (back <= 0) return {newest.sung, newest.wanted, newest.formant, newest.voiced};
    const auto steps = static_cast<std::int64_t>(std::ceil(back));
    const std::int64_t oldest = std::max<std::int64_t>(0, tracks_ - kTrack);
    const std::int64_t i = std::max(oldest, tracks_ - 1 - steps);
    const Track& a = entry(i);
    const Track& b = entry(std::min(i + 1, tracks_ - 1));
    if (!a.voiced && b.voiced) return {b.sung, b.wanted, b.formant, false};
    if (a.voiced && !b.voiced) return {a.sung, a.wanted, a.formant, true};
    const double f = std::clamp((time - static_cast<double>(a.time)) / hop_, 0.0, 1.0);
    return {a.sung + f * (b.sung - a.sung), a.wanted + f * (b.wanted - a.wanted), a.formant + f * (b.formant - a.formant), a.voiced};
}

float PsolaShifter::read(const PitchRing<float>& input, double position, int table) const noexcept
{
    const double whole = std::floor(position);
    const auto base = static_cast<std::int64_t>(whole) - (kTaps / 2 - 1);
    const double phase = (position - whole) * kPhases;
    const int p = static_cast<int>(phase);
    const auto mix = static_cast<float>(phase - p);
    const float* h = tables_.data() + (table * (kPhases + 1) + p) * kTaps;
    std::array<float, kTaps> x;
    for (int i = 0; i < kTaps; ++i) x[static_cast<std::size_t>(i)] = base + i < count_ && base + i >= 0 ? input[base + i] : 0.0f;
    float lane[8] = {};
    for (int i = 0; i < kTaps; i += 8)
        for (int k = 0; k < 8; ++k) lane[k] += x[static_cast<std::size_t>(i + k)] * (h[i + k] + mix * (h[i + k + kTaps] - h[i + k]));
    float sum = 0;
    for (float v : lane) sum += v;
    return sum;
}

double PsolaShifter::similarity(double a, double b, double period, int step) const noexcept
{
    const auto from = static_cast<std::int64_t>(std::lround(a)), to = static_cast<std::int64_t>(std::lround(b));
    const auto half = static_cast<std::int64_t>(period * 0.5);
    double cross = 0, energy = 1e-20, reference = 1e-20;
    for (std::int64_t i = -half; i <= half; i += step) {
        const double u = (*low_)[from + i], v = (*low_)[to + i];
        cross += u * v;
        energy += v * v;
        reference += u * u;
    }
    return cross / std::sqrt(energy * reference);
}

// Offset from `centre` to the strongest short burst of energy within +-half a period.
double PsolaShifter::energyShift(double centre, double period) const noexcept
{
    const auto c = static_cast<std::int64_t>(std::lround(centre));
    const auto half = static_cast<std::int64_t>(period * 0.5), width = std::max<std::int64_t>(stride_, static_cast<std::int64_t>(period * 0.12));
    double best = -1, where = 0;
    for (std::int64_t i = -half; i <= half; i += stride_) {
        double e = 0;
        for (std::int64_t k = -width; k <= width; k += stride_) {
            const double v = c + i + k < lowEnd_ ? (*low_)[c + i + k] : 0.0f;
            e += v * v;
        }
        if (e > best) { best = e; where = static_cast<double>(i); }
    }
    return where;
}

void PsolaShifter::extendMarks() noexcept
{
    while (markCount_ > 0) {
        const Mark& m = marks_[static_cast<std::size_t>((markCount_ - 1) % kMarks)];
        const double period = std::clamp(periodOf(trackAt(m.wave + 0.5 * m.period).sung), minPeriod_, maxPeriod_);
        const double guess = m.wave + period;
        const auto needed = static_cast<std::int64_t>(guess + (kSearch + 0.5) * period) + 2 * stride_ + 2;
        if (needed >= lowEnd_) return;

        // Coarse search, then single samples, then a parabola.
        double best = guess, top = -2;
        const int steps = static_cast<int>(kSearch * period / stride_);
        for (int i = -steps; i <= steps; ++i) {
            const double s = similarity(m.wave, guess + i * stride_, period, stride_) - 0.02 * std::abs(i) / (steps + 1);
            if (s > top) { top = s; best = guess + i * stride_; }
        }
        const double origin = std::round(m.wave), centre = std::round(best);
        double fine = centre;
        top = -2;
        for (int i = -stride_; i <= stride_; ++i) {
            const double s = similarity(origin, centre + i, period, std::max(1, stride_ / 2));
            if (s > top) { top = s; fine = centre + i; }
        }
        const double lo = similarity(origin, fine - 1, period, std::max(1, stride_ / 2));
        const double hi = similarity(origin, fine + 1, period, std::max(1, stride_ / 2));
        const double curve = lo - 2 * top + hi;
        const double fraction = curve < -1e-12 ? std::clamp(0.5 * (lo - hi) / curve, -0.5, 0.5) : 0.0;

        Mark next;
        next.wave = top > 0.3 ? fine + fraction + (m.wave - origin) : guess;
        next.period = period;
        const double pull = energyShift(next.wave + m.shift, period);
        next.shift = std::clamp(m.shift + std::clamp(pull, -kShiftRate * period, kShiftRate * period), -kMaxShift * period, kMaxShift * period);
        marks_[static_cast<std::size_t>(markCount_++ % kMarks)] = next;
    }
}

const PsolaShifter::Mark& PsolaShifter::nearestMark(double time) const noexcept
{
    std::int64_t best = markCount_ - 1;
    const std::int64_t oldest = std::max<std::int64_t>(0, markCount_ - kMarks);
    const auto wave = [this](std::int64_t i) { return marks_[static_cast<std::size_t>(i % kMarks)].wave; };
    while (best > oldest && std::abs(wave(best - 1) - time) <= std::abs(wave(best) - time)) --best;
    return marks_[static_cast<std::size_t>(best % kMarks)];
}

// Begins a voiced run at the first pulse whose whole window is still unrendered.
void PsolaShifter::tryStart(std::int64_t from) noexcept
{
    if (tracks_ == 0) return;
    const auto entry = [this](std::int64_t i) -> const Track& { return track_[static_cast<std::size_t>(i % kTrack)]; };
    const Track& newest = entry(tracks_ - 1);
    double start = std::max(static_cast<double>(from), fadeOutTo_);
    double period = std::clamp(periodOf(trackAt(start).sung), minPeriod_, maxPeriod_);
    start += period + 1;
    if (!trackAt(start).voiced) {
        std::int64_t i = std::max<std::int64_t>(0, tracks_ - kTrack);
        while (i < tracks_ && (static_cast<double>(entry(i).time) < start || !entry(i).voiced)) ++i;
        if (i == tracks_) return;
        start = static_cast<double>(entry(i).time);
        period = std::clamp(periodOf(entry(i).sung), minPeriod_, maxPeriod_);
        start = std::max(start, static_cast<double>(from) + period + 1);
    } else if (static_cast<double>(newest.time) < start && !newest.voiced) {
        return;
    }

    if (!trackAt(start + period).voiced) return;    // too short to be worth a run

    // Look for the pulse in the newest complete period, then step forward to the start.
    const double end = std::min(start + period, static_cast<double>(lowEnd_) - 0.7 * period - 4 * stride_);
    if (end - 1.5 * period < 0) return;
    const double pulse = end - 0.5 * period + energyShift(end - 0.5 * period, period);
    marks_[0] = {pulse, 0, period};
    markCount_ = 1;
    extendMarks();
    double at = pulse;
    std::int64_t i = 1;
    while (at < start) at = i < markCount_ ? marks_[static_cast<std::size_t>(i++ % kMarks)].wave : at + period;

    state_ = State::running;
    addGrain(at, true);
}

void PsolaShifter::addGrain(double at, bool first) noexcept
{
    const Point p = trackAt(at);
    const double period = std::clamp(periodOf(p.sung), minPeriod_, maxPeriod_);
    const double speed = std::exp2(p.formant / 12), ratio = std::exp2((p.wanted - p.sung) / 12);
    const Mark& m = nearestMark(at);

    Grain g;
    g.speed = speed;
    g.source = m.wave + m.shift;
    g.at = at + m.shift / speed;
    g.right = std::min(period, period / speed);
    g.left = first ? g.right : last_.right;
    if (first) g.at = std::max(g.at, static_cast<double>(rendered_) + g.left);
    else g.left = std::clamp(g.at - static_cast<double>(rendered_), 1.0, g.left);   // never open mid-window
    const double wanted = std::sqrt(speed / ratio);
    gain_ = first ? wanted : gain_ + kGainGlide * (wanted - gain_);
    g.gain = gain_;
    while (g.table < kTables - 1 && speed > kTableSpeed[static_cast<std::size_t>(g.table)] * 1.02) ++g.table;
    g.live = true;
    for (auto& slot : grains_)
        if (!slot.live) { slot = g; break; }
    if (first) { fadeInFrom_ = g.at - g.left; fadeInTo_ = g.at; }
    phaseTime_ = at;
    last_ = g;
}

// The run ends on its newest grain: the dry sound rises as that grain falls.
void PsolaShifter::finish(const PitchRing<float>& input) noexcept
{
    state_ = State::leaving;
    fadeOutFrom_ = std::max(last_.at, static_cast<double>(rendered_));
    fadeOutTo_ = last_.at + last_.right;
    double cross = 0, wet = 1e-12, dry = 1e-12;
    const double step = std::max(1.0, last_.right / 64);
    for (double t = fadeOutFrom_; t < fadeOutTo_; t += step) {
        const double u = last_.gain * read(input, last_.source + last_.speed * (t - last_.at), last_.table);
        const double v = input[static_cast<std::int64_t>(t)];
        cross += u * v;
        wet += u * u;
        dry += v * v;
    }
    fadeMatch_ = std::clamp(cross / std::sqrt(wet * dry), -0.5, 1.0);
}

void PsolaShifter::renderGrain(Grain& g, const PitchRing<float>& input, std::int64_t from, std::int64_t to) noexcept
{
    const auto a = std::max(from, static_cast<std::int64_t>(std::ceil(g.at - g.left)));
    const auto b = std::min(to, static_cast<std::int64_t>(std::ceil(g.at + g.right)));
    for (std::int64_t t = a; t < b; ++t) {
        const double u = static_cast<double>(t) - g.at;
        const double window = u < 0 ? rise(1 + u / g.left) : rise(1 - u / g.right);
        wet_[t] += static_cast<float>(g.gain * window) * read(input, g.source + g.speed * u, g.table);
    }
    if (static_cast<double>(to) > g.at + g.right) g.live = false;
}

void PsolaShifter::renderDry(std::int64_t from, std::int64_t to) noexcept
{
    for (std::int64_t t = from; t < to; ++t) {
        const auto x = static_cast<double>(t);
        double dry = 1;
        if (state_ == State::running || (state_ == State::leaving && x < fadeInTo_)) {
            dry = x < fadeInFrom_ ? 1.0 : 1.0 - rise((x - fadeInFrom_) / (fadeInTo_ - fadeInFrom_));
        } else if (state_ == State::leaving) {
            dry = rise((x - fadeOutFrom_) / std::max(1.0, fadeOutTo_ - fadeOutFrom_));
            const double match = 1.0 / std::sqrt(std::max(0.1, 1 - 2 * dry * (1 - dry) * (1 - fadeMatch_)));
            wet_[t] *= static_cast<float>(match);
            dry *= match;
        }
        dry_[t] = static_cast<float>(dry);
    }
}

void PsolaShifter::render(const PitchRing<float>& input, const PitchRing<float>& low, std::int64_t lowEnd,
                          int stride, std::int64_t count) noexcept
{
    low_ = &low;
    lowEnd_ = lowEnd;
    stride_ = stride;
    count_ = count;
    const std::int64_t from = rendered_, to = count - latency_ + tick_;
    if (to <= from) return;

    if (state_ == State::leaving && static_cast<double>(from) >= fadeOutTo_) state_ = State::idle;
    if (state_ == State::idle) tryStart(from);
    if (state_ == State::running) {
        extendMarks();
        for (;;) {
            const double rough = std::clamp(periodOf(trackAt(phaseTime_).wanted), 0.45 * minPeriod_, 2.1 * maxPeriod_);
            const double step = std::clamp(periodOf(trackAt(phaseTime_ + 0.5 * rough).wanted), 0.45 * minPeriod_, 2.1 * maxPeriod_);
            // Plan as soon as the next window opens or the newest grain starts to fall.
            const double opens = std::min(last_.at, last_.at + step - 1.05 * last_.right) - 1;
            if (opens >= static_cast<double>(to)) break;
            if (!trackAt(phaseTime_ + step).voiced) { finish(input); break; }
            addGrain(phaseTime_ + step, false);
        }
    }
    for (auto& g : grains_)
        if (g.live) renderGrain(g, input, from, to);
    renderDry(from, to);
    rendered_ = to;
}

float PsolaShifter::take(const PitchRing<float>& input, std::int64_t time) noexcept
{
    const float dry = dry_[time], wet = wet_[time];
    wet_[time] = 0;
    const float x = time < 0 ? 0.0f : input[time];
    return dry == 1.0f && wet == 0.0f ? x : dry * x + wet;
}

} // namespace nefes
