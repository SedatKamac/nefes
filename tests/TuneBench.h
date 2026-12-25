// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Scores a tuned take against the intended melody. Everything is measured on the
// output audio, except the voicing errors, which come from the pitch meter. Test code only.
#pragma once

#include "PitchMeasure.h"
#include "SungTake.h"
#include "dsp/Tuner.h"

#include <cstdio>

namespace bench {

using Samples = std::vector<float>;

struct Tuned { Samples audio; std::vector<char> voiced; };      // voiced: per millisecond

inline Tuned tune(const sung::Take& take, const nefes::ParamValues& p, bool live = false, int range = 0)
{
    nefes::Tuner tuner;
    constexpr int block = 48;
    tuner.prepare(take.fs, block, live, range);
    tuner.setParams(p);
    tuner.reset();
    nefes::PitchDetector probe;             // only for the age of the meter
    probe.prepare(take.fs, 65, 1100, live ? 0 : 3);
    const auto latency = static_cast<std::size_t>(tuner.latencySamples());
    Samples x = take.audio;
    x.resize(x.size() + latency, 0.0f);
    Tuned out;
    out.voiced.assign(take.pitch.size(), 0);
    for (std::size_t i = 0; i + block <= x.size(); i += block) {
        tuner.process(x.data() + i, block);
        const double heard = (static_cast<double>(i + block) - probe.delay()) / take.fs * 1000;
        if (heard >= 0 && heard < static_cast<double>(out.voiced.size())) out.voiced[static_cast<std::size_t>(heard)] = tuner.detectedHz() > 0;
    }
    out.audio.assign(x.begin() + static_cast<long>(latency), x.end());
    return out;
}

// Quarter-rate copy for fast harmonic fits.
inline Samples decimate(const Samples& x, double fs, int factor)
{
    const int half = 24 * factor / 4;
    std::vector<double> h;
    double sum = 0;
    for (int i = -half; i <= half; ++i) {
        const double u = 2 * 5400.0 * i / fs, w = 0.5 + 0.5 * std::cos(voice::kPi * i / (half + 1.0));
        h.push_back(w * (i == 0 ? 1.0 : std::sin(voice::kPi * u) / (voice::kPi * u)));
        sum += h.back();
    }
    Samples out(x.size() / static_cast<std::size_t>(factor));
    for (std::size_t n = 0; n < out.size(); ++n) {
        double s = 0;
        for (int i = -half; i <= half; ++i) {
            const long k = static_cast<long>(n) * factor + i;
            if (k >= 0 && k < static_cast<long>(x.size())) s += h[static_cast<std::size_t>(i + half)] * x[static_cast<std::size_t>(k)];
        }
        out[n] = static_cast<float>(s / sum);
    }
    return out;
}

// Share of the power outside the harmonics of hz, in dB.
inline double noiseDb(const Samples& x, int start, int len, double hz, double fs)
{
    double power = 1e-12, weight = 0;
    for (int i = 0; i < len; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * voice::kPi * i / len), v = w * x[static_cast<std::size_t>(start + i)];
        power += v * v;
        weight += w * w;
    }
    const double tone = 0.5 * measure::combPower(x, start, len, hz, fs, 40);
    return 10 * std::log10(std::clamp(1 - tone * weight / power, 1e-6, 1.0));
}

// Loudest rise of the band above 6 kHz over the input within +-8 ms, as a list per 2 ms.
inline std::vector<double> bursts(const Samples& x, const Samples& y, double fs)
{
    const auto levels = [fs](const Samples& s) {
        const auto cell = static_cast<std::size_t>(fs * 0.002);
        std::vector<double> out;
        double low = 0, low2 = 0, sum = 0;
        const double a = 1 - std::exp(-2 * voice::kPi * 6000 / fs);
        for (std::size_t i = 0; i < s.size(); ++i) {
            low += a * (s[i] - low);
            const double high = s[i] - low;
            low2 += a * (high - low2);
            sum += (high - low2) * (high - low2);
            if ((i + 1) % cell == 0) { out.push_back(std::sqrt(sum / static_cast<double>(cell))); sum = 0; }
        }
        return out;
    };
    const auto a = levels(x), b = levels(y);
    std::vector<double> out;
    for (std::size_t i = 4; i + 4 < std::min(a.size(), b.size()); ++i) {
        double around = 1e-4;       // -80 dBFS: quieter is inaudible
        for (std::size_t k = i - 4; k <= i + 4; ++k) around = std::max(around, a[k]);
        out.push_back(20 * std::log10(b[i] / around + 1e-9));
    }
    return out;
}

