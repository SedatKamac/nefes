// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// How well the tuner follows whole sung takes (docs/design/TUNE.md). Every limit here
// was missed by version 0.1, except where a comment says that it only guards.
// Set NEFES_BENCH=<takes per voice> to print the full table.
#include "TuneBench.h"

#include <gtest/gtest.h>

#include <cstdlib>

using namespace nefes;

namespace {

struct Heard { double missed = 0, octave = 0, dropouts = 0; };

// Detector alone, over the clearly voiced parts of several takes.
Heard listen(const sung::Character& voice, bool live)
{
    int frames = 0, missed = 0, octave = 0, dropouts = 0;
    for (unsigned seed = 71; seed < 87; ++seed) {      // single takes range from 3 to 30 % missed
        const auto take = sung::sing(voice, sung::melody(static_cast<int>(seed) % 12, sung::majorSteps(), voice.low, voice.high, 64, seed), 8, seed);
        PitchDetector d;
        d.prepare(take.fs, 65, 1100, live ? 0 : 3);
        bool was = true;
        for (float x : take.audio) {
            if (!d.push(x)) continue;
            const auto& f = d.frame();
            const auto k = static_cast<std::size_t>(std::max<std::int64_t>(0, f.time) / 48);
            if (k < 30 || k + 50 > take.voiced.size() || !take.voiced[k]) { was = true; continue; }
            ++frames;
            missed += !f.voiced;
            dropouts += was && !f.voiced;
            was = f.voiced;
            octave += f.voiced && std::abs(measure::cents(f.hz, sung::midiHz(take.pitch[k]))) > 300;
        }
    }
    return {100.0 * missed / frames, 100.0 * octave / frames, dropouts / (0.002 * frames)};
}

} // namespace

TEST(TuneQuality, breathyVoicesAreFollowed)
{
    // About 13 dB harmonic-to-noise. Version 0.1 over 24 seeds: 23 % missed, 8 dropouts per second, 4.7 % octave errors.
    for (bool live : {false, true}) {
        const Heard h = listen({.name = "breathy", .low = 53, .high = 70, .breath = 0.15}, live);
        std::printf("  [measured] breathy: %.1f %% missed, %.2f %% octave errors, %.1f dropouts/s\n", h.missed, h.octave, h.dropouts);
        EXPECT_LE(h.missed, 17);
        EXPECT_LE(h.octave, 3);         // 16 takes range from 0.04 to 2.2
        EXPECT_LE(h.dropouts, 3);
    }
}

TEST(TuneQuality, whisperAndBreathStayUntouched)
{
    // A guard for the test above: more willing to hear a pitch, but not where there is none.
    for (const auto& vowel : {voice::kAh, voice::kEe, voice::kOo})
        for (double width : {1.5, 3.0}) {
            auto whispered = vowel;
            for (auto& f : whispered) f.bandwidth *= width;
            int voiced = 0, frames = 0;
            for (unsigned seed : {31u, 32u, 33u}) {
                const auto x = voice::sing({.seconds = 4, .hz = [](double) { return 1e-6; }, .vowel = [&](double) { return whispered; },
                                            .breath = 1, .seed = seed, .peak = 0.2});
                PitchDetector d;
                d.prepare(48000, 65, 1100, 3);
                for (float v : x)
                    if (d.push(v)) { ++frames; voiced += d.frame().voiced; }
            }
            EXPECT_LE(voiced, frames / 100) << "F1 " << vowel[0].hz << ", width " << width;
        }
}

TEST(TuneQuality, sloppySingingLandsOnTheRightNoteSooner)
{
    // Notes sung 28 cents off on average, with scoops of up to two semitones, in Chromatic.
    const sung::Character voice {.name = "sloppy", .offTune = 0.28, .scoop = 2.0, .scoopTime = 0.05};
    const auto s = bench::rate(voice, false, 501, 6);
    bench::printHeader();
    bench::print("sloppy, chromatic", s);
    EXPECT_GE(bench::share(s.at100, s.of100), 78);          // 0.1: about 72
    EXPECT_LE(static_cast<double>(s.flips) / s.notes, 0.35);  // 0.1: about 0.5
}

