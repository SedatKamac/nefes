// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// How loud the singer sings at the moment, and how loud this line is overall. Ducking and
// saturation compare the two, so a quiet take is treated like a loud one.
//
//     if (level.push(x)) { ... level.aboveDb() ... }   // true once every kPeriod samples
#pragma once

#include "Smoother.h"

#include <algorithm>

namespace nefes {

class PhraseLevel {
public:
    static constexpr int kPeriod = 16;

    // startDb is the phrase level assumed before anything was sung.
    void prepare(double sampleRate, float startDb) noexcept
    {
        const double rate = sampleRate / kPeriod;
        power_ = onePole(10.0, sampleRate);
        rise_ = static_cast<float>(onePole(50.0, rate));
        settle_ = static_cast<float>(onePole(100.0, rate));
        perSecond_ = static_cast<float>(1.0 / rate);
        patience_ = static_cast<int>(0.5 * rate);
        startDb_ = startDb;
        reset();
    }

    void reset() noexcept
    {
        mean_ = 0.0;
        level_ = kLowest;
        phrase_ = startDb_;
        floor_ = kFirstFloor;
        count_ = quiet_ = 0;
    }

    bool push(float x) noexcept
    {
        mean_ += power_ * (static_cast<double>(x) * x - mean_);
        if (++count_ < kPeriod) return false;
        count_ = 0;
        update();
        return true;
    }

    float phraseDb() const noexcept { return phrase_; }
    float aboveDb() const noexcept { return level_ - phrase_; }

private:
    static constexpr float kLowest = -100.0f, kHighest = 6.0f;   // one absurd burst must not deafen it
    static constexpr float kFloorDistance = 20.0f, kLowestFloor = -70.0f, kFirstFloor = -60.0f;
    static constexpr float kVoiceRange = 30.0f, kAboveFloor = 10.0f, kQuiet = -5.0f;
    static constexpr float kSlowFall = 3.0f, kFastFall = 12.0f, kFloorRise = 2.0f;   // dB per second

    void update() noexcept
    {
        level_ = std::clamp(powerToDb(mean_), kLowest, kHighest);
        const float above = aboveDb();
        if (above > 0.0f) {
            phrase_ += rise_ * above;
            quiet_ = 0;
        } else {
            // It only sinks while somebody sings; pauses and room noise leave it alone. A line that
            // stays far below it for longer than a breath is a quieter part of the song.
            const bool voice = above > -kVoiceRange && level_ > floor_ + kAboveFloor;
            quiet_ = voice && above < kQuiet ? std::min(quiet_ + 1, patience_) : 0;
            if (voice) phrase_ -= (quiet_ >= patience_ ? kFastFall : kSlowFall) * perSecond_;
        }
        // Room noise: found quickly in a pause, creeps up otherwise. A held note stops it 20 dB below.
        floor_ += level_ < floor_ ? settle_ * (level_ - floor_) : kFloorRise * perSecond_;
        floor_ = std::clamp(floor_, kLowestFloor, std::max(kLowestFloor, phrase_ - kFloorDistance));
    }

    double power_ = 1.0, mean_ = 0.0;
    float rise_ = 1.0f, settle_ = 1.0f, perSecond_ = 0.0f, startDb_ = -30.0f;
    float level_ = kLowest, phrase_ = -30.0f, floor_ = kFirstFloor;
    int patience_ = 1, count_ = 0, quiet_ = 0;
};

} // namespace nefes
