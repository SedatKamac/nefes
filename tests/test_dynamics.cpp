// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Measures Gate, Eq, DeEsser, Dynamics, Saturator and Limiter against docs/design/MIX.md.
#include "dsp/DeEsser.h"
#include "dsp/Dynamics.h"
#include "dsp/Eq.h"
#include "dsp/Gate.h"
#include "dsp/Limiter.h"
#include "dsp/Saturator.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <new>
#include <random>
#include <vector>

using namespace nefes;
using Signal = std::vector<float>;

static std::atomic<long> allocations {0};
#ifndef __SANITIZE_ADDRESS__   // ASan brings its own allocator; the plain build does the counting
[[gnu::noinline]] void* operator new(std::size_t size)
{
    ++allocations;
    if (void* p = std::malloc(size)) return p;
    throw std::bad_alloc();
}
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#endif

namespace {
constexpr double kPi = std::numbers::pi;

ParamValues with(ParamValues v, std::initializer_list<std::pair<ParamId, float>> changes)
{
    for (auto [id, value] : changes) v = v.with(id, value);
    return v;
}

Signal sine(double hz, double rmsDb, double fs, int n, double phase = 0.0)
{
    Signal s(static_cast<std::size_t>(n));
    const double a = std::sqrt(2.0) * std::pow(10.0, rmsDb / 20.0);
    for (int i = 0; i < n; ++i) s[static_cast<std::size_t>(i)] = static_cast<float>(a * std::sin(2.0 * kPi * hz * i / fs + phase));
    return s;
}

double rmsDb(const Signal& s, std::size_t from = 0)
{
    double sum = 0.0;
    for (std::size_t i = from; i < s.size(); ++i) sum += double(s[i]) * s[i];
    return 10.0 * std::log10(sum / double(s.size() - from) + 1e-30);
}

// Amplitude of one frequency; exact when the window holds whole cycles.
double toneAmp(const Signal& s, double hz, double fs, std::size_t from)
{
    std::complex<double> sum = 0.0;
    for (std::size_t i = from; i < s.size(); ++i) sum += double(s[i]) * std::polar(1.0, -2.0 * kPi * hz * double(i) / fs);
    return 2.0 * std::abs(sum) / double(s.size() - from);
}

// Harmonics of a gliding voice pitch, falling 6 dB per octave, with syllables.
Signal voice(double fs, int n, double levelDb)
{
    Signal s(static_cast<std::size_t>(n));
    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / fs;
        phase += 2.0 * kPi * (150.0 + 20.0 * std::sin(2.0 * kPi * 0.7 * t)) / fs;
        double x = 0.0;
        for (int k = 1; k <= 25; ++k) x += std::sin(k * phase + k * k * 0.3) / k;
        s[static_cast<std::size_t>(i)] = static_cast<float>(x * (0.6 + 0.4 * std::sin(2.0 * kPi * 4.0 * t)));
    }
    const float g = dbToGain(static_cast<float>(levelDb - rmsDb(s)));
    for (float& x : s) x *= g;
    return s;
}

Signal noise(int n, float peak, unsigned seed = 1)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-peak, peak);
    Signal s(static_cast<std::size_t>(n));
    for (float& x : s) x = d(rng);
    return s;
}

template <class M> void block(M& m, float* x, int n)
{
    if constexpr (std::is_same_v<M, Limiter>) m.process(x, nullptr, n);
    else m.process(x, n);
}

template <class M> Signal run(M& m, Signal s, const ParamValues& v, int size = 512)
{
    for (std::size_t i = 0; i < s.size(); i += std::size_t(size)) {
        m.setParams(v);
        block(m, s.data() + i, int(std::min(s.size() - i, std::size_t(size))));
    }
    return s;
}

template <class M> Signal render(const Signal& s, const ParamValues& v, double fs = 48000.0, int size = 512)
{
    M m;
    m.prepare(fs, size);
    return run(m, s, v, size);
}

ParamValues busy()
{
    return with(defaultValues(), {{P::gateOn, 1}, {P::eqLowCut, 120}, {P::eqBodyGain, 3}, {P::eqMudGain, -6}, {P::eqPresenceGain, 4},
        {P::eqAirGain, 6}, {P::eqHighCut, 12000}, {P::deessAmount, 80}, {P::levelerAmount, 60}, {P::satType, 1}, {P::satDrive, 70}, {P::satMix, 60}});
}
ParamValues allOff()
{
    return with(busy(), {{P::gateOn, 0}, {P::eqOn, 0}, {P::deessOn, 0}, {P::compOn, 0}, {P::satOn, 0}, {P::limiterOn, 0}});
}
} // namespace

