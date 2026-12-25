// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Acceptance tests for the tuner (docs/design/TUNE.md). Output is judged by the
// independent harmonic fit in PitchMeasure.h, never by the plugin's detector.
#include "PitchMeasure.h"
#include "SyntheticVoice.h"
#include "dsp/PitchCorrector.h"
#include "dsp/PitchDetector.h"
#include "dsp/Tuner.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <limits>

using namespace nefes;
using measure::cents;
using measure::percentile;

namespace {

using Samples = std::vector<float>;
constexpr double kRates[] = {44100, 48000, 96000, 192000};

void report(const char* what, double value) { std::printf("  [measured] %-44s %.4f\n", what, value); }

ParamValues tuned(float speed = 0, float humanize = 0)
{
    return defaultValues().with(P::tuneOn, 1).with(P::tuneSpeed, speed).with(P::tuneHumanize, humanize);
}

struct Rig {
    double fs = 48000;
    bool live = false;
    int range = 0, block = 256;
};

// Runs the tuner and removes the reported latency, so output lines up with input.
Samples run(const Samples& in, const ParamValues& p, const Rig& rig = {})
{
    Tuner tuner;
    tuner.prepare(rig.fs, rig.block, rig.live, rig.range);
    tuner.setParams(p);
    tuner.reset();
    const int latency = tuner.latencySamples();
    Samples x = in;
    x.resize(in.size() + static_cast<std::size_t>(latency), 0.0f);
    for (int i = 0; i < static_cast<int>(x.size()); i += rig.block) {
        tuner.setParams(p);
        tuner.process(x.data() + i, std::min(rig.block, static_cast<int>(x.size()) - i));
    }
    return {x.begin() + latency, x.end()};
}

struct Tracking { std::vector<double> errors; int voiced = 0, expected = 0, octave = 0; };

Tracking track(const Samples& x, double fs, const std::function<double(double)>& truth, double lo, double hi, bool live = false)
{
    PitchDetector d;
    d.prepare(fs, lo, hi, live ? 0 : 3);
    Tracking out;
    const double end = static_cast<double>(x.size()) / fs - 0.06;
    for (float v : x) {
        if (!d.push(v)) continue;
        const auto& f = d.frame();
        const double t = static_cast<double>(f.time) / fs;
        if (t < 0.06 || t > end) continue;
        ++out.expected;
        if (!f.voiced) continue;
        ++out.voiced;
        const double e = std::abs(cents(f.hz, truth(t)));
        if (e > 300) ++out.octave; else out.errors.push_back(e);
    }
    return out;
}

double midiHz(double note) { return 440.0 * std::exp2((note - 69) / 12); }
double nearestNoteHz(double hz) { return midiHz(std::round(69 + 12 * std::log2(hz / 440))); }

// Frame-to-frame pitch jitter as the detector reports it for a natural voice:
// about 6 cents, correlated over a few frames.
class Jitter {
public:
    explicit Jitter(unsigned seed, double semitones = 0.06) : rng_(seed), size_(semitones) {}
    double next()
    {
        state_ += 0.25 * (gauss_(rng_) - state_);
        return state_ * size_ / 0.378;      // 0.378 = deviation of the smoothed noise
    }

private:
    std::mt19937 rng_;
    std::normal_distribution<double> gauss_;
    double size_, state_ = 0;
};

void addNoise(Samples& x, double snrDb)
{
    const int n = static_cast<int>(x.size());
    const auto noise = voice::noise(n, measure::rms(x, 0, n) * std::pow(10, -snrDb / 20));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] += noise[i];
}

} // namespace

