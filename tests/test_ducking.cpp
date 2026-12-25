// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The automatic vocal sidechain of Reverb and Delay, as a listener would describe it:
// it steps back for every take, stays put between syllables and blooms after a phrase.
#include "SyntheticVoice.h"
#include "assist/Styles.h"
#include "dsp/Delay.h"
#include "dsp/Reverb.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <numbers>
#include <string>
#include <vector>

using namespace nefes;

namespace {
using Buf = std::vector<float>;
constexpr double kFs = 48000.0;
constexpr double kWindow = 0.01;   // gain curves have one value per 10 ms

std::size_t at(double seconds) { return static_cast<std::size_t>(seconds * kFs); }

double rmsDb(const Buf& x, double from, double to)
{
    double sum = 0.0;
    for (std::size_t i = at(from); i < at(to); ++i) sum += double(x[i]) * x[i];
    return 10.0 * std::log10(sum / double(at(to) - at(from)) + 1e-30);
}

Buf tone(double hz, double seconds)
{
    Buf x(at(seconds));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = float(0.2 * std::sin(2.0 * std::numbers::pi * hz * double(i) / kFs));
    return x;
}

// A sung line; `gate` is its amplitude over time. The level is the RMS between 1 and 1.3 s.
Buf sung(double seconds, double levelDb, const std::function<double(double)>& gate, double hz = 200.0)
{
    voice::Options o;
    o.fs = kFs;
    o.seconds = seconds;
    o.hz = [hz](double t) { return hz * (1.0 + 0.01 * std::sin(2.0 * std::numbers::pi * 5.5 * t)); };
    Buf x = voice::sing(o);
    const double g = std::pow(10.0, (levelDb - rmsDb(x, 1.0, 1.3)) / 20.0);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = float(x[i] * g * gate(double(i) / kFs));
    return x;
}

Buf sum(Buf a, const Buf& b)
{
    for (std::size_t i = 0; i < a.size(); ++i) a[i] += b[i];
    return a;
}

// The wet level against the same effect without ducking, in dB, one value per 10 ms. A steady tone feeds
// the effect, so whatever changes is the sidechain.
template <typename Fx>
std::vector<double> gainCurve(const ParamValues& p, ParamId amount, const Buf& key, double hz = 700.0)
{
    const auto render = [&](const ParamValues& v) {
        Fx fx;
        fx.prepare(kFs, 512);
        fx.setParams(v);
        fx.reset();
        Buf l = tone(hz, double(key.size()) / kFs), r = l;
        for (std::size_t i = 0; i < l.size(); i += 512)
            fx.process(l.data() + i, r.data() + i, key.data() + i, int(std::min<std::size_t>(512, l.size() - i)));
        return l;
    };
    const Buf ducked = render(p), open = render(p.with(amount, 0));
    std::vector<double> out;
    for (double t = 0.0; t + kWindow <= double(key.size()) / kFs - 1e-9; t += kWindow)
        out.push_back(rmsDb(ducked, t, t + kWindow) - rmsDb(open, t, t + kWindow));
    return out;
}

double mean(const std::vector<double>& g, double from, double to)
{
    double total = 0.0;
    const auto a = std::size_t(from / kWindow + 0.5), b = std::size_t(to / kWindow + 0.5);
    for (std::size_t i = a; i < b; ++i) total += g[i];
    return total / double(b - a);
}

double spread(const std::vector<double>& g, double from, double to)
{
    const auto a = g.begin() + std::ptrdiff_t(from / kWindow + 0.5), b = g.begin() + std::ptrdiff_t(to / kWindow + 0.5);
    return *std::max_element(a, b) - *std::min_element(a, b);
}

ParamValues plate() { return defaultValues().with(P::reverbPreDelay, 0); }
double reverbGain(const Buf& key, double from, double to) { return mean(gainCurve<Reverb>(plate(), P::reverbDuck, key), from, to); }

// Syllables of 250 ms with a gap of `gapMs`, from 1 s to `end`.
std::function<double(double)> syllables(double gapMs, double end)
{
    return [=](double t) {
        if (t < 1.0 || t >= end) return 0.0;
        const double at = std::fmod(t - 1.0, 0.25 + gapMs * 0.001);
        return std::clamp(at / 0.01, 0.0, 1.0) * std::clamp((0.25 - at) / 0.02, 0.0, 1.0);
    };
}
double phrase(double t) { return t >= 1.0 && t < 3.0 ? 1.0 : 0.0; }
} // namespace