// --- Contract shared by every module -----------------------------------------
template <class M> class Contract : public testing::Test {};
using Modules = testing::Types<Gate, Eq, DeEsser, Dynamics, Saturator, Limiter>;
TYPED_TEST_SUITE(Contract, Modules);

TYPED_TEST(Contract, OutputDoesNotDependOnBlockSize)
{
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0}) {
        const Signal in = voice(fs, 12000, -12);
        const Signal reference = render<TypeParam>(in, busy(), fs, 512);
        for (int size : {1, 17}) {
            const Signal out = render<TypeParam>(in, busy(), fs, size);
            for (std::size_t i = 0; i < in.size(); ++i) ASSERT_NEAR(out[i], reference[i], 1e-6) << fs << " " << size << " " << i;
        }
    }
}

TYPED_TEST(Contract, SwitchedOffIsADelayedCopyAndLatencyIsConstant)
{
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0}) {
        TypeParam m;
        m.prepare(fs, 512);
        const int latency = m.latencySamples();
        const Signal in = noise(9600, 0.5f), out = run(m, in, allOff());
        EXPECT_EQ(m.latencySamples(), latency);
        run(m, in, busy());
        EXPECT_EQ(m.latencySamples(), latency);
        if constexpr (!std::is_same_v<TypeParam, DeEsser>) {   // allpass by design, tested below
            for (std::size_t i = std::size_t(latency); i < in.size(); ++i) { ASSERT_NEAR(out[i], in[i - std::size_t(latency)], 1e-6); }
        }
    }
}

TYPED_TEST(Contract, SurvivesBadInputAndReturnsToSilence)
{
    TypeParam m;
    m.prepare(48000, 512);
    Signal in = noise(48000, 1.0f);
    in[100] = std::numeric_limits<float>::quiet_NaN();
    in[200] = std::numeric_limits<float>::infinity();
    in[300] = 1e30f;
    for (float x : run(m, in, busy())) ASSERT_TRUE(std::isfinite(x) && std::abs(x) < 50.0f);
    const Signal tail = run(m, Signal(96000, 0.0f), busy());
    for (std::size_t i = 48000; i < tail.size(); ++i) ASSERT_LT(std::abs(tail[i]), 1e-6f);
    m.reset();
    for (float x : run(m, Signal(4800, 0.0f), busy())) ASSERT_LT(std::abs(x), 1e-9f);
}

TYPED_TEST(Contract, ChangingEverythingNeitherClicksNorAllocates)
{
    TypeParam m;
    m.prepare(48000, 512);
    // A click is energy far above a 200 Hz tone, whose own second difference is about 2e-4.
    Signal s = sine(200, -15, 48000, 512 * 187);
    const auto low = with(busy(), {{P::eqLowCut, 20}, {P::eqBodyGain, -6}, {P::eqMudFreq, 900}, {P::compMakeup, 0}, {P::compMix, 20},
        {P::satType, 0}, {P::satDrive, 10}, {P::limiterCeiling, -3}, {P::gateRange, 6}, {P::deessFreq, 3000}});
    const ParamValues sets[] = {busy(), low, allOff()};
    const long before = allocations.load();
    for (std::size_t i = 0; i + 512 <= s.size(); i += 512) {
        m.setParams(sets[(i / 4096) % 3]);
        block(m, s.data() + i, 512);
    }
    EXPECT_EQ(allocations.load(), before);
    float worst = 0.0f;
    for (std::size_t i = 4800; i < s.size(); ++i) worst = std::max(worst, std::abs(s[i] - 2 * s[i - 1] + s[i - 2]));
    EXPECT_LT(worst, 0.012f);
}

TYPED_TEST(Contract, ReportsCpu)
{
    TypeParam m;
    m.prepare(48000, 512);
    const Signal in = voice(48000, 480000, -18);
    const auto start = std::chrono::steady_clock::now();
    run(m, in, busy());
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("[ MEASURED ] real-time factor %.5f, latency at 48 kHz %d samples\n", seconds / 10.0, m.latencySamples());
}