TEST(PitchDetector, steadyPitchAtEveryRate)
{
    std::vector<double> errors;
    for (double fs : kRates)
        for (double hz : {70.0, 98.3, 146.1, 221.7, 331.0, 498.0, 743.0, 1000.0}) {
            const auto x = voice::sing({.fs = fs, .seconds = 0.4, .hz = [hz](double) { return hz; }, .jitter = 0.002});
            const auto t = track(x, fs, [hz](double) { return hz; }, 65, 1100);
            EXPECT_GT(t.voiced, t.expected * 0.98) << hz << " Hz at " << fs;
            EXPECT_EQ(t.octave, 0) << hz << " Hz at " << fs;
            EXPECT_LE(percentile(t.errors, 0.5), 3.0) << hz << " Hz at " << fs;
            errors.insert(errors.end(), t.errors.begin(), t.errors.end());
        }
    report("steady detection, median cents", percentile(errors, 0.5));
    report("steady detection, 95th percentile cents", percentile(errors, 0.95));
    EXPECT_LE(percentile(errors, 0.5), 2.0);
    EXPECT_LE(percentile(errors, 0.95), 5.0);
}

TEST(PitchDetector, vibratoAndGlide)
{
    const auto vibrato = [](double t) { return 220 * std::exp2(50.0 / 1200 * std::sin(2 * voice::kPi * 5.5 * t)); };
    const auto glide = [](double t) { return 150 * std::exp2(t); };
    const auto a = track(voice::sing({.seconds = 1, .hz = vibrato}), 48000, vibrato, 65, 1100);
    const auto b = track(voice::sing({.seconds = 1, .hz = glide}), 48000, glide, 65, 1100);
    report("vibrato, 95th percentile cents", percentile(a.errors, 0.95));
    report("glide 12 st/s, 95th percentile cents", percentile(b.errors, 0.95));
    EXPECT_LE(percentile(a.errors, 0.95), 15);
    EXPECT_LE(percentile(b.errors, 0.95), 15);
}

TEST(PitchDetector, octaveErrorsAreRare)
{
    for (double snr : {200.0, 20.0}) {
        int octave = 0, voiced = 0, expected = 0, forcedOctave = 0, forcedVoiced = 0;
        for (const auto& vowel : {voice::kAh, voice::kEe, voice::kOo})
            for (double hz : {75.0, 110.0, 155.0, 233.0, 350.0, 466.0, 700.0, 950.0}) {
                auto x = voice::sing({.seconds = 0.5, .hz = [hz](double) { return hz; },
                                      .vowel = [&](double) { return voice::sungAt(vowel, hz); }, .jitter = 0.005, .shimmer = 0.04});
                addNoise(x, snr);
                const auto t = track(x, 48000, [hz](double) { return hz; }, 65, 1100);
                octave += t.octave;
                voiced += t.voiced;
                expected += t.expected;
                EXPECT_LT(t.octave, 3) << hz << " Hz, F1 " << vowel[0].hz << ", SNR " << snr;
            }
        // Reported, not required: first formant left unnaturally far below the pitch.
        for (double hz : {466.0, 700.0, 950.0}) {
            auto x = voice::sing({.seconds = 0.5, .hz = [hz](double) { return hz; },
                                  .vowel = [&](double) { return voice::kEe; }, .jitter = 0.005, .shimmer = 0.04});
            addNoise(x, snr);
            const auto t = track(x, 48000, [hz](double) { return hz; }, 65, 1100);
            forcedOctave += t.octave;
            forcedVoiced += t.voiced;
        }
        report("(info) octave errors, F1 below pitch, %", 100.0 * forcedOctave / forcedVoiced);
        const double rate = 100.0 * octave / voiced;
        report(snr > 100 ? "octave errors clean, %" : "octave errors 20 dB SNR, %", rate);
        report("  voiced frames found, %", 100.0 * voiced / expected);
        EXPECT_LE(rate, snr > 100 ? 0.2 : 1.0);
        EXPECT_GE(voiced, expected * 0.95);
    }
}

TEST(PitchDetector, fryDoesNotLatchOntoTheFormant)
{
    // 45 Hz is below every range: each pulse rings at 700 Hz and must not be tuned as a note.
    const auto x = voice::sing({.seconds = 1, .hz = [](double) { return 45.0; }, .jitter = 0.01, .shimmer = 0.05});
    PitchDetector d;
    d.prepare(48000, 65, 1100, 3);
    int high = 0;
    for (float v : x)
        if (d.push(v) && d.frame().voiced && d.frame().hz > 200) ++high;
    report("fry frames tuned as a formant", high);
    EXPECT_EQ(high, 0);
}

