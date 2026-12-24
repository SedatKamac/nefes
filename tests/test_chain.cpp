// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The assembled signal path: latency, levels, bypass, robustness and every style.
#include "assist/Styles.h"
#include "dsp/Chain.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

using namespace nefes;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 512;

struct Stereo { std::vector<float> l, r; };

// Harmonic tone with syllables and noise "consonants": enough to move every module.
std::vector<float> voice(double seconds, double fs, float rmsDb)
{
    std::vector<float> x(static_cast<std::size_t>(seconds * fs));
    std::mt19937 rng(7);
    std::normal_distribution<float> noise;
    double phase = 0.0, sum = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double t = static_cast<double>(i) / fs, syllable = std::fmod(t, 0.4);
        phase += 2.0 * std::numbers::pi * (160.0 + 6.0 * std::sin(2.0 * std::numbers::pi * 5.0 * t)) / fs;
        double s = 0.0;
        for (int h = 1; h <= 20; ++h) s += std::sin(phase * h) / (h * (1.0 + 0.02 * h * h));
        const double env = std::min(1.0, syllable / 0.02) * std::min(1.0, (0.4 - syllable) / 0.05);
        s = syllable < 0.06 ? 0.15 * noise(rng) : s * env;
        x[i] = static_cast<float>(s);
        sum += s * s;
    }
    const auto g = static_cast<float>(dbToGain(rmsDb) / std::sqrt(sum / static_cast<double>(x.size())));
    for (float& v : x) v *= g;
    return x;
}

Stereo run(Chain& c, const std::vector<float>& in, int block)
{
    Stereo out {std::vector<float>(in.size()), std::vector<float>(in.size())};
    for (std::size_t at = 0; at < in.size(); at += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min(in.size() - at, static_cast<std::size_t>(block)));
        c.process(&in[at], &in[at], &out.l[at], &out.r[at], n);
    }
    return out;
}

float rmsDb(const std::vector<float>& x, std::size_t from)
{
    double sum = 0.0;
    for (std::size_t i = from; i < x.size(); ++i) sum += static_cast<double>(x[i]) * x[i];
    return powerToDb(sum / static_cast<double>(x.size() - from));
}

ParamValues allOff()
{
    ParamValues p = defaultValues();
    for (const auto& i : kParams) if (i.kind == ParamKind::toggle && i.id != P::delaySync) p = p.with(i.id, 0.0f);
    return p;
}

std::unique_ptr<Chain> make(const ParamValues& p, double fs = kFs, int block = kBlock, bool live = false)
{
    auto c = std::make_unique<Chain>();
    c->prepare(fs, block, live, p.index(P::tuneRange));
    c->setParams(p);
    return c;
}
}

TEST(Chain, ReportedLatencyIsTheRealOneInBothPaths)
{
    std::vector<float> click(48000, 0.0f);
    click[1000] = 0.25f;
    for (const double fs : {44100.0, 48000.0, 96000.0, 192000.0})
        for (const bool live : {false, true})
            for (const bool bypassed : {false, true}) {
                auto c = make(allOff(), fs, kBlock, live);
                c->setBypassed(bypassed);
                c->reset();
                const Stereo out = run(*c, click, 333);
                std::size_t at = 0;
                for (std::size_t i = 0; i < out.l.size(); ++i) if (std::abs(out.l[i]) > std::abs(out.l[at])) at = i;
                // The de-esser's crossover is an allpass that stays in the path: it moves a click by one sample
                // at the default frequency. Everything else must be exact.
                const int late = static_cast<int>(at) - 1000 - c->latencySamples();
                EXPECT_GE(late, 0) << fs << " live " << live << " bypassed " << bypassed;
                EXPECT_LE(late, bypassed ? 0 : 1) << fs << " live " << live << " bypassed " << bypassed;
            }
}

TEST(Chain, BypassReturnsTheExactInput)
{
    const auto in = voice(1.0, kFs, -18.0f);
    auto c = make(defaultValues());
    c->setBypassed(true);
    c->reset();
    const Stereo out = run(*c, in, 100);
    const auto lat = static_cast<std::size_t>(c->latencySamples());
    for (std::size_t i = lat; i < in.size(); ++i) ASSERT_FLOAT_EQ(out.l[i], in[i - lat]) << i;
}

TEST(Chain, OneSidedRecordingIsAsLoudAsACentredOne)
{
    const auto in = voice(3.0, kFs, -18.0f);
    const std::vector<float> silent(in.size(), 0.0f);
    auto both = make(allOff());
    const Stereo reference = run(*both, in, kBlock);
    auto one = make(allOff());
    Stereo out {std::vector<float>(in.size()), std::vector<float>(in.size())};
    for (std::size_t at = 0; at + kBlock <= in.size(); at += kBlock)
        one->process(&in[at], &silent[at], &out.l[at], &out.r[at], kBlock);
    EXPECT_NEAR(rmsDb(out.r, 48000), rmsDb(reference.r, 48000), 0.2f);
}

