// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Pitch-synchronous overlap-add shifter.
//  - TD-PSOLA (Moulines & Charpentier 1990) with fractional synthesis marks.
//  - Formant shift by resampling each grain (Lent 1989; Bristow-Johnson 1995).
//  - Analysis marks follow the waveform by correlation (the similarity search of
//    WSOLA, Verhelst & Roelands 1993), so output pitch does not inherit mark jitter.
// Unvoiced sound is the delayed input, sample for sample. Times are absolute
// input sample positions.
#pragma once

#include "dsp/PitchRing.h"

#include <array>
#include <cstdint>
#include <vector>

namespace nefes {

class PsolaShifter {
public:
    struct Track {
        std::int64_t time = 0;
        double sung = 57, wanted = 57;      // MIDI note numbers
        double formant = 0;                 // semitones
        bool voiced = false;
    };

    // latency: samples between an input sample and its output.
    // hop: spacing of Track entries.
    void prepare(double sampleRate, double minHz, double maxHz, int latency, int hop);
    void reset() noexcept;

    void addTrack(const Track& t) noexcept;
    // Changes the wanted pitch of an earlier entry (1 = the newest); grains already placed stay.
    void reviseTrack(int back, double wanted) noexcept;
    int tickLength() const noexcept { return tick_; }

    // Renders everything the next tickLength() outputs need. `count` input samples exist.
    void render(const PitchRing<float>& input, const PitchRing<float>& low, std::int64_t lowEnd,
                int stride, std::int64_t count) noexcept;
    // Finished output for one position; each position is read once, in order.
    float take(const PitchRing<float>& input, std::int64_t time) noexcept;

private:
    // `wave` follows the waveform; `shift` moves the window centre towards the
    // energy of the pulse without changing the phase of the output.
    struct Mark { double wave = 0, shift = 0, period = 0; };
    struct Grain { double at = 0, source = 0, left = 0, right = 0, speed = 1, gain = 0; int table = 0; bool live = false; };
    struct Point { double sung, wanted, formant; bool voiced; };
    enum class State { idle, running, leaving };

    static constexpr int kTaps = 32, kPhases = 256, kTables = 5;
    static constexpr int kMarks = 256, kGrains = 24, kTrack = 128;

    Point trackAt(double time) const noexcept;
    double periodOf(double note) const noexcept;
    float read(const PitchRing<float>& input, double position, int table) const noexcept;

    void tryStart(std::int64_t from) noexcept;
    void extendMarks() noexcept;
    double energyShift(double centre, double period) const noexcept;
    double similarity(double a, double b, double period, int step) const noexcept;
    const Mark& nearestMark(double time) const noexcept;
    void addGrain(double at, bool first) noexcept;
    void finish(const PitchRing<float>& input) noexcept;
    void renderGrain(Grain& g, const PitchRing<float>& input, std::int64_t from, std::int64_t to) noexcept;
    void renderDry(std::int64_t from, std::int64_t to) noexcept;

    double sampleRate_ = 48000, minPeriod_ = 40, maxPeriod_ = 800;
    int latency_ = 0, hop_ = 96, tick_ = 24;
    std::vector<float> tables_;

    PitchRing<float> wet_, dry_;
    std::array<Track, kTrack> track_ {};
    std::int64_t tracks_ = 0;

    // Views valid during render().
    const PitchRing<float>* low_ = nullptr;
    std::int64_t lowEnd_ = 0, count_ = 0, rendered_ = 0;
    int stride_ = 1;

    State state_ = State::idle;
    std::array<Mark, kMarks> marks_ {};
    std::int64_t markCount_ = 0;
    std::array<Grain, kGrains> grains_ {};
    Grain last_ {};                 // newest grain of the run
    double phaseTime_ = 0;          // synthesis clock: position of the newest pulse
    double gain_ = 1;
    double fadeInFrom_ = 0, fadeInTo_ = 0, fadeOutFrom_ = 0, fadeOutTo_ = 0;
    double fadeMatch_ = 1;          // similarity of wet and dry during the exit
};

} // namespace nefes
