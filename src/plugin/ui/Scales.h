// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Which notes belong to a key and scale, for drawing only.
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

constexpr bool isSharp(int midiNote) { return ! isInScale(0, kMajor, midiNote); }

// Returns 0 for "no pitch".
inline float hzToNote(float hz, float referenceHz)
{
    return hz > 0.0f ? 69.0f + 12.0f * std::log2(hz / referenceHz) : 0.0f;
}

} // namespace nefes::ui
