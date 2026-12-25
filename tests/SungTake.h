// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Whole sung phrases with a known intended note at every moment: melodies in a key,
// sung off pitch, with scoops, slides, vibrato, trills, consonants, breath, vocal fry
// and room noise. Ground truth for the tuner benchmark and the key finder. Test code only.
#pragma once

#include "SyntheticVoice.h"

#include <initializer_list>
#include <string>

namespace sung {

struct Character {
    std::string name = "plain";
    double low = 50, high = 67;                 // MIDI range of the melody
    double shortest = 0.25, longest = 0.8;      // note lengths, seconds
    double offTune = 0.18;                      // standard deviation of each note, semitones
    double legato = 0.4;                        // share of notes joined to the one before
    double slide = 0.07;                        // seconds from note to note when joined
    double scoop = 1.2, scoopTime = 0.035;      // largest start error in semitones, and its decay
    double vibrato = 0.3, vibratoRate = 5.5;    // semitones either side, Hz
    double jitter = 0.006, shimmer = 0.04, breath = 0.03;
    double consonants = 0.7;                    // share of detached notes that start with one
    double fry = 0.0;                           // share of phrase ends that break into fry
    double trills = 0.0;                        // share of long notes sung as a trill
    double noiseDb = -200;                      // room noise relative to the voice
    double echoDb = -200;                       // early reflections of a small room
    double glideAway = 0.0;                     // semitones of steady movement in a note: speech
    bool melodic = true;                        // false: pitches are free, as in speech
};

struct Note { double start, end, midi, centre; bool joined, fry; };

struct Take {
    double fs = 48000;
    std::vector<float> audio;
    std::vector<Note> notes;
    // One entry per millisecond.
    std::vector<double> pitch;                  // sung MIDI pitch
    std::vector<double> want;                   // intended note
    std::vector<char> voiced, quiet;            // clearly voiced; clearly unvoiced
};

inline double midiHz(double note) { return 440.0 * std::exp2((note - 69) / 12); }

inline const std::vector<int>& majorSteps() { static const std::vector<int> v {0, 2, 4, 5, 7, 9, 11}; return v; }
inline const std::vector<int>& minorSteps() { static const std::vector<int> v {0, 2, 3, 5, 7, 8, 10}; return v; }
inline const std::vector<int>& chromaticSteps() { static const std::vector<int> v {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}; return v; }

// A random walk over the scale that leans on the tonic triad and comes home at phrase ends.
inline std::vector<double> melody(int key, const std::vector<int>& steps, double low, double high, int count, unsigned seed)
{
    std::mt19937 rng(seed * 7919 + 13);
    std::vector<double> ladder;
    for (int n = static_cast<int>(low); n <= static_cast<int>(high); ++n)
        for (int s : steps) if ((n - key - s) % 12 == 0) ladder.push_back(n);
    const auto degree = [&](double n) { return ((static_cast<int>(n) - key) % 12 + 12) % 12; };
    const auto stable = [&](double n) { const int d = degree(n); return d == 0 || d == 7 || d == 3 || d == 4; };
    std::uniform_real_distribution<double> u(0, 1);
    const int last = static_cast<int>(ladder.size()) - 1;
    int at = last / 2;
    std::vector<double> out;
    for (int i = 0; i < count; ++i) {
        const double r = u(rng);
        const int size = r < 0.15 ? 0 : r < 0.65 ? 1 : r < 0.85 ? 2 : r < 0.95 ? 3 : 4;
        int next = std::clamp(at + (u(rng) < 0.5 ? -size : size), 0, last);
        const bool phraseEnd = i % 8 == 7;
        if (steps.size() == 7 && (phraseEnd || u(rng) < 0.35))      // pull towards a chord note
            for (int k = 0; k <= last; ++k) {
                const int a = std::clamp(next + (k % 2 ? (k + 1) / 2 : -k / 2), 0, last);
                if (phraseEnd ? degree(ladder[static_cast<std::size_t>(a)]) == 0 : stable(ladder[static_cast<std::size_t>(a)])) { next = a; break; }
            }
        at = next;
        out.push_back(ladder[static_cast<std::size_t>(at)]);
    }
    return out;
}

// Sings `line` until `seconds` are full; repeats it if needed. Without `render` only the
// ground truth is made, which is thousands of times faster.
inline Take sing(const Character& c, const std::vector<double>& line, double seconds, unsigned seed, double fs = 48000, double detune = 0, bool render = true)
{
    std::mt19937 rng(seed * 104729 + 7);
    std::uniform_real_distribution<double> u(0, 1);
    std::normal_distribution<double> gauss;
    Take take;
    take.fs = fs;
    const auto size = static_cast<std::size_t>(seconds * 1000) + 1;
    take.pitch.assign(size, line[0]);
    take.want.assign(size, line[0]);
    take.voiced.assign(size, 0);
    take.quiet.assign(size, 1);
    std::vector<double> gain(size, 0.0), hissing(size, 0.0), rough(size, 1.0);
    std::vector<int> vowels(size, 0);
    const auto ms = [&](double t) { return std::min(size - 1, static_cast<std::size_t>(std::max(0.0, t * 1000))); };

    double t = 0.15, before = line[0];
    for (std::size_t i = 0; t < seconds - 0.3; ++i) {
        const double midi = line[i % line.size()];
        const double length = c.shortest + (c.longest - c.shortest) * u(rng) * u(rng) * 1.6;
        const bool joined = i > 0 && take.notes.back().fry == false && u(rng) < c.legato;
        const double off = c.melodic ? std::clamp(c.offTune * gauss(rng), -0.42, 0.42) : u(rng) - 0.5;
        if (!joined) {
            const double pause = 0.03 + 0.09 * u(rng) + (i % 8 == 0 ? 0.25 : 0.0);
            if (u(rng) < c.consonants) {
                const bool plosive = u(rng) < 0.4;
                const double from = t + pause * (plosive ? 0.6 : 0.1);
                for (auto k = ms(from); k < ms(plosive ? from + 0.012 : t + pause + 0.01); ++k) hissing[k] = plosive ? 2.0 : 1.0;
            }
            t += pause;
        }
        Note n {t, std::min(t + length, seconds - 0.05), midi, midi + off + detune, joined, false};
        n.fry = u(rng) < c.fry && n.end - n.start > 0.3;
        const double start = joined ? 0.0 : (u(rng) < 0.7 ? -1 : 1) * c.scoop * u(rng);
        const double depth = c.vibrato * (0.6 + 0.8 * u(rng)), rate = c.vibratoRate * (0.9 + 0.2 * u(rng)), away = c.glideAway * (2 * u(rng) - 1);
        // A trill needs a neighbour from the melody, so that both of its notes are in the scale.
        double upper = 0;
        for (double other : line) if (other - midi > 0.5 && other - midi < 2.5 && (upper == 0 || other - midi < upper)) upper = other - midi;
        const bool trill = u(rng) < c.trills && length > 0.4 && upper > 0;
        const int vowel = static_cast<int>(3 * u(rng));
        double drift = 0;
        for (auto k = ms(n.start - (joined ? 0.5 * c.slide : 0.0)); k < ms(n.end); ++k) {
            const double age = static_cast<double>(k) * 0.001 - n.start, left = n.end - static_cast<double>(k) * 0.001;
            const double span = std::max(0.1, n.end - n.start);
            drift += 0.002 * (gauss(rng) * 0.6 - drift);
            double p = n.centre + drift + away * (age / span - 0.5) + start * std::exp(-age / c.scoopTime);
            if (length > 0.35 && age > 0.18) p += depth * std::min(1.0, (age - 0.18) / 0.15) * std::sin(2 * voice::kPi * rate * (age - 0.18));
            const double swing = std::sin(2 * voice::kPi * 6.0 * (age - 0.2));
            if (trill && age > 0.2) p += 0.5 * upper * (1.0 + std::tanh(4 * swing));
            if (joined && age < 0.5 * c.slide) {
                const double x = std::clamp(age / c.slide + 0.5, 0.0, 1.0);
                p = before + (p - before) * (0.5 - 0.5 * std::cos(voice::kPi * x));
            }
            double g = joined ? 1.0 : std::clamp(age / 0.025, 0.0, 1.0);
            if (n.fry && left < 0.2) {
                p = p + (33.5 - p) * std::clamp((0.2 - left) / 0.08, 0.0, 1.0);
                rough[k] = 5;
                g *= 0.5;
            }
            take.pitch[k] = p;
            take.want[k] = joined && age < 0 ? take.want[k] : midi + (trill && age > 0.2 && swing > 0 ? upper : 0);
            vowels[k] = vowel;
            gain[k] = g;
        }
        before = take.pitch[ms(n.end) - 1];
        // The release is taken back when the next note turns out to be joined.
        if (!joined && !take.notes.empty()) {
            const Note& last = take.notes.back();
            for (auto k = ms(last.end - 0.04); k < ms(last.end); ++k) gain[k] *= (last.end - static_cast<double>(k) * 0.001) / 0.04;
        }
        take.notes.push_back(n);
        t = n.end;
    }
    for (auto k = ms(take.notes.back().end - 0.04); k < ms(take.notes.back().end); ++k) gain[k] *= (take.notes.back().end - static_cast<double>(k) * 0.001) / 0.04;
    for (std::size_t k = 1; k < size; ++k) if (gain[k] == 0) take.pitch[k] = take.pitch[k - 1];

    for (std::size_t k = 0; k < size; ++k) {
        const std::size_t a = k > 15 ? k - 15 : 0, b = std::min(size - 1, k + 15);
        take.voiced[k] = *std::min_element(gain.begin() + static_cast<long>(k > 5 ? k - 5 : 0), gain.begin() + static_cast<long>(std::min(size - 1, k + 5)) + 1) > 0.6 && rough[k] == 1;
        take.quiet[k] = *std::max_element(gain.begin() + static_cast<long>(a), gain.begin() + static_cast<long>(b) + 1) == 0;
    }
    if (!render) return take;

    const auto at = [&](const auto& v, double time) { return v[ms(time)]; };
    const std::array<voice::Vowel, 3> tract {voice::kAh, voice::kEe, voice::kOo};
    take.audio = voice::sing({.fs = fs, .seconds = seconds,
                              .hz = [&](double x) { return midiHz(at(take.pitch, x)); },
                              .gain = [&](double x) { return at(gain, x); },
                              .vowel = [&](double x) { return voice::sungAt(tract[static_cast<std::size_t>(at(vowels, x))], midiHz(at(take.pitch, x))); },
                              .jitter = c.jitter, .shimmer = c.shimmer, .breath = c.breath, .seed = seed,
                              .peak = 0.5, .rough = [&](double x) { return at(rough, x); }});
    const auto hiss = voice::hiss(static_cast<int>(take.audio.size()), 0.03, seed + 1);
    double power = 0;
    for (float v : take.audio) power += static_cast<double>(v) * v;
    const double level = std::sqrt(power / static_cast<double>(take.audio.size()));
    for (std::size_t i = 0; i < take.audio.size(); ++i) take.audio[i] += static_cast<float>(at(hissing, static_cast<double>(i) / fs)) * hiss[i];
    if (c.echoDb > -100) {
        const auto dry = take.audio;
        for (double delay : {0.0071, 0.0113, 0.0197, 0.0291, 0.0433}) {
            const auto d = static_cast<std::size_t>(delay * fs);
            const auto g = static_cast<float>(std::pow(10, c.echoDb / 20) * std::exp(-delay * 30));
            for (std::size_t i = d; i < dry.size(); ++i) take.audio[i] += g * dry[i - d];
        }
    }
    if (c.noiseDb > -100) {
        const auto room = voice::noise(static_cast<int>(take.audio.size()), level * std::pow(10, c.noiseDb / 20), seed + 2);
        for (std::size_t i = 0; i < take.audio.size(); ++i) take.audio[i] += room[i];
    }
    return take;
}

// The voices used while developing the tuner.
inline std::vector<Character> developmentVoices()
{
    return {
        {.name = "plain"},
        {.name = "sloppy", .offTune = 0.28, .scoop = 2.0, .scoopTime = 0.05},
        {.name = "breathy", .low = 53, .high = 70, .breath = 0.15, .fry = 0.2},
        {.name = "very breathy", .low = 50, .high = 69, .breath = 0.25},
        {.name = "rough+fry", .low = 43, .high = 60, .jitter = 0.015, .shimmer = 0.12, .fry = 0.7},
        {.name = "rap", .low = 45, .high = 57, .shortest = 0.09, .longest = 0.2, .offTune = 0.25, .legato = 0.2, .scoopTime = 0.02, .vibrato = 0, .glideAway = 1.0},
        {.name = "slides+trills", .low = 55, .high = 72, .legato = 0.9, .slide = 0.12, .trills = 0.4},
        {.name = "noisy room", .vibrato = 0.45, .noiseDb = -20},
    };
}

// Never used for tuning any constant: only for the final report and the regression test.
inline std::vector<Character> heldOutVoices()
{
    return {
        {.name = "high+wide vibrato", .low = 62, .high = 79, .shortest = 0.3, .longest = 1.2, .vibrato = 0.6, .vibratoRate = 6.0, .breath = 0.08},
        {.name = "melodic rap", .low = 48, .high = 62, .shortest = 0.12, .longest = 0.4, .offTune = 0.25, .legato = 0.5, .slide = 0.05, .vibrato = 0.1, .fry = 0.2, .glideAway = 0.5},
        {.name = "airy+echo", .low = 57, .high = 69, .scoop = 1.5, .breath = 0.13, .echoDb = -12},
        {.name = "deep+noise", .low = 40, .high = 53, .offTune = 0.22, .jitter = 0.01, .shimmer = 0.08, .fry = 0.4, .noiseDb = -26},
    };
}

} // namespace sung