TEST(PitchCorrector, noFlutterOnTheMidpoint)
{
    for (float speed : {0.0f, 25.0f}) {
        PitchCorrector c;
        c.prepare(0.002);
        c.setParams(tuned(speed));
        c.reset();
        double first = 0;
        int changes = 0;
        for (int i = 0; i < 2000; ++i) {
            const double p = 60.5 + 0.15 * std::sin(i * 0.002 * 2 * voice::kPi * 5.5);
            const auto r = c.process(true, p);
            if (i == 10) first = r.note;
            if (i > 10 && r.note != first) ++changes;
        }
        report("note changes on a wobbling midpoint", changes);
        EXPECT_EQ(changes, 0);
    }
}

TEST(PitchCorrector, heldNotesSettleOnTheNearestScaleNote)
{
    // Scoops into notes 30-40 cents off, with and without vibrato and jitter. From 0.55 s
    // after the onset (scoop, then about two vibrato cycles) every frame must hold the
    // scale note nearest to the sung centre. Without vibrato the pitch never steps, so
    // the output must not either; with vibrato that holds once the note has settled.
    constexpr double settling = 0.55;
    struct Case { int scale; double centre, want; };
    std::vector<Case> cases;
    for (double off : {0.30, 0.35, 0.40}) {
        for (int scale : {0, 2, 3})          // chromatic, A minor, A harmonic minor
            for (double note : {59.0, 60.0, 64.0, 65.0}) { cases.push_back({scale, note - off, note}); cases.push_back({scale, note + off, note}); }
        cases.push_back({4, 62 - 2 * off, 62});     // major pentatonic: gaps of two semitones
    }
    int wrong = 0, takes = 0;
    double worstStep = 0, latest = 0;
    for (const auto& k : cases)
        for (float speed : {0.0f, 10.0f, 25.0f, 60.0f, 200.0f})
            for (double scoop : {-2.0, -1.0, 1.0})
                for (double tau : {0.03, 0.05})
                    for (double vibrato : {0.0, 0.35})
                        for (double rate : {4.8, 5.5, 6.5}) {
                            const bool pentatonic = k.scale == 4;
                            PitchCorrector c;
                            c.prepare(0.002);
                            c.setParams(tuned(speed).with(P::tuneScale, static_cast<float>(k.scale)).with(P::tuneKey, pentatonic ? 0.0f : 9.0f));
                            c.reset();
                            Jitter jitter(static_cast<unsigned>(takes), takes % 2 ? 0.06 : 0.0);
                            double before = 0;
                            bool bad = false;
                            for (int i = 0; i < 600; ++i) {
                                const double t = i * 0.002;
                                const double p = k.centre + scoop * std::exp(-t / tau)
                                               + (t > 0.18 ? vibrato * std::sin(2 * voice::kPi * rate * (t - 0.18)) : 0.0) + jitter.next();
                                const auto r = c.process(true, p);
                                if (t > (vibrato > 0 ? settling : 0.25) && speed == 0) worstStep = std::max(worstStep, std::abs(r.output - before));
                                before = r.output;
                                if (r.note != k.want) latest = std::max(latest, t);
                                if (t >= settling) bad = bad || r.note != k.want;
                            }
                            ++takes;
                            wrong += bad;
                        }
    std::printf("  [measured] held notes wrong after 0.55 s: %d of %d\n", wrong, takes);
    report("  last moment on a wrong note, s", latest);
    report("  largest output step per frame at 0 ms, st", worstStep);
    // The jitter is random and differs between standard libraries: 0 to 5 takes fail, depending on the
    // draw (2612 before notes were judged by their centre).
    EXPECT_LE(wrong, takes / 1000);
    EXPECT_LE(worstStep, 0.10);      // a late correction glides
}