struct Score {
    int at100 = 0, at200 = 0, at300 = 0, of100 = 0, of200 = 0, of300 = 0;   // notes within 15 cents
    int frames = 0, wrongNote = 0, off = 0;     // voiced 10 ms steps from 80 ms after each onset
    int notes = 0, flips = 0;                   // extra changes of the audible note
    std::vector<double> arrival;                // seconds from the onset until the note is right for 40 ms
    std::vector<double> addedNoise;             // dB, output minus input
    int clicks = 0;                             // 2 ms cells 6 dB above anything in the input nearby
    double seconds = 0, untouchedError = 0, untouchedPower = 1e-20;
    int missed = 0, voicedFrames = 0, falseVoiced = 0, quietFrames = 0;

    void add(const Score& s)
    {
        at100 += s.at100; at200 += s.at200; at300 += s.at300; of100 += s.of100; of200 += s.of200; of300 += s.of300;
        frames += s.frames; wrongNote += s.wrongNote; off += s.off; notes += s.notes; flips += s.flips;
        arrival.insert(arrival.end(), s.arrival.begin(), s.arrival.end());
        addedNoise.insert(addedNoise.end(), s.addedNoise.begin(), s.addedNoise.end());
        clicks += s.clicks; seconds += s.seconds; untouchedError += s.untouchedError; untouchedPower += s.untouchedPower;
        missed += s.missed; voicedFrames += s.voicedFrames; falseVoiced += s.falseVoiced; quietFrames += s.quietFrames;
    }
};

inline double share(int a, int b) { return 100.0 * a / std::max(1, b); }

inline void printHeader()
{
    std::printf("%-26s %5s %5s %5s | %6s %6s %5s | %6s %6s | %6s %6s %6s | %6s | %5s %5s\n", "voice", "@100", "@200", "@300", "wrong%", "off%",
                "flips", "arr50", "arr90", "noi50", "noi90", "clk/s", "quiet", "miss%", "fals%");
}

inline void print(const std::string& name, const Score& s)
{
    std::printf("%-26s %5.1f %5.1f %5.1f | %6.2f %6.2f %5.2f | %6.0f %6.0f | %6.2f %6.2f %6.2f | %6.1f | %5.2f %5.2f\n", name.c_str(),
                share(s.at100, s.of100), share(s.at200, s.of200), share(s.at300, s.of300), share(s.wrongNote, s.frames), share(s.off, s.frames),
                static_cast<double>(s.flips) / std::max(1, s.notes), 1000 * measure::percentile(s.arrival, 0.5), 1000 * measure::percentile(s.arrival, 0.9),
                measure::percentile(s.addedNoise, 0.5), measure::percentile(s.addedNoise, 0.9), s.clicks / s.seconds,
                10 * std::log10(s.untouchedError / s.untouchedPower + 1e-12), share(s.missed, s.voicedFrames), share(s.falseVoiced, s.quietFrames));
    std::fflush(stdout);
}

