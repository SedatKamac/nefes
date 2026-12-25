// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The key guess (docs/design/TUNE.md): right or silent, never confidently wrong.
#include "SungTake.h"
#include "dsp/KeyFinder.h"
#include "dsp/Tuner.h"

#include <gtest/gtest.h>

#include <atomic>
#include <cstdio>
#include <thread>

using namespace nefes;

namespace {

constexpr int kMajorScale = 1, kMinorScale = 2;     // in kScaleNames

int majorOf(const KeyGuess& g) { return g.scale == kMinorScale ? (g.key + 3) % 12 : g.key; }

// Feeds the ground truth pitch with the jitter of a real detector.
struct Listener {
    KeyFinder finder;
    int right = 0, readyFrames = 0;
    double readyAt = -1, time = 0;

    explicit Listener(double frame = 0.002) { finder.prepare(frame); }
    void hear(const sung::Take& take, int major)
    {
        std::mt19937 rng(static_cast<unsigned>(take.notes.size()));
        std::normal_distribution<double> gauss(0, 0.05);
        for (std::size_t k = 0; k < take.pitch.size(); k += 2, time += 0.002) {
            finder.push(!take.quiet[k] && take.pitch[k] > 35.5, take.pitch[k] + gauss(rng));
            const auto g = finder.guess();
            if (!g.ready) continue;
            ++readyFrames;
            right += majorOf(g) == major;
            if (readyAt < 0) readyAt = time;
        }
    }
};

sung::Take melodyIn(int key, bool minor, unsigned seed, const sung::Character& voice = {}, double seconds = 40, double detune = 0)
{
    return sung::sing(voice, sung::melody(key, minor ? sung::minorSteps() : sung::majorSteps(), voice.low, voice.high, 64, seed),
                      seconds, seed, 48000, detune, false);
}

int majorKey(int key, bool minor) { return minor ? (key + 3) % 12 : key; }

} // namespace

TEST(KeyFinder, saysNothingBeforeItHeardAnything)
{
    KeyFinder k;
    k.prepare(0.002);
    EXPECT_FALSE(k.guess().ready);
    EXPECT_EQ(k.guess().confidence, 0.0f);
    for (int i = 0; i < 5000; ++i) k.push(false, 57);
    EXPECT_EQ(k.guess().confidence, 0.0f);
}

TEST(KeyFinder, findsEveryKeyOrStaysSilent)
{
    int correct = 0, sameNotes = 0, wrong = 0, silent = 0;
    std::vector<double> waits;
    for (int key = 0; key < 12; ++key)
        for (bool minor : {false, true})
            for (unsigned seed = 1; seed <= 6; ++seed) {
                const auto voices = sung::developmentVoices();
                Listener l;
                l.hear(melodyIn(key, minor, seed * 100 + static_cast<unsigned>(key), voices[seed % voices.size()]), majorKey(key, minor));
                const auto g = l.finder.guess();
                if (!g.ready) { ++silent; continue; }
                waits.push_back(l.readyAt);
                if (majorOf(g) != majorKey(key, minor)) ++wrong;
                else if (g.key == key && g.scale == (minor ? kMinorScale : kMajorScale)) ++correct;
                else ++sameNotes;
                EXPECT_GE(g.confidence, 0.6f);
            }
    std::sort(waits.begin(), waits.end());
    std::printf("  [measured] key right %d, relative key %d, wrong %d, not ready after 40 s %d; ready after %.0f s (median)\n",
                correct, sameNotes, wrong, silent, waits.empty() ? -1.0 : waits[waits.size() / 2]);
    EXPECT_LE(wrong, 2);
    EXPECT_GE(correct, 90);         // of 144
    EXPECT_LE(sameNotes, 15);
}

TEST(KeyFinder, toleratesADetunedSong)
{
    int wrong = 0, ready = 0;
    for (double detune : {-0.3, -0.2, 0.2, 0.3})
        for (unsigned seed = 1; seed <= 6; ++seed) {
            Listener l;
            const int key = static_cast<int>(seed) * 5 % 12;
            l.hear(melodyIn(key, false, seed + 700, {}, 40, detune), key);
            ready += l.finder.guess().ready;
            wrong += l.finder.guess().ready && majorOf(l.finder.guess()) != key;
        }
    EXPECT_EQ(wrong, 0);
    EXPECT_GE(ready, 14);           // of 24
}