// --- Gate --------------------------------------------------------------------
TEST(GateTest, OpensClosesWithHysteresisAndRespectsRange)
{
    const auto v = with(defaultValues(), {{P::gateOn, 1}, {P::gateThreshold, -40}, {P::gateRange, 18}});
    Gate m;
    m.prepare(48000, 512);
    const auto level = [&](double db) { return rmsDb(run(m, sine(500, db, 48000, 96000), v), 76800) - db; };
    EXPECT_NEAR(level(-42), -18, 0.1);   // never opened
    EXPECT_NEAR(level(-38), 0, 0.1);
    EXPECT_NEAR(level(-42), 0, 0.1);     // inside the hysteresis: stays open
    EXPECT_NEAR(level(-46), -18, 0.1);
    EXPECT_NEAR(m.gainReductionDb(), 18, 0.1);
}

TEST(GateTest, HoldsAtLeastSixtyMilliseconds)
{
    Gate m;
    m.prepare(48000, 1);
    const auto v = with(defaultValues(), {{P::gateOn, 1}, {P::gateThreshold, -40}, {P::gateRange, 40}, {P::gateRelease, 20}});
    run(m, sine(500, -20, 48000, 24000), v, 1);
    int held = 0;
    float x = 0.0f;
    do { x = 0.0f; m.setParams(v); m.process(&x, 1); ++held; } while (m.gainReductionDb() < 0.5f && held < 48000);
    EXPECT_GT(held, 0.060 * 48000);
    EXPECT_LT(held, 0.120 * 48000);   // hold plus the time the 10 ms detector needs to fall 24 dB
}

// --- EQ ----------------------------------------------------------------------
namespace {
using C = std::complex<double>;
double shelfDb(double f, double f0, double q, double db, bool high)
{
    const double A = std::pow(10, db / 40), k = std::sqrt(A) / q;
    const C s = high ? C(0, f / f0) : C(0, f0 / f);   // a low shelf mirrors a high shelf
    return 20 * std::log10(std::abs(A * (A * s * s + k * s + 1.0) / (s * s + k * s + A)));
}
double bellDb(double f, double f0, double q, double db)
{
    const double A = std::pow(10, db / 40);
    const C s(0, f / f0);
    return 20 * std::log10(std::abs((s * s + s * A / q + 1.0) / (s * s + s / (A * q) + 1.0)));
}
double butterworthDb(double ratio, int order) { return -10 * std::log10(1 + std::pow(ratio, 2 * order)); }
} // namespace

TEST(EqTest, FollowsTheAnalogueCurveTo16kHz)
{
    struct Case { std::vector<std::pair<ParamId, float>> set; std::function<double(double)> curve; };
    std::vector<Case> cases {
        {{{P::eqLowCut, 80}}, [](double f) { return butterworthDb(80 / f, 3); }},
        {{{P::eqLowCut, 400}}, [](double f) { return butterworthDb(400 / f, 3); }},
        {{{P::eqHighCut, 2000}}, [](double f) { return butterworthDb(f / 2000, 2); }},
        {{{P::eqHighCut, 11000}}, [](double f) { return butterworthDb(f / 11000, 2); }},
        {{{P::eqHighCut, 18000}}, [](double f) { return butterworthDb(f / 18000, 2); }}};
    for (float g : {-12.0f, -3.0f, 4.0f, 12.0f}) {
        cases.push_back({{{P::eqBodyGain, g}}, [g](double f) { return shelfDb(f, 180, 0.7, g, false); }});
        cases.push_back({{{P::eqAirGain, g}}, [g](double f) { return shelfDb(f, 10000, 0.6, g, true); }});
        cases.push_back({{{P::eqMudFreq, 320}, {P::eqMudGain, g}}, [g](double f) { return bellDb(f, 320, 1.2, g); }});
        cases.push_back({{{P::eqPresenceFreq, 3500}, {P::eqPresenceGain, g}}, [g](double f) { return bellDb(f, 3500, 0.8, g); }});
        cases.push_back({{{P::eqPresenceFreq, 8000}, {P::eqPresenceGain, g}}, [g](double f) { return bellDb(f, 8000, 0.8, g); }});
    }
    double worst = 0.0;
    for (double fs : {44100.0, 48000.0, 96000.0})
        for (std::size_t c = 0; c < cases.size(); ++c) {
            auto v = defaultValues().with(P::eqLowCut, 20);
            for (auto [id, value] : cases[c].set) v = v.with(id, value);
            Signal impulse(std::size_t(fs / 2), 0.0f);
            impulse[0] = 1.0f;
            const Signal h = render<Eq>(impulse, v, fs);
            for (double f : {30.0, 60.0, 120.0, 180.0, 320.0, 700.0, 1500.0, 3500.0, 6000.0, 8000.0, 10000.0, 12000.0, 14000.0, 16000.0}) {
                const double want = cases[c].curve(f);
                if (want < -50) continue;
                const double got = 20 * std::log10(toneAmp(h, f, fs, 0) * double(h.size()) / 2);
                worst = std::max(worst, std::abs(got - want));
                EXPECT_NEAR(got, want, 1.0) << "case " << c << " at " << f << " Hz, fs " << fs;
            }
        }
    std::printf("[ MEASURED ] worst EQ error %.3f dB\n", worst);
}

