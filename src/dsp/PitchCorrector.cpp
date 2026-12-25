// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PitchCorrector.h"

#include <cmath>

namespace nefes {

namespace {
// Bit n = semitone n above the key, in the order of kScaleNames.
constexpr unsigned degrees(std::initializer_list<int> list)
{
    unsigned m = 0;
    for (int d : list) m |= 1u << d;
    return m;
}
constexpr std::array<unsigned, 8> kScales {
    0xfff,
    degrees({0, 2, 4, 5, 7, 9, 11}),
    degrees({0, 2, 3, 5, 7, 8, 10}),
    degrees({0, 2, 3, 5, 7, 8, 11}),
    degrees({0, 2, 4, 7, 9}),
    degrees({0, 3, 5, 7, 10}),
    degrees({0, 2, 3, 5, 7, 9, 10}),
    degrees({0, 1, 3, 5, 7, 8, 10}),
};

constexpr double kMargin = 0.20;            // semitones past the midpoint before a switch counts
constexpr double kDecisive = 0.80, kDecisiveSlow = 0.95;    // this far past the midpoint switches at once
constexpr double kHoldGap = 0.080;          // seconds a note survives a consonant
constexpr double kAverageTime = 0.060;      // removes vibrato from the note decision
constexpr double kSettleTime = 0.015;
constexpr double kArrived = 0.35, kRestTime = 0.015;    // at rest this near to another note, this long
constexpr double kClear = 0.35;             // nearer to the midpoint than this, a move may be a vibrato crest
constexpr double kUnclearTime = 0.045;

// Opening of a phrase or syllable: scoops are judged by where they are heading.
constexpr double kOpening = 0.060, kLongestOpening = 0.120;
constexpr double kOpeningWait = 0.013, kOpeningMargin = 0.05, kOpeningAverage = 0.005;
constexpr double kCalm = 0.010, kCalmMargin = 0.01;     // a pitch at rest needs hardly any margin
constexpr double kSlopeTime = 0.032;
constexpr double kSlopeDoubt = 1.5;         // standard errors taken off a slope: jitter is not a scoop
constexpr double kLanding = 0.035;          // seconds; decay of a typical scoop
constexpr double kStill = 4.0;              // semitones per second; slower is not a scoop
constexpr double kFarthestLanding = 1.5, kOpeningOver = 0.020;

constexpr double kVibratoHold = 0.050;      // longer than a vibrato crest

// Held notes: the note is judged again on the centre of what is being sung.
constexpr double kMoved = 0.50;             // the centre moved this far: another note, judge afresh
constexpr double kCycle = 0.200;            // about one vibrato cycle; its mean ignores vibrato
constexpr double kCycleHold = 0.110;        // outlasts the ripple a slow vibrato leaves in that mean
constexpr double kRipple = 0.25, kClearHold = 0.020;  // more than any ripple can explain: decide sooner
constexpr double kSteady = 0.100;           // a pitch steady for this long needs no full cycle
constexpr double kSteadyRatio = 1.75;        // distance past the midpoint relative to the movement
constexpr double kFirstMargin = 0.03, kLaterMargin = 0.08;
constexpr double kSlowAverage = 0.100, kSlowMargin = 0.06, kSlowHold = 0.100;
constexpr double kSwingKnown = 0.100;       // history needed to recognise vibrato
constexpr double kSwingSkip = 0.080;         // longer than kVibratoHold, or a new note would excuse itself
constexpr double kSwingSlack = 1.2, kSwingFloor = 0.03, kMaxSwing = 1.2;
constexpr double kNewSyllable = 0.020;      // an unvoiced gap this long starts a new note history
constexpr double kAgreed = 0.150;           // by then any scoop has left the cycle
constexpr double kBounce = 0.105;           // longest half cycle of a vibrato
constexpr double kMaxBounce = 3.0;          // wider jumps are octave errors, not vibrato
constexpr double kMaxSpan = 3.0;            // a history spanning more is not one held note
constexpr double kStep = 0.60;              // smaller moves are not steps to another note
constexpr double kLateGlide = 0.040;
constexpr double kHumanizeStart = 0.120, kHumanizeRamp = 0.250, kHumanizeMs = 150.0;
constexpr double kParamGlide = 0.010;

double approach(double dt, double tau) { return tau <= 0 ? 1.0 : 1.0 - std::exp(-dt / tau); }
}

void PitchCorrector::prepare(double frameSeconds)
{
    dt_ = frameSeconds;
    const auto frames = [this](double seconds) { return std::clamp(static_cast<int>(std::lround(seconds / dt_)), 1, kHistory); };
    cycleFrames_ = frames(kCycle);
    steadyFrames_ = frames(kSteady);
    swingFrames_ = frames(kSwingKnown);
    skipFrames_ = frames(kSwingSkip);
    slopeFrames_ = frames(kSlopeTime);
    lateGlide_ = approach(dt_, kLateGlide);
    glide_ = approach(dt_, kParamGlide);
    reset();
}

void PitchCorrector::reset() noexcept
{
    active_ = false;
    fresh_ = true;
    note_ = average_ = age_ = phrase_ = pastRaw_ = pastAverage_ = 0;
    gap_ = 1;
    steps_ = 0;
    revised_ = 0;
    forget();
    amount_ = amountTarget_;
    transpose_ = transposeTarget_;
    reference_ = referenceTarget_;
}

void PitchCorrector::setParams(const ParamValues& p) noexcept
{
    const auto scale = static_cast<std::size_t>(std::clamp(p.index(P::tuneScale), 0, 7));
    const int key = std::clamp(p.index(P::tuneKey), 0, 11);
    if (kScales[scale] != mask_ || key != key_) scaleChanged_ = true;
    mask_ = kScales[scale];
    key_ = key;
    speedMs_ = p.get(P::tuneSpeed);
    humanize_ = p.get(P::tuneHumanize) * 0.01;
    amountTarget_ = p.get(P::tuneAmount) * 0.01;
    transposeTarget_ = p.get(P::tuneTranspose);
    referenceTarget_ = 12.0 * std::log2(std::max(1.0f, p.get(P::tuneReference)) / 440.0);
    if (fresh_) {
        amount_ = amountTarget_;
        transpose_ = transposeTarget_;
        reference_ = referenceTarget_;
    }
}

bool PitchCorrector::allowed(int note) const noexcept { return (mask_ >> (((note - key_) % 12 + 12) % 12)) & 1u; }

double PitchCorrector::nearest(double pitch) const noexcept
{
    const int centre = static_cast<int>(std::lround(pitch));
    int best = centre;
    double least = 1e9;
    for (int n = centre - 4; n <= centre + 4; ++n) {
        if (allowed(n) && std::abs(n - pitch) < least) { least = std::abs(n - pitch); best = n; }
    }
    return best;
}

void PitchCorrector::forget() noexcept
{
    heard_ = 0;
    pastCentre_ = agreed_ = pastSlow_ = 0;
    settled_ = false;
}

// `frames` of history, ending `skip` frames ago.
PitchCorrector::Span PitchCorrector::recent(int frames, int skip) const noexcept
{
    const int n = std::min(frames, heard_ - skip);
    if (n <= 0) return {};
    double sum = 0, low = 1e9, high = -1e9;
    for (int i = 1; i <= n; ++i) {
        const double p = history_[static_cast<std::size_t>((write_ - i - skip + 2 * kHistory) % kHistory)];
        sum += p;
        low = std::min(low, p);
        high = std::max(high, p);
    }
    return {sum / n, low, high};
}

// Slow movement: spread of the averages of three consecutive parts, which cancels
// the natural jitter of a voice.
double PitchCorrector::movement(int frames) const noexcept
{
    const int third = std::max(1, frames / 3);
    const double a = recent(third, 0).mean, b = recent(third, third).mean, c = recent(third, 2 * third).mean;
    return std::max({a, b, c}) - std::min({a, b, c});
}

// How far a pitch lies past the midpoint between the held note and its rival.
double PitchCorrector::past(double pitch) const noexcept
{
    const double rival = nearest(pitch);
    return rival == note_ ? -1.0 : std::abs(pitch - note_) - 0.5 * std::abs(rival - note_);
}

void PitchCorrector::changeNote(double next, bool late) noexcept
{
    if (next == note_) return;
    if (late) kick_ = note_ - next;         // keep sounding where we are, then glide over
    // Bouncing between the same two notes at vibrato speed is not a melody: keep the
    // history, so the swing can be recognised.
    bounces_ = next == previous_ && age_ < kBounce && std::abs(next - note_) <= kMaxBounce ? bounces_ + 1 : 0;
    previous_ = note_;
    note_ = next;
    age_ = 0;
    pastRaw_ = pastAverage_ = 0;
    pastCentre_ = agreed_ = pastSlow_ = 0;
    if (!late && bounces_ < 1) forget();    // a late verdict judged this very history
    settled_ = late || bounces_ >= 1;
}

// A held note must end on the scale note nearest to its centre, however it was
// approached. The first verdict on a note needs almost no margin; later ones need
// more, so a slow drift around the midpoint cannot make the note alternate.
void PitchCorrector::judgeHeldNote() noexcept
{
    if (!settled_ && heard_ >= steadyFrames_) {
        const double centre = recent(steadyFrames_, 0).mean, beyond = past(centre);
        if (beyond > kFirstMargin && beyond > kSteadyRatio * movement(steadyFrames_)) {
            changeNote(nearest(centre), true);
            centre_ = centre;
            return;
        }
    }
    if (heard_ < cycleFrames_) return;
    const Span s = recent(cycleFrames_, 0);
    if (s.high - s.low > kMaxSpan) return;
    const double ripple = kRipple * 0.5 * (s.high - s.low);
    const double beyond = past(s.mean);
    agreed_ = beyond <= 0 ? agreed_ + dt_ : 0.0;
    if (agreed_ >= kAgreed && !settled_) {      // the held note is confirmed
        settled_ = true;
        centre_ = s.mean;
    }
    if (settled_ && std::abs(s.mean - centre_) > kMoved) settled_ = false;

    // Last word: over a longer time even a small distance past the midpoint is certain.
    const bool longHeld = settled_ && heard_ == kHistory;      // any scoop has left the mean
    slow_ = longHeld ? slow_ + approach(dt_, kSlowAverage) * (s.mean - slow_) : s.mean;
    pastSlow_ = longHeld && past(slow_) > kSlowMargin ? pastSlow_ + dt_ : 0.0;
    if (pastSlow_ >= kSlowHold) {
        changeNote(nearest(slow_), true);
        centre_ = s.mean;
        return;
    }
    pastCentre_ = beyond > (settled_ ? kLaterMargin + ripple : kFirstMargin) ? pastCentre_ + dt_ : 0.0;
    if (pastCentre_ >= (beyond > ripple ? kClearHold : kCycleHold)) {
        changeNote(nearest(s.mean), true);
        centre_ = s.mean;
    }
}

void PitchCorrector::hear(double pitch) noexcept
{
    history_[static_cast<std::size_t>(write_)] = pitch;
    write_ = (write_ + 1) % kHistory;
    heard_ = std::min(heard_ + 1, kHistory);
}

// Least-squares slope of the newest pitches, semitones per second.
double PitchCorrector::slope() const noexcept
{
    const int n = std::min(slopeFrames_, heard_);
    if (n < 4) return 0;
    const double mean = recent(n, 0).mean;
    double sum = 0, weight = 0, power = 0;
    for (int i = 0; i < n; ++i) {
        const double x = 0.5 * (n - 1) - i;
        const double y = history_[static_cast<std::size_t>((write_ - 1 - i + 2 * kHistory) % kHistory)] - mean;
        sum += x * y;
        weight += x * x;
        power += y * y;
    }
    const double rise = sum / weight, scatter = std::sqrt(std::max(0.0, power - rise * sum) / (n * weight));
    return std::copysign(std::max(0.0, std::abs(rise) - kSlopeDoubt * scatter), rise) / dt_;
}

// The first estimates of a phrase are the least reliable and often part of a scoop, so
// the opening note stays open to revision until the pitch has come to rest.
void PitchCorrector::judgeOpening(double pitch) noexcept
{
    const double speed = slope();
    const double moving = std::copysign(std::max(0.0, std::abs(speed) - kStill), speed);
    const double landing = average_ + std::clamp(kLanding * moving, -kFarthestLanding, kFarthestLanding);
    calm_ = moving == 0 ? calm_ + dt_ : 0.0;
    pastRaw_ = past(landing) > (calm_ >= kCalm ? kCalmMargin : kOpeningMargin) ? pastRaw_ + dt_ : 0.0;
    if (pastRaw_ >= kOpeningWait) {
        note_ = nearest(landing);
        pastRaw_ = 0;
        rewrite(true);
    }
    if (phrase_ >= kLongestOpening || (phrase_ >= kOpening && calm_ >= kOpeningOver)) {
        opening_ = false;
        average_ = pitch;
    }
}

// After a rest the nearest note is as good as any; after a consonant the note before it
// stays the better guess unless the new pitch is clearly nearer to another.
void PitchCorrector::startSyllable(double pitch) noexcept
{
    if (!active_ || past(pitch) > kMargin) note_ = nearest(pitch);
    average_ = pitch;
    age_ = phrase_ = pastRaw_ = pastAverage_ = calm_ = 0;
    previous_ = -1000;
    bounces_ = 0;
    forget();
    hear(pitch);
    scaleChanged_ = false;
    active_ = opening_ = true;
}

void PitchCorrector::updateNote(double pitch) noexcept
{
    // Movement within the swing this note already had is vibrato, not a new note. The
    // newest stretch is left out, or a slide to the next note would excuse itself.
    const Span known = recent(cycleFrames_, skipFrames_);
    const double swing = 0.5 * (known.high - known.low);
    const bool vibrato = heard_ >= swingFrames_ + skipFrames_ && swing <= kMaxSwing
                      && std::abs(pitch - 0.5 * (known.high + known.low)) <= kSwingSlack * swing + kSwingFloor;

    hear(pitch);
    average_ += approach(dt_, opening_ ? kOpeningAverage : kAverageTime) * (pitch - average_);

    if (opening_) {
        judgeOpening(pitch);
        return;
    }
    if (scaleChanged_) {
        changeNote(nearest(pitch), false);
        average_ = pitch;
        scaleChanged_ = false;
        return;
    }

    const double raw = vibrato ? -1.0 : past(pitch);
    pastRaw_ = raw > kMargin ? pastRaw_ + dt_ : 0.0;
    pastAverage_ = past(average_) > kMargin ? pastAverage_ + dt_ : 0.0;

    // Hard tuning wants the new note quickly; slower settings wait out vibrato crests.
    const double blend = std::clamp((speedMs_ - 5.0) / 15.0, 0.0, 1.0);
    const double quick = raw > kClear ? kSettleTime : kUnclearTime;
    const double wait = quick + blend * (kVibratoHold - quick);
    const double decisive = kDecisive + blend * (kDecisiveSlow - kDecisive);
    // At rest near the middle of another note: it has arrived. A vibrato crest turns back sooner.
    const bool rests = raw > kMargin && std::abs(pitch - nearest(pitch)) < kArrived && std::abs(slope()) < kStill;
    rest_ = rests ? rest_ + dt_ : 0.0;
    const bool follows = raw > kMargin;     // never switch away from what is being sung now
    if (raw > decisive || rest_ >= kRestTime || pastRaw_ >= wait || (follows && pastAverage_ >= kSettleTime)) {
        // The singer hardly moved: this corrects an earlier choice, so glide and keep the
        // history, which is still that of this note. A real step jumps.
        const bool late = heard_ >= swingFrames_ && std::abs(pitch - known.mean) < kStep;
        changeNote(nearest(pitch), late);
        if (!late) rewrite(false);
        settled_ = false;
        average_ = centre_ = pitch;
        return;
    }
    judgeHeldNote();
}

// Frames that are not sung out yet follow a changed mind: the whole opening, or back to
// where the pitch crossed the midpoint. How many still matter is up to the shifter.
void PitchCorrector::rewrite(bool wholeOpening) noexcept
{
    const int frames = static_cast<int>(std::min<std::int64_t>(kRecall, steps_));
    for (int back = 1; back <= frames; ++back) {
        const Step& s = step(back);
        if (!s.voiced || (!wholeOpening && std::abs(s.sung - note_) > std::abs(s.sung - s.note))) break;
        step(back).note = note_;
        revised_ = back;
        if (s.starts) break;
    }
}

// Smooths the correction, not the pitch: vibrato faster than the time constant survives.
void PitchCorrector::sound(Step& now, const Step& before) const noexcept
{
    now.offset = (now.starts ? 0.0 : before.offset) + now.kick;
    now.offset -= lateGlide_ * now.offset;
    now.age = now.starts || now.note != before.note ? dt_ : before.age + dt_;
    const double from = now.starts && now.rested ? 0.0 : before.correction;
    const double relax = std::clamp((now.age - kHumanizeStart) / kHumanizeRamp, 0.0, 1.0);
    const double tauMs = speedMs_ + humanize_ * relax * kHumanizeMs * std::min(1.0, speedMs_ / 10.0);
    now.correction = from + approach(dt_, tauMs * 0.001) * (now.note + now.offset - now.sung - from);
}

PitchCorrector::Result PitchCorrector::result(const Step& s) const noexcept
{
    const double correction = s.amount * s.correction;
    return {s.note, s.sung + s.reference + correction + s.transpose, correction};
}

PitchCorrector::Result PitchCorrector::process(bool voiced, double pitch) noexcept
{
    fresh_ = false;
    revised_ = 0;
    kick_ = 0;
    amount_ += glide_ * (amountTarget_ - amount_);
    transpose_ += glide_ * (transposeTarget_ - transpose_);
    reference_ += glide_ * (referenceTarget_ - reference_);

    const double sung = pitch - reference_;
    Step now = steps_ > 0 ? step(1) : Step {};
    now.voiced = voiced;
    if (!voiced) {
        gap_ += dt_;
        if (gap_ > kNewSyllable) forget();
        if (gap_ > kHoldGap) active_ = false;
        remember(now);
        return result(now);
    }

    now.rested = !active_;
    now.starts = !active_ || gap_ > kNewSyllable;
    if (now.starts) startSyllable(sung);
    else updateNote(sung);
    gap_ = 0;
    age_ += dt_;
    phrase_ += dt_;

    now.sung = sung;
    now.note = note_;
    now.kick = kick_;
    now.amount = amount_;
    now.transpose = transpose_;
    now.reference = reference_;
    for (int back = revised_; back >= 1; --back) sound(step(back), step(back + 1));
    sound(now, steps_ > 0 ? step(1) : Step {});
    remember(now);
    return result(now);
}

} // namespace nefes
