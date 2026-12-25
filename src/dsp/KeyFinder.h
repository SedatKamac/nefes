// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The song key that fits what has been sung so far.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace nefes {

struct KeyGuess {
    int key = 0;               // index into kKeyNames
    int scale = 0;             // index into kScaleNames
    float confidence = 0.0f;   // 0..1; 0 = nothing heard yet
    bool ready = false;        // sure enough to offer to the user
};

// Listens to the detected pitch, cuts it into held notes and weighs how well each of the
// 24 major and minor keys explains them. See docs/design/TUNE.md.
class KeyFinder {
public:
    void prepare(double frameSeconds) noexcept;     // keeps what was learnt
    void interrupt() noexcept;                      // the sound broke off; keeps what was learnt
    void forget() noexcept;                         // starts from nothing

    // One detector frame. pitch: MIDI note number relative to the tuning reference.
    void push(bool voiced, double pitch) noexcept;

    KeyGuess guess() const noexcept;                // any thread

private:
    static constexpr int kKeys = 24;                // 0-11 major, 12-23 minor
    static constexpr int kTunings = 9;              // the band may be tuned off the reference

    // Log likelihood of what was heard, for every key and tuning.
    struct Evidence {
        std::array<std::array<float, kKeys>, kTunings> score {};
        float chance = 0;                           // the same for pitches that follow no scale
        float weight = 0;                           // notes heard, fading with time
        void fade(double keep) noexcept;
    };
    struct Verdict {
        int key = 0;
        float share = 0;                            // probability of its notes; a relative key has the same
        bool sure = false;
        std::array<float, kKeys> each {};           // log probability of every key
        double pair(int k) const noexcept;          // probability of a key or its relative
    };

    void beginNote(double pitch) noexcept;
    void endNote() noexcept;
    void learn(double pitch, double weight, bool phraseEnd) noexcept;
    static Verdict judge(const Evidence& e) noexcept;
    void decide() noexcept;

    double dt_ = 0.002;
    bool holding_ = false;
    double smooth_ = 0, centre_ = 0, sum_ = 0, age_ = 0, silence_ = 0;
    int count_ = 0;
    double lastPitch_ = 0, lastWeight_ = 0;         // the newest note, in case it ends a phrase

    Evidence song_, recent_;                        // long and short memory
    int offered_ = -1;                              // the key on offer; -1 = none
    std::atomic<std::uint32_t> packed_ {0};
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
};

} // namespace nefes