// --- De-esser ----------------------------------------------------------------
namespace {
Signal ess(int n, float gainDb)   // noise band above 5 kHz, like a sung "s"
{
    Signal s = noise(n, 0.5f);
    Biquad a, b;
    a.setCoeffs(design::highpass(5000, 0.541, 48000));
    b.setCoeffs(design::highpass(5000, 1.307, 48000));
    for (float& x : s) x = float(b.process(a.process(x))) * dbToGain(gainDb);
    return s;
}
double reductionOf(const Signal& s, const ParamValues& v)
{
    DeEsser m;
    m.prepare(48000, 512);
    double sum = 0.0;
    int blocks = 0;
    for (std::size_t i = 0; i + 512 <= s.size(); i += 512, ++blocks) {
        Signal part(s.begin() + long(i), s.begin() + long(i) + 512);
        m.setParams(v);
        m.process(part.data(), 512);
        sum += m.gainReductionDb();
    }
    return sum / blocks;
}
} // namespace

TEST(DeEsserTest, ReductionDoesNotDependOnLevel)
{
    const double loud = reductionOf(ess(48000, 0), defaultValues());
    const double quiet = reductionOf(ess(48000, -15), defaultValues());
    std::printf("[ MEASURED ] default 's' reduction %.2f dB, 15 dB quieter %.2f dB\n", loud, quiet);
    EXPECT_NEAR(loud, quiet, 1.0);
    EXPECT_GE(loud, 3.0);
    EXPECT_LE(loud, 4.2);
    EXPECT_LE(reductionOf(ess(48000, 0), defaultValues().with(P::deessAmount, 100)), 12.01);
    EXPECT_LT(reductionOf(ess(48000, -60), defaultValues()), 0.1);          // below the floor
    EXPECT_LT(reductionOf(voice(48000, 48000, -18), defaultValues()), 0.1); // vowels stay untouched
}

TEST(DeEsserTest, SplitSumsFlatWhenOff)
{
    Signal impulse(24000, 0.0f);
    impulse[0] = 1.0f;
    const Signal h = render<DeEsser>(impulse, allOff());
    for (double f : {100.0, 1000.0, 5000.0, 6500.0, 8000.0, 16000.0})
        EXPECT_NEAR(20 * std::log10(toneAmp(h, f, 48000, 0) * 12000), 0.0, 0.01) << f;
}

// --- Dynamics ----------------------------------------------------------------
TEST(DynamicsTest, FollowsTheStaticCurve)
{
    const auto v = with(defaultValues(), {{P::levelerAmount, 0}, {P::compMakeup, 0}});
    const auto reduction = [&](double db) { return db - rmsDb(render<Dynamics>(sine(1000, db, 48000, 96000), v), 48000); };
    std::printf("[ MEASURED ] reduction at -10 dBFS RMS: %.3f dB\n", reduction(-10));
    EXPECT_NEAR(reduction(-10), 7.14, 0.5);
    EXPECT_NEAR(reduction(-20), 0.714 * 9 / 12, 0.3);   // middle of the 6 dB knee
    EXPECT_NEAR(reduction(-24), 0.0, 0.05);
    EXPECT_NEAR(reduction(-4), 11.43, 0.5);
}

TEST(DynamicsTest, LevelerIsUnityAtMinus18AndEvensOutLevels)
{
    const auto v = with(defaultValues(), {{P::levelerAmount, 100}, {P::compRatio, 1}, {P::compMakeup, 0}});
    const auto out = [&](double db) { return rmsDb(render<Dynamics>(sine(1000, db, 48000, 480000), v), 432000); };
    EXPECT_NEAR(out(-18), -18, 0.3);
    EXPECT_NEAR(out(-10), -16, 0.3);
    EXPECT_NEAR(out(-40), -34, 0.3);
}