TEST(PitchCorrector, heldNotesDoNotAlternate)
{
    // Five seconds near the midpoint. Vibrato can only be recognised after about one
    // cycle, so a few early changes are allowed; a note held for 0.8 s must stay put,
    // apart from one change if the singer really drifts over the midpoint.
    int most = 0, mostHeld = 0;
    for (float speed : {0.0f, 10.0f, 25.0f, 200.0f})
        for (double centre = 60.35; centre < 60.66; centre += 0.05)
            for (double depth : {0.0, 0.2, 0.35, 0.5})
                for (double rate : {4.8, 5.5, 6.5})
                    for (double drift : {0.0, 0.05}) {
                        PitchCorrector c;
                        c.prepare(0.002);
                        c.setParams(tuned(speed));
                        c.reset();
                        Jitter jitter(static_cast<unsigned>(rate * 10), 0.05);
                        int changes = 0, held = 0;
                        double note = 0;
                        for (int i = 0; i < 2500; ++i) {
                            const double t = i * 0.002;
                            const double p = centre + drift * std::sin(2 * voice::kPi * 0.6 * t)
                                           + (t > 0.18 ? depth * std::sin(2 * voice::kPi * rate * (t - 0.18)) : 0.0) + jitter.next();
                            const double now = c.process(true, p).note;
                            if (i > 30 && now != note) ++changes;
                            if (i > 400 && now != note) ++held;
                            note = now;
                        }
                        most = std::max(most, changes);
                        mostHeld = std::max(mostHeld, held);
                    }
    report("held notes near the midpoint, most changes in 5 s", most);
    report("  after 0.8 s", mostHeld);
    EXPECT_LE(most, 6);
    EXPECT_LE(mostHeld, 1);
}

TEST(PitchCorrector, legatoSlidesReachTheNextNote)
{
    // A 70 ms slide into a neighbour sung 30 cents off, from a plain or a vibrato note.
    int wrong = 0, takes = 0;
    double latest = 0;
    for (double step : {-2.0, -1.0, 1.0, 2.0})
        for (double off : {-0.3, 0.0, 0.3})
            for (double depth : {0.0, 0.35})
                for (float speed : {0.0f, 10.0f, 25.0f, 60.0f})
                    for (unsigned seed = 1; seed <= 5; ++seed) {
                        PitchCorrector c;
                        c.prepare(0.002);
                        c.setParams(tuned(speed));
                        c.reset();
                        Jitter jitter(seed);
                        double settled = 0;
                        for (int i = 0; i < 400; ++i) {
                            const double t = i * 0.002, u = std::clamp((t - 0.4) / 0.07, 0.0, 1.0);
                            const double p = 60 + (step + off) * (0.5 - 0.5 * std::cos(voice::kPi * u))
                                           + (1 - u) * depth * std::sin(2 * voice::kPi * 5.5 * t) + jitter.next();
                            if (c.process(true, p).note != 60 + step) settled = t - 0.47;
                        }
                        ++takes;
                        wrong += settled > 0.2;
                        latest = std::max(latest, settled);
                    }
    std::printf("  [measured] legato notes wrong 0.2 s after the slide: %d of %d\n", wrong, takes);
    report("  slowest arrival after the slide, s", latest);
    EXPECT_EQ(wrong, 0);
}

TEST(PitchCorrector, quickMelodiesAreNotMistakenForVibrato)
{
    // 110 ms notes one or two semitones apart. Hard tuning must follow each within 30 ms.
    const double line[] = {57, 58, 57, 59, 60, 59, 57, 58, 60, 62, 60, 59, 57, 57, 58, 57};
    PitchCorrector c;
    c.prepare(0.002);
    c.setParams(tuned(0));
    c.reset();
    int late = 0;
    for (double note : line)
        for (int i = 0; i < 55; ++i)
            if (c.process(true, note + 0.1).note != note && i * 2 > 30) ++late;
    report("quick melody, frames late", late);
    EXPECT_EQ(late, 0);
}

TEST(PitchCorrector, wideVibratoStaysOnItsNote)
{
    for (double offset : {-0.2, 0.0, 0.2}) {
        PitchCorrector c;
        c.prepare(0.002);
        c.setParams(tuned(25));
        c.reset();
        // Vibrato sets in 100 ms after the onset; the first 60 ms of a phrase may still revise the note.
        for (int i = 0; i < 2000; ++i)
            ASSERT_EQ(c.process(true, 60 + offset + (i < 50 ? 0.0 : 0.7) * std::sin((i - 50) * 0.002 * 2 * voice::kPi * 5.5)).note, 60) << i;
    }
}