TEST(Chain, BlockSizeDoesNotChangeTheSound)
{
    const auto in = voice(1.0, kFs, -18.0f);
    ParamValues p = defaultValues().with(P::tuneOn, 1).with(P::doublerOn, 1);
    auto a = make(p);
    const Stereo x = run(*a, in, 512);
    for (const int block : {1, 7, 333, 2000}) {   // the last one exceeds maxBlock on purpose
        auto b = make(p);
        const Stereo y = run(*b, in, block);
        double worst = 0.0;
        for (std::size_t i = 0; i < in.size(); ++i) worst = std::max(worst, std::abs(double(x.l[i]) - y.l[i]));
        EXPECT_LT(worst, 1.0e-4) << "block " << block;
    }
}

TEST(Chain, EveryStyleIsLoudCleanAndBelowTheCeiling)
{
    const auto in = voice(6.0, kFs, -18.0f);
    for (const Style& s : styles()) {
        auto c = make(s.values);
        const Stereo out = run(*c, in, kBlock);
        const float level = rmsDb(out.l, 48000);
        float peak = 0.0f;
        for (std::size_t i = 0; i < out.l.size(); ++i) {
            ASSERT_TRUE(std::isfinite(out.l[i]) && std::isfinite(out.r[i])) << s.id;
            peak = std::max({peak, std::abs(out.l[i]), std::abs(out.r[i])});
        }
        std::printf("%-28s rms %6.1f dBFS  peak %5.1f dBFS\n", s.id, level, gainToDb(peak));
        EXPECT_LE(gainToDb(peak), s.values.get(P::limiterCeiling) + 0.05f) << s.id;
        EXPECT_GT(level, -22.0f) << s.id;
        EXPECT_LT(level, -11.0f) << s.id;
    }
}

TEST(Chain, SurvivesGarbageAndRecovers)
{
    auto c = make(defaultValues().with(P::tuneOn, 1).with(P::gateOn, 1).with(P::doublerOn, 1));
    std::vector<float> bad(kBlock);
    for (std::size_t i = 0; i < bad.size(); ++i)
        bad[i] = i % 3 == 0 ? std::numeric_limits<float>::quiet_NaN() : i % 3 == 1 ? std::numeric_limits<float>::infinity() : 8.0f;
    run(*c, bad, kBlock);
    const Stereo out = run(*c, voice(2.0, kFs, -18.0f), kBlock);
    for (const float x : out.l) ASSERT_TRUE(std::isfinite(x));
    EXPECT_GT(rmsDb(out.l, 48000), -24.0f);
}

TEST(Chain, RandomKnobsNeverBreakIt)
{
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> unit;
    const auto in = voice(0.2, 96000.0, -12.0f);
    for (const double fs : {44100.0, 96000.0}) {
        auto c = make(defaultValues(), fs, 128);
        for (int k = 0; k < 40; ++k) {
            ParamValues p;
            for (const auto& i : kParams) p = p.with(i.id, i.min + unit(rng) * (i.max - i.min));
            c->setParams(p);
            c->setTempo(20.0 + 280.0 * unit(rng));
            const Stereo out = run(*c, in, 1 + static_cast<int>(unit(rng) * 300.0f));
            for (const float x : out.l) { ASSERT_TRUE(std::isfinite(x)); ASSERT_LT(std::abs(x), 1000.0f); }
        }
    }
}

TEST(Chain, RunsFarFasterThanRealTime)
{
    ParamValues p = defaultValues();
    for (const auto& i : kParams) if (i.kind == ParamKind::toggle) p = p.with(i.id, 1.0f);
    auto c = make(p, kFs, 128);
    const auto in = voice(10.0, kFs, -18.0f);
    const auto start = std::chrono::steady_clock::now();
    run(*c, in, 128);
    const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() / 10.0;
    std::printf("everything on: %.1f %% of one core, latency %d samples (%.1f ms)\n", used * 100.0, c->latencySamples(),
                c->latencySamples() * 1000.0 / kFs);
    EXPECT_LT(used, 0.25);
}

TEST(VocalAnalyzer, MeasuresAQuietNoisyTake)
{
    VocalAnalyzer a;
    a.prepare(kFs);
    std::vector<float> x = voice(12.0, kFs, -32.0f);
    std::mt19937 rng(3);
    std::normal_distribution<float> noise(0.0f, dbToGain(-65.0f));
    for (std::size_t i = 0; i < x.size(); ++i) {
        if (std::fmod(static_cast<double>(i) / kFs, 2.0) > 1.4) x[i] = 0.0f;   // breaths between phrases
        x[i] += noise(rng);
    }
    a.start();
    EXPECT_EQ(a.state(), VocalAnalyzer::State::listening);
    a.process(x.data(), static_cast<int>(x.size()));
    ASSERT_EQ(a.state(), VocalAnalyzer::State::done);
    const VocalAnalysis v = a.result();
    ASSERT_TRUE(v.valid);
    EXPECT_NEAR(v.loudnessDb, -32.0f, 2.0f);
    EXPECT_NEAR(v.noiseFloorDb, -65.0f, 2.0f);
}