TEST(DynamicsTest, AttackAndReleaseTimes)
{
    const auto v = with(defaultValues(), {{P::levelerAmount, 0}, {P::compMakeup, 0}, {P::compAttack, 30}, {P::compRelease, 200}});
    Dynamics m;
    m.prepare(48000, 48);
    run(m, sine(1000, -40, 48000, 48000), v, 48);
    const auto millisecondsUntil = [&](double db, auto reached) {
        const Signal s = sine(1000, db, 48000, 96000);
        for (int ms = 0; ms < 2000; ++ms) {
            Signal part(s.begin() + ms * 48, s.begin() + ms * 48 + 48);
            m.setParams(v);
            m.process(part.data(), 48);
            if (reached(m.gainReductionDb())) return ms + 1;
        }
        return -1;
    };
    // The 10 ms detector adds a little to both.
    EXPECT_NEAR(millisecondsUntil(-10, [](float g) { return g > 7.14 * 0.632; }), 32, 6);
    run(m, sine(1000, -10, 48000, 48000), v, 48);
    EXPECT_NEAR(millisecondsUntil(-60, [](float g) { return g < 7.14 * 0.368; }), 212, 25);
}

TEST(DynamicsTest, DefaultGainStagingKeepsAVoiceNearMinus18)
{
    const double out = rmsDb(render<Dynamics>(voice(48000, 480000, -18), defaultValues()), 96000);
    std::printf("[ MEASURED ] voice at -18 leaves the defaults at %.2f dBFS RMS\n", out);
    EXPECT_NEAR(out, -18, 1.5);
}

// --- Saturator ---------------------------------------------------------------
TEST(SaturatorTest, DistortionMatchesTheTable)
{
    const double want[3][4] = {{2, 4.5, 8, 17}, {4, 7.5, 12, 22}, {4, 8, 14, 26}};
    for (int type = 0; type < 3; ++type)
        for (int d = 0; d < 4; ++d) {
            const float drive[] = {15, 30, 50, 100};
            const auto v = with(defaultValues(), {{P::satType, float(type)}, {P::satDrive, drive[d]}});
            const Signal out = render<Saturator>(sine(1000, -18, 48000, 96000), v);
            double sum = 0.0, h2 = 0.0;
            for (int k = 2; k <= 20; ++k) {
                const double a = toneAmp(out, 1000.0 * k, 48000, 48000);
                sum += a * a;
                if (k == 2) h2 = a;
            }
            const double thd = 100 * std::sqrt(sum) / toneAmp(out, 1000, 48000, 48000);
            std::printf("[ MEASURED ] type %d drive %3.0f: THD %.2f%%, target %.1f%%\n", type, drive[d], thd, want[type][d]);
            EXPECT_NEAR(thd / want[type][d], 1.0, 0.15);
            if (type == 1) { EXPECT_GT(h2 * h2, 0.5 * sum); }   // tube: the second harmonic dominates
        }
}

// Seven seconds let the slow level followers settle; their last drift would be read as aliasing.
// The band is 0 to 20 kHz: the half-band filter lets harmonics just above Nyquist
// fold into the inaudible strip between 20 kHz and Nyquist. That part is printed.
TEST(SaturatorTest, AudibleAliasingStaysBelowMinus70)
{
    for (double fs : {44100.0, 48000.0, 96000.0})
        for (int type = 0; type < 3; ++type) {
            const auto v = with(defaultValues(), {{P::satType, float(type)}, {P::satDrive, 100}});
            double worst = -200.0, worstAbove = -200.0;
            for (double hz : {3989.0, 5011.0, 7001.0}) {
                const Signal out = render<Saturator>(sine(hz, -18, fs, int(8 * fs)), v, fs);
                double audible = 1e-20, above = 1e-20;
                for (int k = 2; k < 80; ++k) {
                    const double folded = std::abs(hz * k - fs * std::round(hz * k / fs));
                    if (hz * k > fs / 2) { (folded <= 20000 ? audible : above) += std::pow(toneAmp(out, folded, fs, std::size_t(7 * fs)), 2); }
                }
                const double carrier = std::pow(toneAmp(out, hz, fs, std::size_t(7 * fs)), 2);
                worst = std::max(worst, 10 * std::log10(audible / carrier));
                worstAbove = std::max(worstAbove, 10 * std::log10(above / carrier));
            }
            std::printf("[ MEASURED ] fs %.0f type %d drive 100: aliasing %.1f dB up to 20 kHz, %.1f dB above\n", fs, type, worst, worstAbove);
            EXPECT_LT(worst, -70.0);
        }
}

