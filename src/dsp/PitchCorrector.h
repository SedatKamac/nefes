// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Turns a detected pitch into the pitch to sing: scale snapping with hysteresis,
// retune speed, humanize, amount and transpose. Pitches are MIDI note numbers
// relative to A4 = 440 Hz. Runs once per detector frame.
#pragma once

#include "dsp/Params.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace nefes {

class PitchCorrector {
public:
    struct Result {
        double note = 0;        // chosen scale note, before reference and transpose
        double output = 0;      // pitch to synthesise
        double correction = 0;  // semitones of correction, without transpose
    };

    void prepare(double frameSeconds);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    Result process(bool voiced, double pitch) noexcept;

    // A changed mind also changes the frames just before: how many of them, and what they
    // are now (back = 1 is the frame before the newest). Use it for whatever is not played yet.
    static constexpr int kRecall = 12;
    int revised() const noexcept { return revised_; }
    Result earlier(int back) const noexcept { return result(step(back + 1)); }

private:
    // One frame of output, kept so that it can be worked out again.
    struct Step {
        bool voiced = false, starts = false, rested = false;    // starts: first of a syllable; rested: after a pause
        double sung = 0, note = 0, kick = 0;
        double amount = 1, transpose = 0, reference = 0;
        double offset = 0, age = 0, correction = 0;
    };
    Step& step(int back) noexcept { return ring_[static_cast<std::size_t>((steps_ - back) & (kSteps - 1))]; }
    const Step& step(int back) const noexcept { return ring_[static_cast<std::size_t>((steps_ - back) & (kSteps - 1))]; }
    void remember(const Step& s) noexcept { ring_[static_cast<std::size_t>(steps_++ & (kSteps - 1))] = s; }
    void sound(Step& now, const Step& before) const noexcept;
    Result result(const Step& s) const noexcept;
    void rewrite(bool wholeOpening) noexcept;

    double nearest(double pitch) const noexcept;
    bool allowed(int note) const noexcept;
    void startSyllable(double pitch) noexcept;
    void judgeOpening(double pitch) noexcept;
    void updateNote(double pitch) noexcept;
    void hear(double pitch) noexcept
    {
        history_[static_cast<std::size_t>(write_)] = pitch;
        write_ = (write_ + 1) % kHistory;
        heard_ = std::min(heard_ + 1, kHistory);
    }

    struct Span { double mean = 0, low = 0, high = 0; };
    static constexpr int kHistory = 160;
    Span recent(int frames, int skip) const noexcept;
    double movement(int frames) const noexcept;
    double slope() const noexcept;
    double past(double pitch) const noexcept;
    void judgeHeldNote() noexcept;
    void changeNote(double next, bool late) noexcept;
    void forget() noexcept;

    double dt_ = 0.002;
    int key_ = 0;
    unsigned mask_ = 0xfff;
    double speedMs_ = 25, humanize_ = 0;
    double amountTarget_ = 1, transposeTarget_ = 0, referenceTarget_ = 0;
    double amount_ = 1, transpose_ = 0, reference_ = 0, glide_ = 1;
    bool fresh_ = true, scaleChanged_ = false;

    bool active_ = false, opening_ = false;
    double note_ = 0, average_ = 0, age_ = 0, phrase_ = 0, calm_ = 0, rest_ = 0;
    double pastRaw_ = 0, pastAverage_ = 0, gap_ = 1;

    // Pitch history of the current note.
    std::array<double, kHistory> history_ {};
    int write_ = 0, heard_ = 0;
    int cycleFrames_ = 100, steadyFrames_ = 50, swingFrames_ = 50, skipFrames_ = 25, slopeFrames_ = 16;
    double pastCentre_ = 0, agreed_ = 0, pastSlow_ = 0, slow_ = 0;
    bool settled_ = false;                  // the held note was confirmed or corrected
    double centre_ = 0;                     // where it was sung then
    double previous_ = -1000;               // the note before this one
    int bounces_ = 0;
    double kick_ = 0, lateGlide_ = 1;       // jump hidden by the glide of a late correction

    static constexpr int kSteps = 16;       // power of two, more than kRecall + 1
    std::array<Step, kSteps> ring_ {};
    std::int64_t steps_ = 0;
    int revised_ = 0;
};

} // namespace nefes
