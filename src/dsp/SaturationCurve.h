// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The curves of the three saturation types and how hard each percent drives them. The saturator
// uses them for the sound, the editor for its graph.
#pragma once

#include <cmath>
#include <cstddef>

namespace nefes::saturation {

inline constexpr float kTubeBias = 0.46211716f;   // tanh(0.5): the resting point on the curve

enum : std::size_t { tape, tube, hard };

// Unit-gain curves; the drive goes into u.
inline float shape(std::size_t type, float u) noexcept
{
    if (type != hard) {
        const float t = std::tanh(u);
        if (type == tape) return t;
        // tanh(u + 0.5) - tanh(0.5) by the addition theorem: exactly zero at rest.
        return t * (1.0f - kTubeBias * kTubeBias) / (1.0f + t * kTubeBias);
    }
    // A tight knee whose harmonics still die out fast, unlike u / (1 + u^4)^(1/4).
    return std::erf(u);
}

// Input gains solved for the THD table in docs/design/MIX.md at these settings.
inline constexpr std::size_t kPoints = 4;
inline constexpr float kPercent[kPoints] = {15.0f, 30.0f, 50.0f, 100.0f}, kNearlyClean = 0.05f;
inline constexpr float kDrive[3][kPoints] = {
    {3.125f, 4.89f, 6.968f, 12.65f}, {1.106f, 2.14f, 3.71f, 12.39f}, {4.406f, 6.496f, 9.357f, 18.02f}};

inline float driveFor(std::size_t type, float percent) noexcept
{
    const float* d = kDrive[type];
    if (percent <= kPercent[0]) return kNearlyClean + (d[0] - kNearlyClean) * percent / kPercent[0];
    std::size_t i = 1;
    while (i + 1 < kPoints && percent > kPercent[i]) ++i;
    return d[i - 1] * std::pow(d[i] / d[i - 1], (percent - kPercent[i - 1]) / (kPercent[i] - kPercent[i - 1]));
}

} // namespace nefes::saturation
