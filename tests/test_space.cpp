// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Doubler, Delay and Reverb: sound targets, robustness and click tests.
#include "dsp/Delay.h"
#include "dsp/Doubler.h"
#include "dsp/Reverb.h"

#include <gtest/gtest.h>

#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace nefes;

namespace {

using Buf = std::vector<float>;
constexpr double kPi = std::numbers::pi;
struct Stereo { Buf l, r; };

double db(double ratio) { return 20.0 * std::log10(std::max(ratio, 1e-30)); }

double rms(const Buf& x, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    double e = 0.0;
    to = std::min(to, x.size());
    for (std::size_t i = from; i < to; ++i) e += double(x[i]) * x[i];
    return std::sqrt(e / double(std::max<std::size_t>(1, to - from)));
}

double rms(const Stereo& s, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    return std::sqrt(0.5 * (std::pow(rms(s.l, from, to), 2) + std::pow(rms(s.r, from, to), 2)));
}

double peak(const Buf& x, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    double p = 0.0;
    for (std::size_t i = from; i < std::min(to, x.size()); ++i) p = std::max(p, std::abs(double(x[i])));
    return p;
}

void fft(std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const auto w = std::polar(1.0, -2.0 * kPi / double(len));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> t = 1.0;
            for (std::size_t k = 0; k < len / 2; ++k, t *= w) {
                const auto u = a[i + k], v = a[i + k + len / 2] * t;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

std::vector<double> powerSpectrum(const Buf& x, std::size_t from, std::size_t n)
{
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < n; ++i)
        a[i] = double(x[from + i]) * (0.5 - 0.5 * std::cos(2.0 * kPi * double(i) / double(n)));
    fft(a);
    std::vector<double> p(n / 2);
    for (std::size_t i = 0; i < n / 2; ++i) p[i] = std::norm(a[i]);
    return p;
}

// Periodic pink noise, exactly 1/f between 20 Hz and 20 kHz, RMS 0.1.
Buf pinkPeriod(double fs, std::size_t n = 1u << 18)
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> phase(0.0, 2.0 * kPi);
    std::vector<std::complex<double>> a(n);
    for (std::size_t k = 1; k < n / 2; ++k) {
        const double f = double(k) * fs / double(n);
        if (f >= 20.0 && f <= 20000.0) a[k] = std::polar(1.0 / std::sqrt(f), phase(rng));
    }
    fft(a);
    Buf x(n);
    for (std::size_t i = 0; i < n; ++i) x[i] = float(a[i].real());
    const float g = float(0.1 / rms(x));
    for (auto& v : x) v *= g;
    return x;
}

// Two cascaded RBJ biquads. type 0 = band-pass, 1 = high-pass.
Buf filter(const Buf& x, double fs, double f, int type)
{
    const double w = 2.0 * kPi * f / fs, q = type == 0 ? 1.6 : 0.7071;
    const double al = std::sin(w) / (2.0 * q), c = std::cos(w), a0 = 1.0 + al;
    const double b0 = (type == 0 ? al : (1.0 + c) / 2.0) / a0;
    const double b1 = (type == 0 ? 0.0 : -(1.0 + c)) / a0, b2 = (type == 0 ? -al : (1.0 + c) / 2.0) / a0;
    Buf y = x;
    for (int stage = 0; stage < 2; ++stage) {
        double z1 = 0.0, z2 = 0.0;
        for (auto& v : y) {
            const double in = v, out = b0 * in + z1;
            z1 = b1 * in + 2.0 * c / a0 * out + z2;
            z2 = b2 * in - (1.0 - al) / a0 * out;
            v = float(out);
        }
    }
    return y;
}

ParamValues wetParams()
{
    return defaultValues().with(P::doublerOn, 1).with(P::delayDuck, 0).with(P::reverbDuck, 0)
        .with(P::reverbPreDelay, 0);
}

ParamValues reverbParams(int type, double decay)
{
    return wetParams().with(P::reverbType, float(type)).with(P::reverbDecay, float(decay));
}

// Runs dual-mono input through a module; `change` may alter parameters before a block.
template <typename Fx, typename Change>
Stereo run(Fx& fx, const Buf& in, const Buf& key, int block, Change change)
{
    Stereo s { in, in };
    for (std::size_t i = 0; i < in.size(); i += std::size_t(block)) {
        const int n = int(std::min(in.size() - i, std::size_t(block)));
        change(fx, i);
        if constexpr (std::is_same_v<Fx, Doubler>) fx.process(s.l.data() + i, s.r.data() + i, n);
        else fx.process(s.l.data() + i, s.r.data() + i, key.empty() ? nullptr : key.data() + i, n);
    }
    return s;
}

template <typename Fx>
Stereo render(const ParamValues& p, const Buf& in, double fs = 48000.0, int block = 512, const Buf& key = {})
{
    Fx fx;
    fx.prepare(fs, 512);
    fx.setParams(p);
    fx.reset();
    return run(fx, in, key, block, [&](Fx& f, std::size_t) { f.setParams(p); });
}

Buf impulse(double seconds, double fs = 48000.0)
{
    Buf x(std::size_t(seconds * fs), 0.0f);
    x[0] = 1.0f;
    return x;
}

Buf sine(double f, double seconds, double fs = 48000.0, double amp = 0.5)
{
    Buf x(std::size_t(seconds * fs));
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = float(amp * std::min(1.0, double(i) / (0.1 * fs)) * std::sin(2.0 * kPi * f * double(i) / fs));
    return x;
}

// T60 from the Schroeder integral of a band, fitted from -5 to -35 dB.
double t60(const Stereo& ir, double fs, double f)
{
    const Buf l = filter(ir.l, fs, f, 0), r = filter(ir.r, fs, f, 0);
    std::vector<double> e(l.size());
    double acc = 0.0;
    for (std::size_t i = l.size(); i-- > 0;) e[i] = acc += double(l[i]) * l[i] + double(r[i]) * r[i];
    double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
    for (std::size_t i = 0; i < e.size(); ++i) {
        const double y = 10.0 * std::log10(e[i] / e[0] + 1e-30), x = double(i) / fs;
        if (y > -5.0 || y < -35.0) continue;
        sx += x; sy += y; sxx += x * x; sxy += x * y; n += 1;
    }
    return -60.0 * (n * sxx - sx * sx) / (n * sxy - sx * sy);
}

// Normalised echo density (Abel & Huang 2006): 1 for Gaussian noise. 20 ms window from `at`.
double echoDensity(const Buf& x, double fs, double at)
{
    const std::size_t from = std::size_t(at * fs), n = std::size_t(0.02 * fs);
    const double sd = rms(x, from, from + n);
    double count = 0;
    for (std::size_t i = from; i < from + n; ++i) count += std::abs(x[i]) > sd ? 1 : 0;
    return count / double(n) / 0.3173;
}

double correlation(const Stereo& s, std::size_t from, std::size_t to)
{
    double c = 0.0;
    for (std::size_t i = from; i < to; ++i) c += double(s.l[i]) * s.r[i];
    return c / double(to - from) / (rms(s.l, from, to) * rms(s.r, from, to) + 1e-30);
}

// Highest spectral line above its 1/3-octave neighbourhood, 300 Hz to 5 kHz, decay removed.
double spectralPeakDb(const Buf& x, double fs, double from, double t)
{
    const std::size_t n = 65536, start = std::size_t(from * fs);
    Buf y(n);
    for (std::size_t i = 0; i < n; ++i) y[i] = float(x[start + i] * std::pow(10.0, 3.0 * double(i) / (t * fs)));
    const auto p = powerSpectrum(y, 0, n);
    double worst = 0.0;
    for (double f = 300.0; f < 5000.0; f *= 1.26) {
        const std::size_t a = std::size_t(f * double(n) / fs), b = std::size_t(f * 1.26 * double(n) / fs);
        double mean = 0.0, top = 0.0;
        for (std::size_t k = a; k < b; ++k) { mean += p[k]; top = std::max(top, p[k]); }
        worst = std::max(worst, 10.0 * std::log10(top * double(b - a) / mean));
    }
    return worst;
}

// Largest distance, in dB, between the 20 ms levels up to 500 ms and a straight decay.
double envelopeDeviationDb(const Stereo& ir, double fs, double from)
{
    std::vector<double> t, y;
    for (double at = from; at < 0.5; at += 0.01) {
        t.push_back(at);
        y.push_back(db(rms(ir, std::size_t(at * fs), std::size_t((at + 0.02) * fs))));
    }
    double st = 0, sy = 0, stt = 0, sty = 0, worst = 0;
    const double n = double(t.size());
    for (std::size_t i = 0; i < t.size(); ++i) { st += t[i]; sy += y[i]; stt += t[i] * t[i]; sty += t[i] * y[i]; }
    const double slope = (n * sty - st * sy) / (n * stt - st * st), base = (sy - slope * st) / n;
    for (std::size_t i = 0; i < t.size(); ++i) worst = std::max(worst, std::abs(y[i] - base - slope * t[i]));
    return worst;
}

const char* const kTypes[] = { "plate", "hall", "room" };

// A click is broadband: a 237 Hz tone (never at a zero crossing when a value jumps) must leave nothing above 6 kHz around a jump.
template <typename Fx>
void expectNoClick(const ParamValues& a, const ParamValues& b, const std::string& what)
{
    const double fs = 48000.0;
    const Buf in = sine(237.0, 3.0, fs);
    Fx fx;
    fx.prepare(fs, 512);
    fx.setParams(a);
    fx.reset();
    const Stereo s = run(fx, in, {}, 64, [&](Fx& f, std::size_t i) {
        f.setParams(i < 72000 ? a : i < 96000 ? b : a);
    });
    for (const Buf* c : { &s.l, &s.r }) {
        const double residual = peak(filter(*c, fs, 6000.0, 1), 48000);
        EXPECT_LT(db(residual / 0.5), -45.0) << what;
    }
}

template <typename Fx>
void expectRobust()
{
    const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) {
        Fx fx;
        fx.prepare(fs, 512);
        fx.setParams(wetParams());
        EXPECT_EQ(fx.latencySamples(), 0);
        const Stereo quiet = run(fx, Buf(20000, 0.0f), Buf(20000, 0.0f), 512, [](Fx&, std::size_t) {});
        EXPECT_LT(peak(quiet.l) + peak(quiet.r), 1e-6);

        std::mt19937 rng(3);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f), unit(0.0f, 1.0f);
        Buf in(std::size_t(fs * 1.5));
        for (auto& v : in) v = u(rng);
        in[1000] = nan; in[2000] = inf; in[2001] = -inf; in[3000] = 1e30f;
        // Every parameter jumps at random on every block.
        const Stereo s = run(fx, in, in, 333, [&](Fx& f, std::size_t) {
            ParamValues p = defaultValues();
            for (const auto& i : kParams) p = p.with(i.id, i.min + (i.max - i.min) * unit(rng));
            f.setParams(p);
        });
        for (std::size_t i = 0; i < in.size(); ++i)
            ASSERT_TRUE(std::isfinite(s.l[i]) && std::isfinite(s.r[i])) << fs << " @" << i;
        EXPECT_LT(peak(s.l, 20000), 60.0);
        fx.reset();
        const Stereo after = run(fx, Buf(20000, 0.0f), {}, 512, [](Fx&, std::size_t) {});
        EXPECT_LT(peak(after.l) + peak(after.r), 1e-6) << "reset must clear every tail";
    }
}