TEST(SaturatorTest, LoudnessIsHeldAndThePartialMixDoesNotComb)
{
    const Signal in = voice(48000, 192000, -18);
    double worst = 0.0;
    for (int type = 0; type < 3; ++type)
        for (float drive : {0.0f, 15.0f, 30.0f, 50.0f, 75.0f, 100.0f}) {
            const auto v = with(defaultValues(), {{P::satType, float(type)}, {P::satDrive, drive}});
            const double change = rmsDb(render<Saturator>(in, v), 4800) - rmsDb(in, 4800);
            worst = std::max(worst, std::abs(change));
            EXPECT_NEAR(change, 0.0, 1.0) << type << " " << drive;
        }
    std::printf("[ MEASURED ] worst saturation level change %.2f dB\n", worst);
    const auto half = with(defaultValues(), {{P::satDrive, 0}, {P::satMix, 50}});
    for (double f : {100.0, 1000.0, 5000.0, 12000.0, 16000.0})
        EXPECT_NEAR(rmsDb(render<Saturator>(sine(f, -30, 48000, 48000), half), 9600), -30, 0.1) << f;
}

// --- Limiter -----------------------------------------------------------------
namespace {
double truePeakDb(const Signal& s)   // independent 16x reader, 64 taps a side
{
    double peak = 0.0;
    for (int phase = 0; phase < 16; ++phase) {
        double h[128], sum = 0.0;
        for (int k = 0; k < 128; ++k) {
            const double t = k - 63 - phase / 16.0;
            h[k] = (std::abs(t) < 1e-9 ? 1.0 : std::sin(kPi * t) / (kPi * t)) * std::pow(std::cos(kPi * t / 130.0), 2);
            sum += h[k];
        }
        for (std::size_t i = 0; i + 128 < s.size(); ++i) {
            double y = 0.0;
            for (std::size_t k = 0; k < 128; ++k) y += h[k] * s[i + k];
            peak = std::max(peak, std::abs(y / sum));
        }
    }
    return 20 * std::log10(peak);
}
} // namespace

TEST(LimiterTest, HoldsTheTruePeakCeiling)
{
    const auto check = [](const char* name, Signal in, double fs) {
        const Signal out = render<Limiter>(in, defaultValues(), fs);
        float sample = 0.0f;
        for (float x : out) sample = std::max(sample, std::abs(x));
        const double tp = truePeakDb(out);
        std::printf("[ MEASURED ] %-22s true peak %.3f dBTP, ceiling -1\n", name, tp);
        EXPECT_LE(gainToDb(sample), -1.0f + 1e-3f) << name;
        EXPECT_LE(tp, -0.7) << name;
    };
    for (double fs : {44100.0, 48000.0, 96000.0}) check("quarter-rate sine", sine(fs / 4, 0, fs, 12000, kPi / 4), fs);
    check("loud voice", voice(48000, 48000, 0), 48000);
    check("loud 's' burst", ess(24000, 14), 48000);
    check("white noise +12 dB", noise(24000, 4.0f), 48000);
    Signal clicks(24000, 0.0f);
    for (std::size_t i = 500; i < clicks.size(); i += 777) { clicks[i] = 3.0f; clicks[i + 1] = 3.0f; }
    check("clicks", clicks, 48000);
}

TEST(LimiterTest, QuietSignalPassesUntouchedAndChannelsAreLinked)
{
    Limiter m;
    m.prepare(48000, 512);
    const std::size_t latency = std::size_t(m.latencySamples());
    const Signal quiet = noise(9600, 0.3f), out = run(m, quiet, defaultValues());
    for (std::size_t i = latency; i < out.size(); ++i) ASSERT_NEAR(out[i], quiet[i - latency], 1e-6);
    Signal l = sine(300, 3, 48000, 512), r = sine(300, -20, 48000, 512);
    for (int i = 0; i < 20; ++i) { l = sine(300, 3, 48000, 512); r = sine(300, -20, 48000, 512); m.setParams(defaultValues()); m.process(l.data(), r.data(), 512); }
    EXPECT_NEAR(rmsDb(l) - rmsDb(r), 23.0, 0.05);
}