TEST(Ducking, DefaultIsClearlyAudibleAndTheSameForQuietAndLoudTakes)
{
    double lowest = 0.0, highest = -100.0;
    for (double level : {-12.0, -20.0, -30.0}) {
        const double g = reverbGain(sung(4.0, level, phrase), 1.3, 3.0);
        std::printf("[ MEASURED ] voice at %.0f dBFS: reverb %.1f dB\n", level, g);
        lowest = std::min(lowest, g);
        highest = std::max(highest, g);
        EXPECT_LT(g, -6.5) << level;
        EXPECT_GT(g, -10.0) << level;
    }
    EXPECT_LT(highest - lowest, 0.7);
}

TEST(Ducking, StepsBackBeforeTheFirstSyllableIsOver)
{
    for (double level : {-12.0, -30.0}) EXPECT_LT(reverbGain(sung(2.0, level, phrase), 1.05, 1.15), -4.5) << level;
}

TEST(Ducking, BloomsAfterThePhrase)
{
    for (double decay : {0.8, 1.6, 3.2}) {
        const auto g = gainCurve<Reverb>(plate().with(P::reverbDecay, float(decay)), P::reverbDuck, sung(5.0, -18, phrase));
        const double full = mean(g, 2.0, 3.0);
        double half = 0.0, open = 0.0;
        for (std::size_t i = std::size_t(3.0 / kWindow); i < g.size() && open == 0.0; ++i) {
            const double ms = (double(i) + 0.5) * 10.0 - 3000.0;
            if (half == 0.0 && g[i] > 0.5 * full) half = ms;
            if (g[i] > -1.0) open = ms;
        }
        std::printf("[ MEASURED ] decay %.1f s: %.1f dB, half open after %.0f ms, open after %.0f ms\n", decay, full, half, open);
        EXPECT_LT(mean(g, 3.0, 3.08), 0.9 * full) << "a stop consonant is not the end of a phrase";
        EXPECT_GT(half, 150.0);
        EXPECT_LT(half, 300.0) << "later than this there is no tail left to hear";
        EXPECT_GT(open, 250.0) << "a gate, not a bloom";
        EXPECT_LT(open, 600.0);
    }
}

TEST(Ducking, StaysPutBetweenSyllables)
{
    for (double gap : {50.0, 100.0, 140.0}) {
        const auto g = gainCurve<Reverb>(plate(), P::reverbDuck, sung(5.0, -18, syllables(gap, 4.0)));
        const double ripple = spread(g, 1.3, 4.0), share = ripple / -mean(g, 1.3, 4.0);
        std::printf("[ MEASURED ] gaps of %.0f ms: ripple %.2f dB, %.0f%% of the depth\n", gap, ripple, 100 * share);
        EXPECT_LT(ripple, 1.0) << gap;
        EXPECT_LT(share, 0.15) << gap;
    }
}

TEST(Ducking, IgnoresBreathsAndRoomNoise)
{
    for (double level : {-12.0, -20.0}) {
        const Buf line = sung(6.0, level, [](double t) { return t >= 1.0 && t < 2.5 ? 1.0 : 0.0; });
        Buf breath = voice::noise(int(line.size()), std::pow(10.0, (level - 22.0) / 20.0));
        for (std::size_t i = 0; i < breath.size(); ++i) {
            const double t = double(i) / kFs;
            breath[i] *= float(t > 3.6 && t < 4.1 ? std::sin(std::numbers::pi * (t - 3.6) / 0.5) : 0.0);
        }
        const Buf room = voice::noise(int(line.size()), std::pow(10.0, (level - 32.0) / 20.0), 5);
        const auto g = gainCurve<Reverb>(plate(), P::reverbDuck, sum(sum(line, breath), room));
        std::printf("[ MEASURED ] voice at %.0f dBFS: breath and noise duck %.2f dB\n", level, mean(g, 3.6, 4.1));
        EXPECT_GT(mean(g, 3.6, 4.1), -0.7) << level;
        EXPECT_GT(mean(g, 4.5, 5.9), -0.3) << level;
        EXPECT_LT(spread(g, 4.5, 5.9), 0.3) << level;
    }
}