TEST(KeyFinder, talkingAndRapStayUndecided)
{
    int ready = 0, frames = 0;
    for (double glide : {0.5, 1.5, 3.0})
        for (unsigned seed = 1; seed <= 20; ++seed) {
            std::mt19937 rng(seed);
            std::normal_distribution<double> around(50, 3);
            std::vector<double> line;
            for (int i = 0; i < 200; ++i) line.push_back(std::round(around(rng)));
            const sung::Character speech {.name = "speech", .shortest = 0.09, .longest = 0.3, .vibrato = 0, .glideAway = glide, .melodic = false};
            Listener l;
            l.hear(sung::sing(speech, line, 60, seed, 48000, 0, false), 0);
            ready += l.readyFrames;
            frames += 30000;
        }
    std::printf("  [measured] speech: an answer on offer %.3f %% of the time\n", 100.0 * ready / frames);
    EXPECT_LE(ready, frames / 500);
}

TEST(KeyFinder, followsANewSong)
{
    int followed = 0, stale = 0;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        const int first = static_cast<int>(seed) % 12, second = (first + (seed % 2 ? 7 : 3)) % 12;
        Listener l;
        l.hear(melodyIn(first, false, seed + 40, {}, 60), first);
        l.hear(melodyIn(second, false, seed + 80, {}, 60), second);
        const auto g = l.finder.guess();
        followed += g.ready && majorOf(g) == second;
        stale += g.ready && majorOf(g) != second;
    }
    EXPECT_GE(followed, 9);
    EXPECT_EQ(stale, 0);
}

TEST(Tuner, guessesTheKeyWhileSwitchedOff)
{
    // Through the real detector, at several rates and block sizes; stopping the transport keeps the answer.
    const auto line = sung::melody(2, sung::majorSteps(), 50, 67, 64, 5);       // D major
    for (double fs : {44100.0, 96000.0}) {
        const auto take = sung::sing({}, line, 45, 5, fs);
        Tuner tuner;
        tuner.prepare(fs, 512, false, 0);
        tuner.setParams(defaultValues());
        tuner.reset();
        auto x = take.audio;
        const int block = fs < 50000 ? 512 : 77;
        for (std::size_t i = 0; i + 512 <= x.size(); i += static_cast<std::size_t>(block)) tuner.process(x.data() + i, block);
        for (bool restarted : {false, true}) {
            if (restarted) { tuner.prepare(fs, 512, true, 1); tuner.reset(); }
            const auto g = tuner.keyGuess();
            EXPECT_TRUE(g.ready) << fs;
            EXPECT_EQ(g.key, 2) << fs;
            EXPECT_EQ(g.scale, kMajorScale) << fs;
        }
    }
}

TEST(Tuner, keyGuessFollowsTheReference)
{
    // A song in C tuned to A = 450 Hz, 39 cents up: with the reference set it is plain C major.
    const auto line = sung::melody(0, sung::majorSteps(), 50, 67, 64, 8);
    auto x = sung::sing({}, line, 45, 8, 48000, 12 * std::log2(450.0 / 440)).audio;
    Tuner tuner;
    tuner.prepare(48000, 480, false, 0);
    tuner.setParams(defaultValues().with(P::tuneReference, 450));
    for (std::size_t i = 0; i + 480 <= x.size(); i += 480) tuner.process(x.data() + i, 480);
    EXPECT_TRUE(tuner.keyGuess().ready);
    EXPECT_EQ(majorOf(tuner.keyGuess()), 0);

    // Another project: the old answer is gone at once and does not come back.
    tuner.forgetKey();
    EXPECT_FALSE(tuner.keyGuess().ready);
    tuner.process(x.data(), 480);
    EXPECT_FALSE(tuner.keyGuess().ready);
}

TEST(KeyFinder, neverTearsWhenReadFromAnotherThread)
{
    // Two songs in turn; a reader must only ever see values that belong together.
    KeyFinder finder;
    finder.prepare(0.002);
    std::atomic<bool> done {false};
    int bad = 0;
    std::thread reader([&] {
        while (!done.load()) {
            const auto g = finder.guess();
            const bool legal = g.key >= 0 && g.key < 12 && g.scale >= 0 && g.scale <= kMinorScale && g.confidence >= 0 && g.confidence <= 1
                            && !(g.ready && (g.scale == 0 || g.confidence < 0.3f));
            bad += !legal;
        }
    });
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const auto take = melodyIn(static_cast<int>(seed) * 7 % 12, seed % 2, seed);
        for (std::size_t k = 0; k < take.pitch.size(); k += 2) finder.push(!take.quiet[k], take.pitch[k]);
    }
    done = true;
    reader.join();
    EXPECT_EQ(bad, 0);
}
