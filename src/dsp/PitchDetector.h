// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Monophonic pitch detector.
//  - Candidates: YIN cumulative mean normalised difference
//    (de Cheveigne & Kawahara 2002) on a decimated, low-passed signal.
//  - Refinement: normalised difference at full lag resolution (McLeod & Wyvill 2005).
//  - Tracking: short fixed-lag Viterbi over the candidates with an octave cost and
//    a jump cost (Boersma 1993; Talkin 1995; Mauch & Dixon 2014).
#pragma once

#include "dsp/PitchRing.h"

#include <array>
#include <cstdint>
#include <vector>

namespace nefes {

class PitchDetector {
public:
    struct Frame {
        std::int64_t time = 0;      // centre of the analysis window, in input samples
        float hz = 0;               // last trusted pitch; held while unvoiced
        float aperiodicity = 1;     // 0 = perfectly periodic
        bool voiced = false;
    };

    // trackingLag: frames of look-ahead for the tracker; 0 for live use.
    void prepare(double sampleRate, double minHz, double maxHz, int trackingLag);
    void reset() noexcept;

    // Feeds one sample. Returns true when frame() holds a new result.
    bool push(float x) noexcept;
    const Frame& frame() const noexcept { return result_; }

    int hop() const noexcept { return hop_; }
    // Samples between the centre of a frame and the moment it becomes available.
    int delay() const noexcept { return filterDelay_ + reach_ + lag_ * hop_; }

    // Low-passed input, time-aligned with the input, valid below lowpassedEnd().
    const PitchRing<float>& lowpassed() const noexcept { return low_; }
    std::int64_t lowpassedEnd() const noexcept { return count_ - filterDelay_; }
    int stride() const noexcept { return factor_; }

private:
    static constexpr int kCandidates = 7;
    static constexpr int kMaxLag = 7;

    // aperiodicity: over about two periods; sustained: over the whole window when unclear.
    struct Candidate { float period = 0, aperiodicity = 1, sustained = 1, cost = 0; int from = 0; };
    struct Analysis {
        std::int64_t time = 0;
        std::array<Candidate, kCandidates> list {};     // entry 0 means "no pitch"
        int count = 1;
        float level = 0, highRatio = 0;
    };

    void filter(float x) noexcept;
    void analyse(std::int64_t centre) noexcept;
    struct Dip { float period, depth; };
    Dip refine(const std::vector<float>& x, int around) const noexcept;
    float difference(const std::vector<float>& x, int lag, int length) const noexcept;
    float overWholeWindow(const std::vector<float>& x, float period) const noexcept;
    void rank(Analysis& now, float cleanest) const noexcept;
    void connect(Analysis& now, const Analysis& before) const noexcept;
    double slopeDbPerMs(std::int64_t centre) const noexcept;
    void decide() noexcept;

    double sampleRate_ = 48000;
    int factor_ = 4, hop_ = 96, filterDelay_ = 0, reach_ = 0, lag_ = 0;
    int minLag_ = 0, maxLag_ = 0, half_ = 0;
    std::int64_t count_ = 0, frames_ = 0;

    std::vector<float> taps_, history_;
    std::size_t historyPos_ = 0;
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
    PitchRing<float> low_, high_, even_;     // even_: low_ with the vocal low-end tilt removed
    float tilt_ = 0, tiltRate_ = 0;

    std::vector<float> buffer_, normalised_, plain_, bright_;
    int window_ = 0;
    std::array<Analysis, kMaxLag + 1> path_ {};
    float floor_ = 0;
    float register_ = 0;            // log2 of the usual period; 0 = not known yet
    int doubt_ = 0, trust_ = 0;
    Frame result_;
};

} // namespace nefes