TEST(Ducking, ReactsAtOnceAfterALongSilenceAndFollowsAQuieterVerse)
{
    // Loud line, six seconds of nothing, the same line; then a verse 14 dB lower.
    const auto gate = [](double t) { return t < 1.0 || (t > 2.5 && t < 8.5) || (t > 10.0 && t < 10.5) ? 0.0 : t < 10.0 ? 1.0 : 0.2; };
    const auto g = gainCurve<Reverb>(plate(), P::reverbDuck, sung(16.0, -14, gate));
    const double full = mean(g, 1.5, 2.5);
    EXPECT_GT(mean(g, 4.0, 8.4), -0.2);
    EXPECT_NEAR(mean(g, 8.6, 9.0), full, 1.0);
    EXPECT_NEAR(mean(g, 12.5, 15.5), full, 1.0) << "two seconds into the quiet verse";
}

TEST(Ducking, MakesMoreRoomWhereTheWordsLive)
{
    const Buf key = sung(3.0, -18, phrase);
    const double body = mean(gainCurve<Reverb>(plate(), P::reverbDuck, key, 350.0), 1.5, 2.9);
    const double words = mean(gainCurve<Reverb>(plate(), P::reverbDuck, key, 2500.0), 1.5, 2.9);
    std::printf("[ MEASURED ] 350 Hz %.1f dB, 2.5 kHz %.1f dB\n", body, words);
    EXPECT_LT(words, body - 1.5);
    EXPECT_GT(words, body - 5.0);
}

TEST(Ducking, OneKnobGoesFromNothingToDeep)
{
    const Buf key = sung(3.0, -18, phrase);
    double previous = 1.0;
    for (float amount : {0.0f, 25.0f, 50.0f, 75.0f, 100.0f}) {
        const double g = mean(gainCurve<Reverb>(plate().with(P::reverbDuck, amount), P::reverbDuck, key), 1.5, 2.9);
        EXPECT_LT(g, previous - (amount > 0.0f ? 2.0 : 0.0));
        if (amount == 0.0f) { EXPECT_NEAR(g, 0.0, 1e-9); }
        previous = g;
    }
    EXPECT_LT(previous, -12.0);
}

TEST(Ducking, DelayUsesTheSameEar)
{
    const auto p = defaultValues().with(P::delaySync, 0).with(P::delayTime, 60).with(P::delayFeedback, 0);
    for (double level : {-12.0, -30.0}) {
        const auto g = gainCurve<Delay>(p, P::delayDuck, sung(5.0, level, syllables(100.0, 3.8)));
        EXPECT_NEAR(mean(g, 1.4, 3.7), -6.0, 1.0) << level;
        EXPECT_LT(spread(g, 1.4, 3.7), 1.0) << level;
        EXPECT_GT(mean(g, 4.5, 4.9), -0.6) << level;
    }
}

// Every style whose tail is long enough to cover words steps back by 5 dB or more.
TEST(Ducking, EveryStyleWithATailIsSidechained)
{
    const Buf key = sung(3.0, -18, phrase);
    for (const Style& s : styles()) {
        if (!s.values.on(P::reverbOn) || s.values.get(P::reverbDecay) < 0.8f) continue;
        const double g = mean(gainCurve<Reverb>(s.values.with(P::reverbPreDelay, 0), P::reverbDuck, key), 1.5, 2.9);
        std::printf("[ MEASURED ] %-14s %.1f dB\n", s.id, g);
        EXPECT_LT(g, -5.0) << s.id;
        EXPECT_GT(g, -11.0) << s.id;
    }
}