TEST(PitchCorrector, snapsToTheScaleAndReference)
{
    PitchCorrector c;
    c.prepare(0.002);
    c.setParams(tuned().with(P::tuneScale, 1).with(P::tuneKey, 2)); // D major: no C natural
    c.reset();
    EXPECT_DOUBLE_EQ(c.process(true, 60.1).note, 61);
    c.setParams(tuned().with(P::tuneReference, 432));
    c.reset();
    EXPECT_NEAR(c.process(true, 69.0).output, 69 + 12 * std::log2(432.0 / 440), 1e-6);
}

TEST(Tuner, hardTuneLandsOnTheNote)
{
    // All at least 10 cents from a semitone midpoint, where the right note would be ambiguous.
    std::vector<double> errors;
    for (double fs : {44100.0, 48000.0, 96000.0})
        for (double hz : {82.0, 112.5, 159.0, 227.0, 318.0, 452.0, 635.0, 905.0}) {
            const double target = nearestNoteHz(hz);
            const auto x = voice::sing({.fs = fs, .seconds = 0.45, .hz = [hz](double) { return hz; }, .jitter = 0.002});
            const auto y = run(x, tuned(0, 20), {.fs = fs});
            // First window starts 30 ms after the onset.
            for (double centre : {0.08, 0.2, 0.3}) {
                const double e = std::abs(cents(measure::pitchNear(y, static_cast<int>(centre * fs), 0.1, target, fs), target));
                EXPECT_LE(e, 3.0) << hz << " Hz at " << fs << ", t = " << centre;
                errors.push_back(e);
            }
        }
    report("hard tune, worst cents", percentile(errors, 1.0));
    report("hard tune, median cents", percentile(errors, 0.5));
}

TEST(Tuner, hardTuneFlattensVibratoAndSlowTuneKeepsIt)
{
    const auto hz = [](double t) { return 220 * std::exp2(45.0 / 1200 * std::sin(2 * voice::kPi * 5.5 * t)); };
    const auto x = voice::sing({.seconds = 1.5, .hz = hz});
    auto depth = [&](const Samples& y) {
        std::vector<double> track;
        for (double t = 0.5; t < 1.4; t += 0.01) track.push_back(cents(measure::pitchNear(y, static_cast<int>(t * 48000), 0.04, 220, 48000), 220));
        return 0.5 * (percentile(track, 0.95) - percentile(track, 0.05));
    };
    const double before = depth(x), flat = depth(run(x, tuned(0, 20))), kept = depth(run(x, tuned(200)));
    report("vibrato left at 0 ms, cents", flat);
    report("vibrato kept at 200 ms, %", 100 * kept / before);
    EXPECT_LE(flat, 3.0);
    EXPECT_GE(kept, before * 0.9);
}