TEST(TuneQuality, unseenVoicesAreTunedCleanly)
{
    // Voices kept out of the constant sweeps, with the scale set. How strictly, and more takes: TUNE.md.
    bench::Score total;
    bench::printHeader();
    for (const auto& voice : sung::heldOutVoices()) {
        const auto s = bench::rate(voice, true, 15001, 3);
        bench::print(voice.name, s);
        total.add(s);
    }
    bench::print("all", total);
    EXPECT_LE(static_cast<double>(total.flips) / total.notes, 0.13);        // 0.1: 0.18
    EXPECT_LE(bench::share(total.missed, total.voicedFrames), 5);           // 0.1: 6.7
    EXPECT_LE(total.clicks / total.seconds, 0.05);                          // guards
    EXPECT_LE(measure::percentile(total.addedNoise, 0.5), 0.0);
}

TEST(TuneQuality, aChangedMindIsNotHeard)
{
    // A scoop of 1.2 semitones: the first impression is another note. Studio looks ahead
    // far enough that the output never sounds it for long.
    const auto pitch = [](double t) { return 57 + 0.1 - 1.2 * std::exp(-std::max(0.0, t - 0.1) / 0.035); };
    const auto x = voice::sing({.seconds = 0.6, .hz = [&](double t) { return sung::midiHz(pitch(t)); },
                                .gain = [](double t) { return t < 0.1 ? 0.0 : 1.0; }, .jitter = 0.003});
    sung::Take take;
    take.audio = x;
    take.pitch.assign(600, 57);
    const auto y = bench::tune(take, defaultValues().with(P::tuneOn, 1).with(P::tuneSpeed, 0).with(P::tuneHumanize, 0)).audio;
    const double hz = measure::pitchNear(y, static_cast<int>(0.14 * 48000), 0.04, 220, 48000, 150);
    std::printf("  [measured] 40 ms after the onset of a scoop: %.1f cents off\n", measure::cents(hz, 220));
    EXPECT_NEAR(measure::cents(hz, 220), 0, 12);
}

TEST(TuneQuality, fullTable)
{
    const char* takes = std::getenv("NEFES_BENCH");
    if (takes == nullptr) GTEST_SKIP() << "set NEFES_BENCH to print it";
    for (bool live : {false, true})
        for (bool scaleSet : {true, false})
            for (bool heldOut : {false, true}) {
                std::printf("== %s, %s, %s voices\n", live ? "live" : "studio", scaleSet ? "scale set" : "chromatic", heldOut ? "held-out" : "development");
                bench::printHeader();
                bench::Score total;
                for (const auto& voice : heldOut ? sung::heldOutVoices() : sung::developmentVoices()) {
                    const auto s = bench::rate(voice, scaleSet, heldOut ? 9001 : 101, std::atoi(takes), live);
                    bench::print(voice.name, s);
                    total.add(s);
                }
                bench::print("ALL", total);
            }
}

TEST(PitchCorrector, aRestartDependsOnNothingBefore)
{
    // Wherever the last take was cut off, the next one is tuned the same way.
    const auto params = defaultValues().with(P::tuneOn, 1).with(P::tuneScale, 1).with(P::tuneSpeed, 0).with(P::tuneHumanize, 0);
    const auto pitchAt = [](int i) { return 60.0 + 0.9 * std::sin(i * 0.031) + 0.4 * std::sin(i * 0.17); };
    PitchCorrector fresh;
    fresh.setParams(params);
    fresh.prepare(0.002);
    std::vector<double> expected;
    for (int i = 0; i < 300; ++i) expected.push_back(fresh.process(true, pitchAt(i)).output);

    PitchCorrector used;
    used.setParams(params);
    used.prepare(0.002);
    for (int cut = 1; cut < 260; cut += 3) {
        for (int i = 0; i < cut; ++i) used.process(true, 61.0 + 0.45 * std::sin(i * 0.02));
        used.reset();
        int different = 0;
        for (int i = 0; i < 300; ++i) different += used.process(true, pitchAt(i)).output != expected[static_cast<std::size_t>(i)];
        ASSERT_EQ(different, 0) << cut;
        used.reset();
    }
}