// Only meaningful for hard tuning (0 ms), where the output must sit on the intended note.
inline Score score(const sung::Take& take, const Tuned& tuned)
{
    Score s;
    const int factor = std::max(1, static_cast<int>(std::lround(take.fs / 12000)));
    const double fs = take.fs / factor;
    const auto x = decimate(take.audio, take.fs, factor), y = decimate(tuned.audio, take.fs, factor);
    const int len = static_cast<int>(0.04 * fs);
    s.seconds = static_cast<double>(take.audio.size()) / take.fs;
    for (const auto& n : take.notes) {
        ++s.notes;
        double arrived = -1, last = 0, wanted = n.midi;
        int steady = 0;
        const auto hold = std::min(0.04, 0.4 * (n.end - n.start));
        for (double age = 0.02; n.start + age < n.end - 0.02; age += 0.01) {
            const auto k = static_cast<std::size_t>((n.start + age) * 1000 + 0.5);
            if (k < 20 || k + 20 >= take.voiced.size() || !take.voiced[k - 18] || !take.voiced[k + 18]) continue;
            const int centre = static_cast<int>((n.start + age) * fs);
            if (take.want[k - 20] != take.want[k + 20]) continue;       // between two notes, both are right
            if (take.want[k] != wanted) { last = 0; wanted = take.want[k]; }
            const double want = sung::midiHz(wanted);
            const double hz = measure::pitchNear(y, centre, 0.04, want, fs, 260);
            const double error = measure::cents(hz, want);
            const bool right = std::abs(error) < 15;
            const auto step = static_cast<int>(std::lround(age * 100));
            if (step == 10) { ++s.of100; s.at100 += right; }
            if (step == 20) { ++s.of200; s.at200 += right; }
            if (step == 30) { ++s.of300; s.at300 += right; }
            if (age >= 0.08) { ++s.frames; s.wrongNote += std::abs(error) > 50; s.off += !right; }
            steady = right ? steady + 1 : 0;
            if (arrived < 0 && steady * 0.01 >= hold) arrived = age - steady * 0.01 + 0.01;
            const double semitone = std::round(error / 100);
            if (std::abs(error - 100 * semitone) < 15) {
                if (age > 0.04 && last != semitone) ++s.flips;
                last = semitone;
            }
            double low = 1e9, high = -1e9;
            for (std::size_t i = k - 20; i <= k + 20; ++i) { low = std::min(low, take.pitch[i]); high = std::max(high, take.pitch[i]); }
            if (high - low < 0.12 && std::abs(error - 100 * semitone) < 15 && step % 2 == 0) {
                const double own = measure::pitchNear(x, centre, 0.04, sung::midiHz(take.pitch[k]), fs, 40);
                s.addedNoise.push_back(noiseDb(y, centre - len / 2, len, hz, fs) - noiseDb(x, centre - len / 2, len, own, fs));
            }
        }
        if (n.end - n.start > 0.12) s.arrival.push_back(arrived < 0 ? n.end - n.start : arrived);
    }
    for (double db : bursts(take.audio, tuned.audio, take.fs)) s.clicks += db > 6;
    for (std::size_t k = 0; k + 1 < take.pitch.size(); ++k) {
        if (take.voiced[k]) { ++s.voicedFrames; s.missed += !tuned.voiced[k]; }
        if (!take.quiet[k]) continue;
        ++s.quietFrames;
        s.falseVoiced += tuned.voiced[k];
        for (auto i = static_cast<std::size_t>(static_cast<double>(k) * take.fs / 1000); i < static_cast<std::size_t>(static_cast<double>(k + 1) * take.fs / 1000) && i < take.audio.size(); ++i) {
            s.untouchedError += std::pow(static_cast<double>(tuned.audio[i]) - take.audio[i], 2);
            s.untouchedPower += std::pow(static_cast<double>(take.audio[i]), 2);
        }
    }
    return s;
}

// One voice over several keys and seeds. With `scaleSet` the tuner knows the song's scale.
inline Score rate(const sung::Character& voice, bool scaleSet, unsigned firstSeed, int takes, bool live = false, double seconds = 10)
{
    Score total;
    for (unsigned seed = firstSeed; seed < firstSeed + static_cast<unsigned>(takes); ++seed) {
        const int key = static_cast<int>(seed * 5 % 12);
        const bool minor = seed % 2;
        const auto line = sung::melody(key, minor ? sung::minorSteps() : sung::majorSteps(), voice.low, voice.high, 64, seed);
        const double fs = seed % 3 == 2 ? 44100 : 48000;
        const auto take = sung::sing(voice, line, seconds, seed, fs);
        auto p = nefes::defaultValues().with(nefes::P::tuneOn, 1).with(nefes::P::tuneSpeed, 0).with(nefes::P::tuneHumanize, 0);
        if (scaleSet) p = p.with(nefes::P::tuneKey, static_cast<float>(key)).with(nefes::P::tuneScale, minor ? 2.0f : 1.0f);
        total.add(score(take, tune(take, p, live)));
    }
    return total;
}

} // namespace bench