TEST(Tuner, fastSyllablesWithConsonantsAreTuned)
{
    // Seven syllables a second, changing vowels, an "s" before each one. Many different notes
    // and voices: a single take says more about its random numbers than about the tuner.
    struct Case { double slide, wholePercent, onNotePercent; };     // semitones the pitch falls per syllable
    // Version 0.1 kept 86 % of the level syllables on one note. A slide of 2.5 semitones has no
    // single right note (0.1: 28 %, now 4 % stay on one), so there it only has to sound on notes.
    for (const Case c : {Case {0, 93, 97}, Case {1, 68, 92}, Case {2.5, 0, 75}}) {
        int syllables = 0, whole = 0, windows = 0, onNote = 0;
        for (unsigned seed = 1; seed <= 4; ++seed) {
            std::mt19937 rng(seed * 77 + 5);
            std::vector<double> centre;         // within 35 cents of a note
            for (int k = 0; k < 22; ++k) {
                const double note = 45 + static_cast<double>(rng() % 12);
                centre.push_back(note + (static_cast<double>(rng() % 71) - 35) * 0.01);
            }
            const auto inSyllable = [](double t) { return std::fmod(t * 7, 1.0); };
            const auto midi = [&](double t) { return centre[static_cast<std::size_t>(t * 7)] - c.slide * (inSyllable(t) - 0.63); };
            const auto hz = [&](double t) { return 440 * std::exp2((midi(t) - 69) / 12); };
            auto x = voice::sing({.seconds = 3, .hz = hz,
                                  .gain = [&](double t) {
                                      const double u = inSyllable(t);
                                      return std::clamp((u - 0.28) / 0.1, 0.0, 1.0) * std::clamp((0.98 - u) / 0.13, 0.0, 1.0);
                                  },
                                  .vowel = [](double t) { return static_cast<int>(t * 7) % 2 ? voice::kAh : voice::kEe; },
                                  .jitter = 0.005, .shimmer = 0.04, .breath = 0.03, .seed = seed});
            const auto hiss = voice::hiss(static_cast<int>(x.size()), 0.05, seed + 1000);
            for (std::size_t i = 0; i < x.size(); ++i)
                if (inSyllable(static_cast<double>(i) / 48000) < 0.25) x[i] += hiss[i];
            const auto y = run(x, tuned());
            EXPECT_LE(measure::peakSecondDifference(y, 0, 140000), 1.5 * measure::peakSecondDifference(x, 0, 140000)) << seed;
            for (int k = 0; k < 20; ++k) {
                bool same = true;
                double first = 0;
                for (int w = 0; w < 7; ++w) {
                    const double t = (k + 0.45 + w * 0.0667) / 7;
                    const double heard = midi(t) + cents(measure::pitchNear(y, static_cast<int>(t * 48000), 0.03, hz(t), 48000, 160), hz(t)) / 100;
                    const double note = std::round(heard), off = std::abs(heard - note);
                    if (w == 0) first = note;
                    same = same && note == first && off < 0.2;
                    onNote += off < 0.15;
                    ++windows;
                }
                whole += same;
                ++syllables;
            }
        }
        const double wholeShare = 100.0 * whole / syllables, onNoteShare = 100.0 * onNote / windows;
        std::printf("  [measured] fast syllables sliding %.1f st: %.1f %% on one note throughout, %.1f %% of the time on a note\n", c.slide, wholeShare, onNoteShare);
        EXPECT_GE(wholeShare, c.wholePercent) << c.slide;
        EXPECT_GE(onNoteShare, c.onNotePercent) << c.slide;
    }
}

TEST(Tuner, amountScalesCents)
{
    const auto x = voice::sing({.seconds = 0.6, .hz = [](double) { return 220 * std::exp2(0.4 / 12); }});
    const auto y = run(x, tuned().with(P::tuneAmount, 50));
    const double got = cents(measure::pitchNear(y, 14400, 0.2, 220, 48000), 220);
    report("40 cents sharp at 50 % amount, cents left", got);
    EXPECT_NEAR(got, 20, 2);
}

TEST(Tuner, formantsStayPutAndMoveOnRequest)
{
    for (const auto& vowel : {voice::kAh, voice::kOo})
        for (double hz : {110.0, 220.0}) {
            const auto x = voice::sing({.seconds = 0.8, .hz = [hz](double) { return hz; }, .vowel = [&](double) { return vowel; }});
            auto scale = [&](const Samples& y, double f0) { return measure::formantScale(y, 14400, 14400, f0, vowel, 48000); };
            EXPECT_NEAR(scale(x, hz), 1.0, 0.01);
            for (float st : {-4.0f, 4.0f}) {
                const double target = hz * std::exp2(st / 12);
                const auto y = run(x, tuned().with(P::tuneTranspose, st));
                EXPECT_LE(std::abs(cents(measure::pitchNear(y, 19200, 0.2, target, 48000), target)), 3);
                const double moved = scale(y, target);
                report(st > 0 ? "transpose +4 st, formant scale" : "transpose -4 st, formant scale", moved);
                EXPECT_NEAR(moved, 1.0, 0.05) << hz << " Hz, F1 " << vowel[0].hz;
            }
            const auto y = run(x, tuned().with(P::tuneFormant, 4));
            const double moved = scale(y, hz);
            report("formant +4 st, formant scale (want 1.26)", moved);
            EXPECT_NEAR(moved / 1.26, 1.0, 0.05) << hz << " Hz, F1 " << vowel[0].hz;
            EXPECT_LE(std::abs(cents(measure::pitchNear(y, 19200, 0.2, hz, 48000), hz)), 3);
        }
}