TEST(VocalAnalyzer, ShortPausesAreEnoughToMeasureTheRoom)
{
    // A steady note, so nothing but the pauses is quiet. The second take has no pause at all.
    for (const bool pauses : {true, false}) {
        VocalAnalyzer a;
        a.prepare(kFs);
        std::mt19937 rng(3);
        std::normal_distribution<float> noise(0.0f, dbToGain(-62.0f));
        std::vector<float> x(static_cast<std::size_t>(8.0 * kFs));
        for (std::size_t i = 0; i < x.size(); ++i) {
            const double t = static_cast<double>(i) / kFs;
            const bool silent = pauses && std::fmod(t, 2.0) > 1.8;
            x[i] = noise(rng) + (silent ? 0.0f : 0.1f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t)));
        }
        a.start();
        a.process(x.data(), static_cast<int>(x.size()));
        const VocalAnalysis v = a.result();
        ASSERT_TRUE(v.valid);
        if (pauses) { EXPECT_NEAR(v.noiseFloorDb, -62.0f, 2.0f); }
        EXPECT_GT(v.loudnessDb - v.noiseFloorDb, 35.0f) << "a clean take must not be called noisy";
        EXPECT_NEAR(v.loudnessDb, -23.0f, 1.0f);
    }
}

TEST(VocalAnalyzer, HearsHowSharpTheSIsAndIgnoresABump)
{
    // A steady vowel with an S every second, and one low bump far louder than the voice.
    const auto measured = [](float sLevelDb) {
        std::mt19937 rng(3);
        std::normal_distribution<float> noise;
        Biquad high[2], low;
        for (auto& f : high) f.setCoeffs(design::highpass(5000.0, 0.707, kFs));
        low.setCoeffs(design::lowpass(9000.0, 0.707, kFs));
        std::vector<float> s(static_cast<std::size_t>(8.0 * kFs)), x(s.size());
        double sum = 0.0;
        for (float& v : s) { v = static_cast<float>(low.process(high[1].process(high[0].process(noise(rng))))); sum += v * v; }
        const float toUnit = static_cast<float>(1.0 / std::sqrt(sum / static_cast<double>(s.size())));
        for (std::size_t i = 0; i < x.size(); ++i) {
            const double t = static_cast<double>(i) / kFs, second = std::fmod(t, 1.0);
            x[i] = second < 0.15 ? s[i] * toUnit * dbToGain(-23.0f + sLevelDb)
                                 : 0.1f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
            if (t > 2.5 && t < 2.55) x[i] += 0.8f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 20.0 * (t - 2.5)));
        }
        VocalAnalyzer a;
        a.prepare(kFs);
        a.start();
        a.process(x.data(), static_cast<int>(x.size()));
        return a.result();
    };
    const VocalAnalysis soft = measured(-14.0f), sharp = measured(-2.0f);
    ASSERT_TRUE(soft.valid && sharp.valid);
    // About 2.4 dB of this noise lies outside the measured 4-10 kHz band.
    EXPECT_NEAR(soft.sibilanceDb, -16.4f, 1.0f);
    EXPECT_NEAR(sharp.sibilanceDb - soft.sibilanceDb, 12.0f, 0.5f);
    EXPECT_NEAR(soft.loudnessDb, -23.0f, 1.0f);
    EXPECT_LT(soft.peakDb, -14.0f);
}

TEST(VocalAnalyzer, GivesUpOnAMutedInput)
{
    VocalAnalyzer a;
    a.prepare(kFs);
    const std::vector<float> x(static_cast<std::size_t>(61.0 * kFs), 0.0f);
    a.start();
    a.process(x.data(), static_cast<int>(x.size()));
    EXPECT_EQ(a.state(), VocalAnalyzer::State::tooQuiet);
}

TEST(VocalAnalyzer, SaysWhenNothingWasSung)
{
    VocalAnalyzer a;
    a.prepare(kFs);
    std::mt19937 rng(3);
    std::normal_distribution<float> noise(0.0f, dbToGain(-70.0f));
    std::vector<float> x(static_cast<std::size_t>(61.0 * kFs));
    for (float& v : x) v = noise(rng);
    a.start();
    a.process(x.data(), static_cast<int>(x.size()));
    EXPECT_EQ(a.state(), VocalAnalyzer::State::tooQuiet);
    EXPECT_FALSE(a.result().valid);
}
