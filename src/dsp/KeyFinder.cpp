// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/KeyFinder.h"

#include <algorithm>
#include <cmath>

namespace nefes {

namespace {
// How often each degree is sung, from the tonic up. In the spirit of the key profiles of
// Krumhansl & Kessler (1982) and Temperley (2007), but with notes outside the scale made
// rare. Minor allows a little of the raised seventh.
using Profile = std::array<double, 12>;
constexpr Profile kMajor {0.200, 0.012, 0.150, 0.012, 0.170, 0.110, 0.012, 0.200, 0.012, 0.090, 0.020, 0.070};
constexpr Profile kMinor {0.200, 0.012, 0.120, 0.170, 0.012, 0.120, 0.012, 0.190, 0.080, 0.015, 0.090, 0.040};
// The last note of a phrase tells the tonic better than any other note does.
constexpr Profile kMajorEnd {0.460, 0.010, 0.110, 0.010, 0.130, 0.040, 0.010, 0.170, 0.010, 0.030, 0.010, 0.040};
constexpr Profile kMinorEnd {0.460, 0.010, 0.080, 0.130, 0.010, 0.050, 0.010, 0.170, 0.030, 0.010, 0.040, 0.030};

// Cutting the pitch into notes.
constexpr double kSmooth = 0.040;           // seconds; hides jitter and most vibrato
constexpr double kSameNote = 0.60;          // semitones from the centre of the note so far
constexpr double kSkip = 0.060;             // the scoop at the start does not count
constexpr double kShortest = 0.120;
constexpr double kPhraseEnd = 0.35;         // silence after the last note
constexpr double kUsualNote = 0.25, kLeastWeight = 0.5, kMostWeight = 1.8;

// Weighing the notes.
constexpr double kOffPitch = 0.25;          // standard deviation of a sung note, semitones
constexpr double kStray = 0.06;             // share of notes that mean nothing
constexpr int kMiddle = 4;                  // of the nine tunings, 0.4 semitones flat to 0.4 sharp
constexpr double kTuningStep = 0.1, kTuningSpread = 0.15;
constexpr double kUntrustedTuning = 0.35;   // nearly between two keys
constexpr double kEndWeight = 0.5;
constexpr double kCaution = 0.6;            // the notes of a melody are not independent

// Memory, counted in notes of usual length.
constexpr double kSongMemory = 80.0, kRecentMemory = 16.0;

// Being sure. A wrong answer is worse than a late one.
constexpr double kEnoughNotes = 8.0;
constexpr double kSure = 0.97;              // probability of the seven notes
constexpr double kEnoughGain = 6.0;         // log likelihood over free pitches, in all
constexpr double kGainPerNote = 0.4;        // and per note: talking and atonal lines stay below it
constexpr double kDropped = 0.60;           // the offer is withdrawn below this
constexpr double kDoubtful = 0.30;          // or when the latest notes fit it no better than this
constexpr double kPreferred = 1.0;          // log odds before the offer moves to the relative key

double tuningAt(int t) { return (t - kMiddle) * kTuningStep; }
double tuningPrior(int t) { return -0.5 * (tuningAt(t) / kTuningSpread) * (tuningAt(t) / kTuningSpread); }

// The major or minor key with the same notes.
int relative(int key) { return key < 12 ? 12 + (key + 9) % 12 : (key - 12 + 3) % 12; }

// Probability density of one sung note: near a note of the key, or anywhere.
double likelihood(double pitch, int key, double tuning, bool phraseEnd)
{
    const Profile& profile = key < 12 ? (phraseEnd ? kMajorEnd : kMajor) : (phraseEnd ? kMinorEnd : kMinor);
    const double degree = pitch - tuning - key % 12, low = std::floor(degree);
    double sum = kStray / 12;
    for (int n = 0; n <= 1; ++n) {
        const double off = (degree - low - n) / kOffPitch;
        const auto step = static_cast<std::size_t>(((static_cast<int>(low) + n) % 12 + 12) % 12);
        sum += (1 - kStray) * profile[step] * std::exp(-0.5 * off * off) / (kOffPitch * 2.5066);
    }
    return sum;
}
}

void KeyFinder::prepare(double frameSeconds) noexcept
{
    dt_ = frameSeconds;
    interrupt();
}

void KeyFinder::interrupt() noexcept
{
    holding_ = false;
    silence_ = 0;
    lastWeight_ = 0;
}

void KeyFinder::forget() noexcept
{
    interrupt();
    song_ = recent_ = {};
    offered_ = -1;
    packed_.store(0, std::memory_order_relaxed);
}

void KeyFinder::beginNote(double pitch) noexcept
{
    holding_ = true;
    smooth_ = centre_ = pitch;
    sum_ = age_ = 0;
    count_ = 0;
}

void KeyFinder::endNote() noexcept
{
    holding_ = false;
    if (age_ < kShortest || count_ == 0) return;
    lastPitch_ = sum_ / count_;
    lastWeight_ = std::clamp(std::sqrt(age_ / kUsualNote), kLeastWeight, kMostWeight);
    learn(lastPitch_, lastWeight_, false);
}

void KeyFinder::push(bool voiced, double pitch) noexcept
{
    if (!voiced) {
        if (holding_) endNote();
        silence_ += dt_;
        if (lastWeight_ > 0 && silence_ > kPhraseEnd) {
            learn(lastPitch_, kEndWeight, true);
            lastWeight_ = 0;
        }
        return;
    }
    silence_ = 0;
    if (!holding_) beginNote(pitch);
    smooth_ += (1 - std::exp(-dt_ / kSmooth)) * (pitch - smooth_);
    if (std::abs(smooth_ - centre_) > kSameNote) {
        endNote();
        beginNote(pitch);
    }
    age_ += dt_;
    if (age_ <= kSkip) {
        centre_ = smooth_;
        return;
    }
    sum_ += pitch;
    ++count_;
    centre_ = sum_ / count_;
}

void KeyFinder::learn(double pitch, double weight, bool phraseEnd) noexcept
{
    song_.fade(1 - weight / kSongMemory);
    recent_.fade(1 - weight / kRecentMemory);
    for (int t = 0; t < kTunings; ++t)
        for (int k = 0; k < kKeys; ++k) {
            const auto fit = static_cast<float>(weight * std::log(likelihood(pitch, k, tuningAt(t), phraseEnd)));
            song_.score[static_cast<std::size_t>(t)][static_cast<std::size_t>(k)] += fit;
            recent_.score[static_cast<std::size_t>(t)][static_cast<std::size_t>(k)] += fit;
        }
    for (Evidence* e : {&song_, &recent_}) {
        e->chance += static_cast<float>(weight * std::log(1.0 / 12));
        e->weight += static_cast<float>(weight);
    }
    decide();
}

void KeyFinder::Evidence::fade(double keep) noexcept
{
    const auto k = static_cast<float>(keep);
    for (auto& row : score)
        for (float& s : row) s *= k;
    chance *= k;
    weight *= k;
}

KeyFinder::Verdict KeyFinder::judge(const Evidence& e) noexcept
{
    Verdict v;
    if (e.weight <= 0) return v;
    double top = -1e30, bestTuning = 0;
    std::array<double, kKeys> sum {};
    for (int t = 0; t < kTunings; ++t) {
        for (std::size_t k = 0; k < kKeys; ++k)
            if (const double s = e.score[static_cast<std::size_t>(t)][k] + tuningPrior(t); s > top) {
                top = s;
                bestTuning = tuningAt(t);
            }
    }
    double all = 0;
    for (int t = 0; t < kTunings; ++t) {
        for (std::size_t k = 0; k < kKeys; ++k) {
            const double p = std::exp(kCaution * (e.score[static_cast<std::size_t>(t)][k] + tuningPrior(t) - top));
            sum[k] += p;
            all += p;
        }
    }
    double most = -1;
    for (int k = 0; k < kKeys; ++k) {
        const double pair = sum[static_cast<std::size_t>(k)] + sum[static_cast<std::size_t>(relative(k))];
        v.each[static_cast<std::size_t>(k)] = static_cast<float>(std::log(sum[static_cast<std::size_t>(k)] / all + 1e-30));
        if (pair > most * 1.000001 || (k == relative(v.key) && sum[static_cast<std::size_t>(k)] > sum[static_cast<std::size_t>(v.key)])) {
            most = std::max(most, pair);
            v.key = k;
        }
    }
    v.share = static_cast<float>(most / all);
    const double gain = top - e.chance;
    v.sure = v.share > kSure && e.weight > kEnoughNotes && gain > kEnoughGain && gain > kGainPerNote * e.weight
          && std::abs(bestTuning) < kUntrustedTuning;
    return v;
}

double KeyFinder::Verdict::pair(int k) const noexcept
{
    return std::exp(each[static_cast<std::size_t>(k)]) + std::exp(each[static_cast<std::size_t>(relative(k))]);
}

void KeyFinder::decide() noexcept
{
    const Verdict recent = judge(recent_);
    Verdict song = judge(song_);
    const auto sameNotes = [](int a, int b) { return a == b || a == relative(b); };
    // A new song, or a new part of it: what was heard before no longer counts.
    if (recent.sure && !sameNotes(recent.key, song.key)) {
        song_ = recent_;
        song = recent;
    }
    // The latest notes hardly fit: better no answer than an outdated one.
    if (recent.pair(song.key) < kDoubtful) offered_ = -1;
    else if (song.sure && (offered_ < 0 || !sameNotes(offered_, song.key)
                      || song.each[static_cast<std::size_t>(song.key)] > song.each[static_cast<std::size_t>(offered_)] + kPreferred))
        offered_ = song.key;
    else if (offered_ >= 0 && (!sameNotes(offered_, song.key) || song.share < kDropped))
        offered_ = -1;

    const int key = offered_ >= 0 ? offered_ : song.key;
    const double heard = std::min(1.0, song_.weight / kEnoughNotes);
    const auto level = static_cast<std::uint32_t>(std::lround(65535 * std::clamp(song.share * heard, 0.0, 1.0)));
    packed_.store(static_cast<std::uint32_t>(key % 12) | static_cast<std::uint32_t>(key < 12 ? 1 : 2) << 4
                      | static_cast<std::uint32_t>(offered_ >= 0) << 8 | level << 16, std::memory_order_relaxed);
}

KeyGuess KeyFinder::guess() const noexcept
{
    const std::uint32_t p = packed_.load(std::memory_order_relaxed);
    return {static_cast<int>(p & 15), static_cast<int>(p >> 4 & 15), static_cast<float>(p >> 16) / 65535.0f, (p >> 8 & 1) != 0};
}

} // namespace nefes