TEST(Tuner, noiseAndSilencePassUntouched)
{
    for (const auto& x : {voice::hiss(48000, 0.1), voice::noise(48000, 0.1)}) {
        const auto y = run(x, tuned().with(P::tuneTranspose, 5).with(P::tuneFormant, 3));
        double error = 0;
        for (std::size_t i = 0; i < x.size(); ++i) error += std::pow(static_cast<double>(y[i]) - x[i], 2);
        const double db = 10 * std::log10(error / static_cast<double>(x.size()) + 1e-20) - 20 * std::log10(0.1);
        report("noise null, dB", db);
        EXPECT_LE(db, -60);
    }
    for (float v : run(Samples(20000, 0.0f), tuned())) ASSERT_EQ(v, 0.0f);
}

TEST(Tuner, noClicks)
{
    // Syllables with onsets, offsets and a pitch glide, plus switching mid-note.
    const auto x = voice::sing({.seconds = 2,
                                .hz = [](double t) { return 140 * std::exp2(0.5 * t); },
                                .gain = [](double t) { return std::fmod(t, 0.4) < 0.28 ? 1.0 : 0.0; }});
    const double before = measure::peakSecondDifference(x, 0, 96000);
    for (float transpose : {0.0f, -3.0f, 3.0f}) {
        const auto y = run(x, tuned().with(P::tuneTranspose, transpose));
        const double ratio = measure::peakSecondDifference(y, 0, 96000) / before;
        report("click ratio, syllables (limit 1.5)", ratio);
        EXPECT_LE(ratio, 1.5);
    }
    Tuner tuner;
    tuner.prepare(48000, 480, false, 0);
    auto y = x;
    for (int b = 0; b * 480 < 96000; ++b) {
        const bool on = (b / 7) % 2 == 0;
        tuner.setParams(tuned().with(P::tuneOn, on).with(P::tuneTranspose, (b / 11) % 2 ? 2.0f : -1.0f)
                            .with(P::tuneFormant, (b / 5) % 2 ? 2.0f : 0.0f));
        tuner.process(y.data() + b * 480, 480);
    }
    const double ratio = measure::peakSecondDifference(y, 0, 96000) / before;
    report("click ratio, switches (limit 1.5)", ratio);
    EXPECT_LE(ratio, 1.5);
}

TEST(Tuner, roughFryDoesNotClick)
{
    // Slides from 105 Hz to 46 Hz with heavy irregularity, in and out of the tracked range.
    for (unsigned seed : {1u, 2u, 3u, 4u, 5u, 6u}) {
        const auto x = voice::sing({.seconds = 2.5,
                                    .hz = [](double t) { return 105 * std::exp2(-1.2 * std::clamp((t - 0.8) / 0.6, 0.0, 1.0)); },
                                    .jitter = 0.04, .shimmer = 0.2, .seed = seed});
        const int end = static_cast<int>(x.size());
        const auto y = run(x, tuned());
        const double ratio = measure::peakSecondDifference(y, 0, end) / measure::peakSecondDifference(x, 0, end);
        report("click ratio, rough fry (limit 1.5)", ratio);
        EXPECT_LE(ratio, 1.5) << seed;
    }
}

TEST(Tuner, bypassDelaysByExactlyTheReportedLatency)
{
    for (double fs : kRates)
        for (bool live : {false, true})
            for (int range = 0; range < 4; ++range) {
                Tuner tuner;
                tuner.prepare(fs, 512, live, range);
                tuner.setParams(defaultValues());
                tuner.reset();
                Samples x(16384, 0.0f);
                x[100] = 1.0f;
                for (int i = 0; i < 16384; i += 512) tuner.process(x.data() + i, 512);
                for (int i = 0; i < 16384; ++i)
                    ASSERT_EQ(x[static_cast<std::size_t>(i)], i == 100 + tuner.latencySamples() ? 1.0f : 0.0f);
                if (fs == 48000) std::printf("  [measured] latency %s range %d: %d samples, %.1f ms\n", live ? "live" : "studio",
                                             range, tuner.latencySamples(), tuner.latencySamples() / 48.0);
            }
}

