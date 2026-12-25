// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// What a producer expects of the saturation knob: heard from low settings on, no mud,
// no fizz, the same loudness, and the same sound for a quiet take.
#include "SyntheticVoice.h"
#include "dsp/Saturator.h"

#include <gtest/gtest.h>

#include <cmath>
#include <complex>
#include <cstdio>
#include <initializer_list>
#include <numbers>
#include <utility>
#include <vector>

using namespace nefes;

namespace {
using Buf = std::vector<float>;
constexpr double kFs = 48000.0;
const char* const kNames[] = {"Tape", "Tube", "Hard"};

struct Partial { double hz, rmsDb; };

Buf tones(std::initializer_list<Partial> partials, double seconds = 3.0)
{
    Buf x(std::size_t(seconds * kFs));
    for (const auto& p : partials) {
        const double a = std::sqrt(2.0) * std::pow(10.0, p.rmsDb / 20.0);
        for (std::size_t i = 0; i < x.size(); ++i) x[i] += float(a * std::sin(2.0 * std::numbers::pi * p.hz * double(i) / kFs));
    }
    return x;
}

// Amplitude of one line over the last second; exact for whole hertz.
double line(const Buf& x, double hz)
{
    std::complex<double> sum = 0.0;
    const std::size_t from = x.size() - std::size_t(kFs);
    for (std::size_t i = from; i < x.size(); ++i) sum += double(x[i]) * std::polar(1.0, -2.0 * std::numbers::pi * hz * double(i - from) / kFs);
    return 2.0 * std::abs(sum) / kFs;
}

double thd(const Buf& x, double hz)
{
    double sum = 0.0;
    for (int k = 2; k * hz < 20000.0; ++k) sum += std::pow(line(x, k * hz), 2);
    return std::sqrt(sum) / line(x, hz);
}

double levelDb(const Buf& x)
{
    double sum = 0.0;
    for (std::size_t i = std::size_t(kFs); i < x.size(); ++i) sum += double(x[i]) * x[i];
    return 10.0 * std::log10(sum / double(x.size() - std::size_t(kFs)) + 1e-30);
}

// The K weighting of ITU-R BS.1770 at 48 kHz: loudness as heard rather than plain energy.
Buf kWeighted(const Buf& x)
{
    Biquad shelf, highpass;
    shelf.setCoeffs({1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585});
    highpass.setCoeffs({1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621});
    Buf y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) y[i] = float(highpass.process(shelf.process(x[i])));
    return y;
}

ParamValues setting(int type, float drive) { return defaultValues().with(P::satType, float(type)).with(P::satDrive, drive); }

Buf saturate(Buf x, const ParamValues& v)
{
    Saturator s;
    s.prepare(kFs, 512);
    for (std::size_t i = 0; i < x.size(); i += 512) {
        s.setParams(v);
        s.process(x.data() + i, int(std::min<std::size_t>(512, x.size() - i)));
    }
    return x;
}

// Words with loud and soft syllables at `rmsDb`.
Buf singer(double rmsDb, double hz = 160.0)
{
    voice::Options o;
    o.fs = kFs;
    o.seconds = 6.0;
    o.hz = [hz](double t) { return hz * (1.0 + 0.1 * std::sin(2.0 * std::numbers::pi * 0.6 * t)); };
    o.gain = [](double t) { return (0.55 + 0.45 * std::sin(2.0 * std::numbers::pi * 3.0 * t)) * (0.8 + 0.2 * std::sin(2.0 * std::numbers::pi * 0.7 * t)); };
    o.vowel = [](double t) { return std::fmod(t, 0.8) < 0.4 ? voice::kAh : voice::kEe; };
    Buf x = voice::sing(o);
    const float g = dbToGain(float(rmsDb - levelDb(x)));
    for (float& v : x) v *= g;
    return x;
}

// Above 1 kHz, where grit and presence are heard; bent low notes alone are not an effect.
Buf bright(const Buf& x)
{
    Biquad highpass;
    highpass.setCoeffs(design::highpass(1000.0, 0.7071, kFs));
    Buf y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) y[i] = float(highpass.process(x[i]));
    return y;
}

// What saturation adds, relative to the voice: the best scaled copy of the input is taken out first.
double addedDb(const Buf& in, const Buf& out, int latency)
{
    double xy = 0.0, xx = 0.0, yy = 0.0;
    for (std::size_t i = std::size_t(kFs); i < in.size(); ++i) {
        const double x = in[i - std::size_t(latency)], y = out[i];
        xy += x * y; xx += x * x; yy += y * y;
    }
    return 10.0 * std::log10((yy - xy * xy / xx) / yy);
}
} // namespace

TEST(Saturation, IsHeardFromLowSettingsOnForLoudAndQuietTakes)
{
    Saturator probe;
    probe.prepare(kFs, 512);
    for (double level : {-18.0, -30.0}) {
        const Buf in = singer(level), heard = bright(in);
        for (int type = 0; type < 3; ++type) {
            double previous = -100.0;
            for (float drive : {15.0f, 30.0f, 50.0f, 75.0f, 100.0f}) {
                const double added = addedDb(heard, bright(saturate(in, setting(type, drive))), probe.latencySamples());
                std::printf("[ MEASURED ] voice %.0f dBFS, %s %3.0f%%: added %.1f dB\n", level, kNames[type], drive, added);
                if (drive == 15.0f) { EXPECT_GT(added, level < -20.0 ? -24.0 : -20.0) << kNames[type]; }
                if (drive == 30.0f) { EXPECT_GT(added, level < -20.0 ? -20.0 : -16.0) << kNames[type]; }
                EXPECT_GT(added, previous + 1.0) << kNames[type] << " " << drive << ": every part of the knob does something";
                EXPECT_LT(added, -3.5) << "still a voice at the top";
                previous = added;
            }
        }
    }
}

