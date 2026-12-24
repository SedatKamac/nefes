// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Turns a detected pitch into the pitch to sing: scale snapping with hysteresis,
// retune speed, humanize, amount and transpose. Pitches are MIDI note numbers
// relative to A4 = 440 Hz. Runs once per detector frame.
#pragma once

#include "dsp/Params.h"

#include <array>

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

private:
    double nearest(double pitch) const noexcept;
    bool allowed(int note) const noexcept;
    void updateNote(double pitch) noexcept;

    struct Span { double mean = 0, low = 0, high = 0; };
    static constexpr int kHistory = 160;
    Span recent(int frames, int skip) const noexcept;
    double movement(int frames) const noexcept;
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

    bool active_ = false;
    double note_ = 0, average_ = 0, correction_ = 0, age_ = 0, phrase_ = 0;
    double pastRaw_ = 0, pastAverage_ = 0, gap_ = 1;

    // Pitch history of the current note.
    std::array<double, kHistory> history_ {};
    int write_ = 0, heard_ = 0;
    int cycleFrames_ = 100, steadyFrames_ = 50, swingFrames_ = 50, skipFrames_ = 25;
    double pastCentre_ = 0, agreed_ = 0;
    bool settled_ = false;                  // the held note was confirmed or corrected
    double centre_ = 0;                     // where it was sung then
    double previous_ = -1000;               // the note before this one
    int bounces_ = 0;
    double offset_ = 0, lateGlide_ = 1;     // remaining glide of a late correction
    Result last_;
};

} // namespace nefes