TEST(Tuner, liveModeAlsoTunes)
{
    const double hz[] = {112.5, 112.5, 159, 318};
    for (int range = 0; range < 4; ++range) {
        const double target = nearestNoteHz(hz[range]);
        const auto x = voice::sing({.seconds = 0.6, .hz = [&](double) { return hz[range]; }, .jitter = 0.002});
        const auto y = run(x, tuned(), {.live = true, .range = range});
        const double e = std::abs(cents(measure::pitchNear(y, 14400, 0.2, target, 48000), target));
        report("live hard tune, cents", e);
        EXPECT_LE(e, 3);
    }
}

TEST(Tuner, blockSizeDoesNotMatter)
{
    const auto x = voice::sing({.seconds = 0.5, .hz = [](double t) { return 150 + 60 * t; }, .breath = 0.1});
    for (bool live : {false, true}) {
        const auto reference = run(x, tuned(10, 50), {.live = live, .block = 512});
        for (int block : {1, 17, 64}) EXPECT_EQ(run(x, tuned(10, 50), {.live = live, .block = block}), reference) << block;
    }
}

TEST(Tuner, survivesBadInputAndWildAutomation)
{
    const auto x = voice::sing({.seconds = 1, .hz = [](double) { return 180.0; }, .peak = 1.0});
    for (double fs : kRates)
        for (bool live : {false, true}) {
            Tuner tuner;
            tuner.prepare(fs, 64, live, 0);
            auto y = x;
            std::mt19937 rng(3);
            std::uniform_real_distribution<float> u(0, 1);
            for (int i = 0; i + 64 <= 48000; i += 64) {
                auto p = defaultValues();
                for (std::size_t k = 0; k < kNumParams; ++k) p.v[k] = kParams[k].min + u(rng) * (kParams[k].max - kParams[k].min);
                if (i > 24000) p = tuned();
                tuner.setParams(p);
                if (i / 64 == 100) y[static_cast<std::size_t>(i)] = std::numeric_limits<float>::quiet_NaN();
                if (i / 64 == 101) y[static_cast<std::size_t>(i)] = std::numeric_limits<float>::infinity();
                tuner.process(y.data() + i, 64);
            }
            for (float v : y) {
                ASSERT_TRUE(std::isfinite(v));
                ASSERT_LT(std::abs(v), 8.0f);
            }
            EXPECT_NEAR(tuner.detectedHz(), 180 * fs / 48000, 2 * fs / 48000);
            EXPECT_GT(measure::rms(y, 40000, 47000), 0.02);
        }
}

TEST(Tuner, cpu)
{
    for (double fs : {48000.0, 192000.0}) {
        const auto x = voice::sing({.fs = fs, .seconds = 4, .hz = [](double t) { return 200 + 20 * t; }});
        Tuner tuner;
        tuner.prepare(fs, 128, false, 0);
        tuner.setParams(tuned(0, 0).with(P::tuneTranspose, 3).with(P::tuneFormant, 2));
        auto y = x;
        std::vector<double> blocks;
        double total = 0;
        for (std::size_t i = 0; i + 128 <= y.size(); i += 128) {
            const auto a = std::chrono::steady_clock::now();
            tuner.process(y.data() + i, 128);
            blocks.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
            total += blocks.back();
        }
        report(fs < 50000 ? "real-time factor at 48 kHz" : "real-time factor at 192 kHz", total / 4);
        report("  99.9 % block, share of deadline", percentile(blocks, 0.999) * fs / 128);
#ifndef __SANITIZE_ADDRESS__
        if (fs < 50000) {
            EXPECT_LE(total / 4, 0.05);     // about 0.015 on a laptop; shared build servers are slower
            EXPECT_LE(percentile(blocks, 0.999) * fs / 128, 0.25);
        }
#endif
    }
}