TEST(Saturation, AQuietTakeIsSaturatedLikeALoudOne)
{
    for (int type = 0; type < 3; ++type) {
        const double loud = thd(saturate(tones({{500, -12}}, 5.0), setting(type, 30)), 500);
        const double quiet = thd(saturate(tones({{500, -30}}, 5.0), setting(type, 30)), 500);
        std::printf("[ MEASURED ] %s 30%%: THD %.1f%% at -12 dBFS, %.1f%% at -30\n", kNames[type], 100 * loud, 100 * quiet);
        EXPECT_GT(quiet, 0.35 * loud) << kNames[type];
        EXPECT_LT(quiet, loud) << kNames[type] << ": singing louder still pushes it harder";
    }
}

// A strong 100 Hz fundamental under a 1.5 kHz formant: the side lines at 1.4 and 1.6 kHz are the mud.
TEST(Saturation, LowNotesDoNotMuddyTheFormants)
{
    for (int type = 0; type < 3; ++type) {
        const auto v = setting(type, 50);
        const Buf out = saturate(tones({{100, -20}, {1500, -28}}), v);
        double side = 0.0;
        for (double hz : {1300.0, 1400.0, 1600.0, 1700.0}) side += std::pow(line(out, hz), 2);
        const double mud = 10 * std::log10(side / std::pow(line(out, 1500), 2));
        const double body = 20 * std::log10(thd(saturate(tones({{500, -18}}), v), 500));
        std::printf("[ MEASURED ] %s 50%%: side lines %.1f dB, harmonics of 500 Hz %.1f dB\n", kNames[type], mud, body);
        EXPECT_LT(mud, body + 2.0) << kNames[type];
    }
}

// An "s" is noise around 7 kHz. Its difference tones fall into the words and sound like spitting.
TEST(Saturation, SibilantsStayClean)
{
    for (int type = 0; type < 3; ++type)
        for (float drive : {30.0f, 100.0f}) {
            const Buf out = saturate(tones({{6500, -21}, {7300, -21}}), setting(type, drive));
            double spit = 0.0;
            for (double hz : {800.0, 1600.0, 4900.0, 5700.0, 8100.0, 8900.0, 13000.0, 13800.0, 14600.0}) spit += std::pow(line(out, hz), 2);
            const double below = 10 * std::log10(spit / (std::pow(line(out, 6500), 2) + std::pow(line(out, 7300), 2)));
            std::printf("[ MEASURED ] %s %3.0f%%: sibilant products %.1f dB\n", kNames[type], drive, below);
            EXPECT_LT(below, drive < 50.0f ? -40.0 : -16.0) << kNames[type] << " " << drive;
        }
}

// Harmonics above 10 kHz are fizz, not presence.
TEST(Saturation, AddsPresenceRatherThanFizz)
{
    for (int type = 0; type < 3; ++type) {
        const Buf out = saturate(tones({{1000, -18}}), setting(type, 100));
        double presence = 0.0, fizz = 0.0;
        for (int k = 2; k <= 6; ++k) presence += std::pow(line(out, 1000.0 * k), 2);
        for (int k = 10; k <= 19; ++k) fizz += std::pow(line(out, 1000.0 * k), 2);
        EXPECT_LT(10 * std::log10(fizz / presence), -18.0) << kNames[type];
        EXPECT_LT(10 * std::log10(fizz) - 20 * std::log10(line(out, 1000)), -30.0) << kNames[type];
    }
}

TEST(Saturation, LoudnessIsHeldForEveryVoiceAndTakeLevel)
{
    double worst = 0.0;
    for (double hz : {110.0, 160.0, 320.0})
        for (double level : {-12.0, -18.0, -26.0}) {
            const Buf in = singer(level, hz);
            const double before = levelDb(in), beforeK = levelDb(kWeighted(in));
            for (int type = 0; type < 3; ++type)
                for (float drive : {15.0f, 30.0f, 50.0f, 100.0f}) {
                    const Buf out = saturate(in, setting(type, drive));
                    const double rms = levelDb(out) - before, loudness = levelDb(kWeighted(out)) - beforeK;
                    worst = std::max({worst, std::abs(rms), std::abs(loudness)});
                   EXPECT_NEAR(rms, 0.0, 1.0) << kNames[type] << " " << drive << "% " << hz << " Hz " << level;
                    EXPECT_NEAR(loudness, 0.0, 1.0) << kNames[type] << " " << drive << "% " << hz << " Hz " << level;
                }
        }
    std::printf("[ MEASURED ] worst level or loudness change %.2f dB\n", worst);
}

// A loud entry after a quiet verse must not explode while the drive finds the new level.
TEST(Saturation, ALoudEntryAfterAQuietLineDoesNotBurst)
{
    Buf in = tones({{300, -30}}, 5.0);
    for (std::size_t i = std::size_t(4.0 * kFs); i < in.size(); ++i) in[i] *= 6.0f;   // +15.6 dB
    for (int type = 0; type < 3; ++type) {
        const Buf out = saturate(in, setting(type, 40));
        double entry = 0.0, settled = 0.0;
        for (std::size_t i = std::size_t(4.01 * kFs); i < std::size_t(4.06 * kFs); ++i) entry += double(out[i]) * out[i];
        for (std::size_t i = std::size_t(4.7 * kFs); i < std::size_t(4.75 * kFs); ++i) settled += double(out[i]) * out[i];
        EXPECT_NEAR(10 * std::log10(entry / settled), 0.0, 2.0) << kNames[type];
    }
}
