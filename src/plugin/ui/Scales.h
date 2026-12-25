// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Which notes belong to a key and scale, for drawing and for comparing keys.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace nefes::ui {

inline constexpr int kChromatic = 0, kMajor = 1, kMinor = 2;

// Bit n is set if the note n semitones above the root is in the scale. Order of kScaleNames.
inline constexpr std::array<std::uint16_t, 8> kScaleMasks {
    0b111111111111, 0b101010110101, 0b010110101101, 0b100110101101,
    0b001010010101, 0b010010101001, 0b011010101101, 0b010110101011};

constexpr bool isInScale(int key, int scale, int midiNote)
{
    const int degree = ((midiNote - key) % 12 + 12) % 12;
    return ((kScaleMasks[static_cast<std::size_t>(scale)] >> degree) & 1) != 0;
}

static_assert(isInScale(0, kMajor, 64) && ! isInScale(0, kMajor, 61), "C major has E, not C#");
static_assert(isInScale(9, kMinor, 60) && ! isInScale(9, kMinor, 61), "A minor has C, not C#");

// The major key with the same notes. Harmonic and pentatonic scales count as the plain scale on their root,
// because a singer who chose one of them already knows the key. Order of kScaleNames; not for Chromatic.
constexpr int relativeMajor(int key, int scale)
{
    constexpr std::array<int, 8> toMajor {0, 0, 3, 3, 0, 3, 10, 8};
    return (key + toMajor[static_cast<std::size_t>(scale)]) % 12;
}

constexpr bool isSameKey(int keyA, int scaleA, int keyB, int scaleB)
{
    return scaleA != kChromatic && scaleB != kChromatic && relativeMajor(keyA, scaleA) == relativeMajor(keyB, scaleB);
}

static_assert(isSameKey(9, kMinor, 0, kMajor) && ! isSameKey(9, kMinor, 9, kMajor), "A minor and C major share their notes");
static_assert(isSameKey(2, 6, 0, kMajor) && isSameKey(4, 7, 0, kMajor), "so do D Dorian and E Phrygian");

constexpr bool isSharp(int midiNote) { return ! isInScale(0, kMajor, midiNote); }

// Returns 0 for "no pitch".
inline float hzToNote(float hz, float referenceHz)
{
    return hz > 0.0f ? 69.0f + 12.0f * std::log2(hz / referenceHz) : 0.0f;
}

} // namespace nefes::ui