template <typename Fx>
void expectBlockSizeInvariant(const ParamValues& p)
{
    Buf in = pinkPeriod(48000.0, 1u << 15);
    const Stereo ref = render<Fx>(p, in, 48000.0, 512, in);
    for (int block : { 1, 17 }) {
        const Stereo s = render<Fx>(p, in, 48000.0, block, in);
        for (std::size_t i = 0; i < in.size(); ++i)
            ASSERT_NEAR(s.l[i] + 2.0f * s.r[i], ref.l[i] + 2.0f * ref.r[i], 1e-6) << block << " @" << i;
    }
}

// How far the gain has dropped, in dB, `ms` after the key starts (then stops at 1 s).
template <typename Fx>
std::vector<double> duckCurve(const ParamValues& p, ParamId amount, const std::vector<double>& ms)
{
    const Buf in = sine(1000.0, 3.0);
    Buf key(in.size(), 0.0f);
    for (std::size_t i = 72000; i < 96000; ++i) key[i] = float(0.5 * std::sin(2.0 * kPi * 200.0 * double(i) / 48000.0));
    const Stereo ducked = render<Fx>(p.with(amount, 100), in, 48000.0, 64, key), open = render<Fx>(p, in, 48000.0, 64);
    std::vector<double> out;
    for (double t : ms) {
        const std::size_t c = 72000 + std::size_t(t * 48.0);
        out.push_back(db(rms(ducked, c - 24, c + 24) / rms(open, c - 24, c + 24)));
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------- Doubler

TEST(Doubler, DryCentreIsUntouchedAndHasNoLatency)
{
    const Buf in = pinkPeriod(48000.0, 1u << 16);
    const Stereo s = render<Doubler>(wetParams().with(P::doublerAmount, 100).with(P::doublerWidth, 100), in);
    for (std::size_t i = 0; i < 800; ++i) ASSERT_FLOAT_EQ(s.l[i], in[i]); // first voice comes at 17 ms
    const Stereo off = render<Doubler>(wetParams().with(P::doublerOn, 0), in);
    for (std::size_t i = 0; i < in.size(); ++i) ASSERT_EQ(off.l[i], in[i]);
}

TEST(Doubler, VoiceTimesLevelAndHighPass)
{
    const auto p = wetParams().with(P::doublerAmount, 100).with(P::doublerWidth, 100);
    const Stereo s = render<Doubler>(p, impulse(0.1));
    const auto arrival = [](const Buf& x) {
        std::size_t best = 100;
        for (std::size_t i = 100; i < x.size(); ++i) if (std::abs(x[i]) > std::abs(x[best])) best = i;
        return double(best) / 48.0;
    };
    EXPECT_NEAR(arrival(s.l), 17.0, 0.3);
    EXPECT_NEAR(arrival(s.r), 26.0, 0.3);
    for (double f : { 60.0, 2000.0 }) {
        const Buf in = sine(f, 2.0);
        const Stereo t = render<Doubler>(p, in);
        Buf voice(in.size());
        for (std::size_t i = 0; i < in.size(); ++i) voice[i] = t.l[i] - in[i];
        const double level = db(rms(voice, 48000) / rms(in, 48000));
        if (f > 1000.0) EXPECT_NEAR(level, -6.0, 0.5);
        else EXPECT_LT(level, -22.0);
    }
}

TEST(Doubler, DetuneIsSevenCentsWithSlowDrift)
{
    const Buf in = sine(1000.0, 12.0);
    const Stereo s = render<Doubler>(wetParams().with(P::doublerAmount, 100).with(P::doublerWidth, 100), in);
    for (int side = 0; side < 2; ++side) {
        // Phase slope of the voice against 1 kHz in 50 ms frames gives the instantaneous cents.
        const Buf& out = side == 0 ? s.l : s.r;
        std::vector<double> cents;
        double last = 0.0;
        for (std::size_t frame = 48000; frame + 2400 < in.size(); frame += 2400) {
            std::complex<double> z = 0.0;
            for (std::size_t i = frame; i < frame + 2400; ++i)
                z += double(out[i] - in[i]) * std::polar(1.0, -2.0 * kPi * 1000.0 * double(i) / 48000.0);
            const double ph = std::arg(z), d = std::remainder(ph - last, 2.0 * kPi);
            last = ph;
            if (frame > 48000) cents.push_back(1200.0 * std::log2(1.0 + d / (2.0 * kPi * 0.05) / 1000.0));
        }
        std::sort(cents.begin(), cents.end());
        const double median = cents[cents.size() / 2], sign = side == 0 ? -1.0 : 1.0;
        EXPECT_NEAR(median, sign * 7.0, 1.0);
        EXPECT_LT(cents[cents.size() * 9 / 10] - cents[cents.size() / 10], 4.2);
        EXPECT_GT(cents[cents.size() * 9 / 10] - cents[cents.size() / 10], 0.5);
    }
}

TEST(Doubler, MonoSumRippleAtThirtyPercent)
{
    for (float width : { 0.0f, 80.0f, 100.0f })
        for (double f = 90.0; f < 12000.0; f *= 1.37) {
            const Buf in = sine(f, 3.0);
            Stereo s = render<Doubler>(wetParams().with(P::doublerAmount, 30).with(P::doublerWidth, width), in);
            for (std::size_t i = 0; i < in.size(); ++i) s.l[i] = 0.5f * (s.l[i] + s.r[i]);
            for (std::size_t i = 24000; i + 2400 < in.size(); i += 2400)
                ASSERT_LT(std::abs(db(rms(s.l, i, i + 2400) / rms(in, i, i + 2400))), 1.5) << f << " w" << width;
        }
}

TEST(Doubler, WidthPansTheVoices)
{
    const Buf in = pinkPeriod(48000.0, 1u << 16);
    const auto p = wetParams().with(P::doublerAmount, 100);
    const Stereo narrow = render<Doubler>(p.with(P::doublerWidth, 0), in);
    for (std::size_t i = 0; i < in.size(); ++i) ASSERT_FLOAT_EQ(narrow.l[i], narrow.r[i]);
    Stereo wide = render<Doubler>(p.with(P::doublerWidth, 100), in);
    for (std::size_t i = 0; i < in.size(); ++i) { wide.l[i] -= in[i]; wide.r[i] -= in[i]; }
    EXPECT_LT(std::abs(correlation(wide, 4800, in.size())), 0.3);
}

TEST(Doubler, RobustAndClickFree)
{
    expectRobust<Doubler>();
    expectBlockSizeInvariant<Doubler>(wetParams());
    const auto p = wetParams().with(P::doublerAmount, 100);
    expectNoClick<Doubler>(p, p.with(P::doublerAmount, 0), "amount");
    expectNoClick<Doubler>(p, p.with(P::doublerWidth, 0), "width");
    expectNoClick<Doubler>(p, p.with(P::doublerOn, 0), "on");
}

// ---------------------------------------------------------------- Delay

TEST(Delay, SyncedAndFreeTimes)
{
    const auto firstEcho = [](Delay& d, const ParamValues& p) {
        d.setParams(p);
        d.reset();
        const Stereo s = run(d, impulse(4.5), {}, 512, [](Delay&, std::size_t) {});
        for (std::size_t i = 0; i < s.l.size(); ++i) if (std::abs(s.l[i]) > 0.02) return double(i) / 48.0;
        return -1.0;
    };
    Delay d;
    d.prepare(48000.0, 512);
    const auto p = wetParams().with(P::delayTone, 100);
    EXPECT_NEAR(firstEcho(d, p), 500.0, 0.2); // quarter note at the default 120 bpm
    d.setTempo(100.0);
    EXPECT_NEAR(firstEcho(d, p.with(P::delayNote, 3)), 450.0, 0.2);
    EXPECT_NEAR(firstEcho(d, p.with(P::delayNote, 4)), 400.0, 0.2);
    d.setTempo(0.0);
    EXPECT_NEAR(firstEcho(d, p), 500.0, 0.2);
    d.setTempo(std::numeric_limits<double>::quiet_NaN());
    EXPECT_NEAR(firstEcho(d, p), 500.0, 0.2);
    d.setTempo(20.0); // a half note is 6 s: folded by an octave so that it stays in time
    EXPECT_NEAR(firstEcho(d, p.with(P::delayNote, 7)), 3000.0, 0.2);
    EXPECT_NEAR(firstEcho(d, p.with(P::delaySync, 0).with(P::delayTime, 123)), 123.0, 0.2);
}

TEST(Delay, PingPongAlternatesSides)
{
    const auto p = wetParams().with(P::delaySync, 0).with(P::delayTime, 200).with(P::delayFeedback, 80);
    const Stereo s = render<Delay>(p.with(P::delayPingPong, 100), impulse(1.0));
    const auto side = [&](int echo) {
        const std::size_t a = std::size_t(9600 * echo), b = a + 4000;
        return db(rms(s.l, a, b) / (rms(s.r, a, b) + 1e-12));
    };
    EXPECT_GT(side(1), 40.0);
    EXPECT_LT(side(2), -40.0);
    EXPECT_GT(side(3), 40.0);
    const Stereo c = render<Delay>(p.with(P::delayPingPong, 0), impulse(1.0));
    for (std::size_t i = 0; i < c.l.size(); ++i) ASSERT_NEAR(c.l[i], c.r[i], 1e-7);
}

TEST(Delay, WetLevelMatchesInput)
{
    for (double fs : { 44100.0, 48000.0, 96000.0 }) {
        Buf in = pinkPeriod(fs);
        const std::size_t period = in.size();
        in.insert(in.end(), in.begin(), in.begin() + long(period));
        in.insert(in.end(), in.begin(), in.begin() + long(period));
        for (float fb : { 0.0f, 28.0f, 90.0f })
            for (float tone : { 0.0f, 45.0f, 100.0f })
                for (float ms : { 20.0f, 350.0f }) {
                    const auto p = wetParams().with(P::delaySync, 0).with(P::delayTime, ms).with(P::delayFeedback, fb);
                    const Stereo s = render<Delay>(p.with(P::delayTone, tone), in, fs);
                    EXPECT_NEAR(db(rms(s, 2 * period) / 0.1), 0.0, 1.5) << fs << " fb" << fb << " tone" << tone << " ms" << ms;
                }
    }
}

TEST(Delay, MaximumFeedbackDecays)
{
    Buf in(48000 * 30, 0.0f);
    for (std::size_t i = 0; i < 48000 * 10; ++i) in[i] = float(std::sin(2.0 * kPi * 1000.0 * double(i) / 48000.0));
    const auto p = wetParams().with(P::delaySync, 0).with(P::delayTime, 100).with(P::delayFeedback, 90).with(P::delayTone, 100);
    const Stereo s = render<Delay>(p, in);
    EXPECT_LT(peak(s.l), 10.0);
    EXPECT_LT(db(peak(s.l, 48000 * 25) / peak(s.l)), -90.0);
}

TEST(Delay, DuckingDepthAndTiming)
{
    const auto p = wetParams().with(P::delaySync, 0).with(P::delayTime, 100).with(P::delayFeedback, 0);
    const auto g = duckCurve<Delay>(p, P::delayDuck, { -10, 15, 100, 490, 740, 1000 });
    EXPECT_NEAR(g[0], 0.0, 0.1);
    EXPECT_NEAR(g[1], -12.0 * 0.63, 2.0);
    EXPECT_NEAR(g[2], -12.0, 0.5);
    EXPECT_NEAR(g[3], -12.0, 0.5);
    EXPECT_NEAR(g[4], -12.0 * 0.45, 2.0); // 240 ms after the key: a hold that bridges consonants, then the release
    EXPECT_NEAR(g[5], 0.0, 0.8);
}

TEST(Delay, RobustAndClickFree)
{
    expectRobust<Delay>();
    expectBlockSizeInvariant<Delay>(wetParams().with(P::delaySync, 0).with(P::delayTime, 61).with(P::delayDuck, 50));
    const auto p = wetParams().with(P::delaySync, 0).with(P::delayFeedback, 60);
    expectNoClick<Delay>(p, p.with(P::delayTime, 90), "time");
    expectNoClick<Delay>(p, p.with(P::delayFeedback, 0), "feedback");
    expectNoClick<Delay>(p, p.with(P::delayTone, 0), "tone");
    expectNoClick<Delay>(p, p.with(P::delayPingPong, 100), "ping-pong");
    expectNoClick<Delay>(p, p.with(P::delayOn, 0), "on");
}

// ---------------------------------------------------------------- Reverb

TEST(Reverb, DecayTimeAtOneAndEightKilohertz)
{
    for (int type = 0; type < 3; ++type)
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (double decay : { 0.2, 0.3, 0.4, 0.5, 0.7, 1.0, 1.6, 4.0, 10.0 }) {
                if (fs != 48000.0 && decay != 1.6) continue;
                const Stereo ir = render<Reverb>(reverbParams(type, decay).with(P::reverbTone, 100),
                                                 impulse(1.4 * decay + 0.4, fs), fs);
                const double mid = t60(ir, fs, 1000.0), high = t60(ir, fs, 8000.0);
                EXPECT_NEAR(mid / decay, 1.0, 0.1) << kTypes[type] << " " << decay << " s at " << fs;
                EXPECT_NEAR(high / decay, 0.5, 0.125) << kTypes[type] << " " << decay << " s at " << fs;
            }
}

TEST(Reverb, WetLevelMatchesInputForEveryTypeAndDecay)
{
    const auto check = [](const ParamValues& p, double fs, const std::string& what) {
        Buf in = pinkPeriod(fs);
        const std::size_t period = in.size();
        const int warm = 1 + int(p.get(P::reverbDecay) * fs / double(period));
        const Buf one = in;
        for (int i = 0; i < warm; ++i) in.insert(in.end(), one.begin(), one.end());
        const Stereo s = render<Reverb>(p, in, fs);
        EXPECT_NEAR(db(rms(s, std::size_t(warm) * period) / 0.1), 0.0, 1.5) << what;
    };
    for (int type = 0; type < 3; ++type) {
        for (float decay : { 0.2f, 0.5f, 1.0f, 1.6f, 3.0f, 6.0f, 10.0f })
            check(reverbParams(type, decay), 48000.0, std::string(kTypes[type]) + " " + std::to_string(decay));
        for (float tone : { 0.0f, 100.0f })
            check(reverbParams(type, 1.6).with(P::reverbTone, tone), 48000.0, std::string(kTypes[type]) + " tone");
        for (double fs : { 44100.0, 96000.0 })
            check(reverbParams(type, 1.6), fs, std::string(kTypes[type]) + " at " + std::to_string(fs));
    }
}

TEST(Reverb, EchoDensityReachesNoise)
{
    // Time by which the response must be as dense as Gaussian noise and stay there.
    const double byMs[] = { 40.0, 120.0, 60.0 };
    for (int type = 0; type < 3; ++type) {
        const Stereo ir = render<Reverb>(reverbParams(type, 1.6), impulse(1.5));
        for (double t = byMs[type]; t < 800.0; t += 20.0) {
            EXPECT_GT(echoDensity(ir.l, 48000.0, t * 1e-3), 0.8) << kTypes[type] << " L at " << t;
            EXPECT_GT(echoDensity(ir.r, 48000.0, t * 1e-3), 0.8) << kTypes[type] << " R at " << t;
        }
    }
}

TEST(Reverb, OnsetFitsTheType)
{
    const auto peakTime = [](const Stereo& ir) { // centre of the loudest 20 ms
        double best = 0.0, at = 0.0;
        for (std::size_t i = 0; i + 960 < 14400; i += 96)
            if (const double e = rms(ir, i, i + 960); e > best) { best = e; at = double(i + 480) / 48.0; }
        return at;
    };
    const Stereo plate = render<Reverb>(reverbParams(0, 2.5), impulse(1.0));
    const Stereo hall = render<Reverb>(reverbParams(1, 2.5), impulse(1.0));
    const Stereo room = render<Reverb>(reverbParams(2, 0.6), impulse(1.0));
    // A plate has a flat onset, so what counts is how soon it comes within 3 dB of its maximum.
    double loudest = 0.0;
    for (std::size_t i = 0; i < 14400; i += 96) loudest = std::max(loudest, rms(plate, i, i + 960));
    std::size_t speaks = 0;
    while (rms(plate, speaks, speaks + 960) < 0.708 * loudest) speaks += 48;
    EXPECT_LT(double(speaks) / 48.0, 12.0) << "plate must speak at once";
    EXPECT_GT(peakTime(hall), 50.0);
    EXPECT_LT(peakTime(room), 35.0);
    EXPECT_LT(db(peak(hall.l, 0, 850)), -90.0) << "hall reflections start at 20 ms";
    EXPECT_GT(rms(hall, 960, 1920), 0.1 * rms(hall, 2880, 4800));
    EXPECT_LT(db(peak(room.l, 0, 200)), -90.0) << "room reflections start at 5 ms";
    EXPECT_GT(rms(room, 240, 960), 0.1 * rms(room, 960, 1920));
}

TEST(Reverb, EnvelopeFallsWithoutHolesOrRepeats)
{
    for (int type = 0; type < 3; ++type)
        for (double decay : { 1.0, 1.6, 3.0 }) {
            const Stereo ir = render<Reverb>(reverbParams(type, decay), impulse(1.0));
            EXPECT_LT(envelopeDeviationDb(ir, 48000.0, type == 1 ? 0.09 : 0.04), 2.5) << kTypes[type] << " " << decay;
        }
}

TEST(Reverb, LateTailHasNoRingingAndIsDecorrelated)
{
    // White noise scores about 9.5 to 11 dB on this measure; a ringing mode stands well above it.
    for (int type = 0; type < 3; ++type)
        for (double decay : { 1.6, 3.0 }) {
            const Stereo ir = render<Reverb>(reverbParams(type, decay).with(P::reverbTone, 100), impulse(decay + 1.6));
            EXPECT_LT(spectralPeakDb(ir.l, 48000.0, 0.3 * decay, decay), 14.0) << kTypes[type] << " " << decay;
            const std::size_t a = 4800, b = std::size_t(48000 * 0.7 * decay);
            EXPECT_LT(std::abs(correlation(ir, a, b)), 0.15) << kTypes[type] << " " << decay;
            for (double f : { 400.0, 1000.0, 3000.0 }) {
                const Stereo band { filter(ir.l, 48000.0, f, 0), filter(ir.r, 48000.0, f, 0) };
                EXPECT_LT(std::abs(correlation(band, a, b)), 0.35) << kTypes[type] << " band " << f;
            }
        }
}

TEST(Reverb, ModulationDoesNotWobble)
{
    // A held 1 kHz tone keeps at least 95 % of its energy within 5 cents.
    for (int type = 0; type < 3; ++type) {
        const Stereo s = render<Reverb>(reverbParams(type, 2.5), sine(1000.0, 11.0));
        const std::size_t n = 262144;
        const auto p = powerSpectrum(s.l, s.l.size() - n, n);
        double near = 0.0, all = 0.0;
        for (std::size_t k = 0; k < p.size(); ++k) {
            const double f = double(k) * 48000.0 / double(n);
            all += p[k];
            if (std::abs(1200.0 * std::log2(std::max(f, 1.0) / 1000.0)) < 5.0) near += p[k];
        }
        EXPECT_GT(near / all, 0.95) << kTypes[type];
    }
}

TEST(Reverb, PreDelayAndDucking)
{
    const Stereo a = render<Reverb>(reverbParams(0, 1.6), impulse(1.0));
    const Stereo b = render<Reverb>(reverbParams(0, 1.6).with(P::reverbPreDelay, 100), impulse(1.0));
    EXPECT_LT(peak(b.l, 0, 4790), 1e-6);
    EXPECT_NEAR(rms(b, 4800, 9600) / rms(a, 0, 4800), 1.0, 0.1);
    const auto g = duckCurve<Reverb>(reverbParams(0, 0.4), P::reverbDuck, { -10, 100, 490, 720, 1000 });
    // 13 dB on the whole band; the presence dip adds about 1.6 dB at 1 kHz.
    EXPECT_NEAR(g[0], 0.0, 0.1);
    EXPECT_NEAR(g[1], -14.6, 0.7);
    EXPECT_NEAR(g[2], -14.6, 0.7);
    EXPECT_NEAR(g[3], -14.6 * 0.45, 2.5);
    EXPECT_NEAR(g[4], 0.0, 0.8);
}

TEST(Reverb, RobustAndClickFree)
{
    expectRobust<Reverb>();
    for (int type = 0; type < 3; ++type) {
        const auto p = reverbParams(type, 1.6);
        expectBlockSizeInvariant<Reverb>(p.with(P::reverbDuck, 50).with(P::reverbPreDelay, 20));
        const std::string t = std::string(kTypes[type]) + " ";
        expectNoClick<Reverb>(p, p.with(P::reverbType, float((type + 1) % 3)), t + "type");
        expectNoClick<Reverb>(p, p.with(P::reverbDecay, 0.2f), t + "short decay");
        expectNoClick<Reverb>(p, p.with(P::reverbDecay, 10), t + "long decay");
        expectNoClick<Reverb>(p, p.with(P::reverbTone, 0), t + "tone");
        expectNoClick<Reverb>(p, p.with(P::reverbPreDelay, 150), t + "pre-delay");
        expectNoClick<Reverb>(p, p.with(P::reverbOn, 0), t + "on");
    }
}
