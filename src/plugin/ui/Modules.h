// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// What each chain module shows: knobs in the chain, the rest in the detail strip.
#pragma once

#include "Theme.h"

#include "plugin/UiBridge.h"

#include <optional>
#include <vector>

namespace nefes::ui {

enum class GraphKind { none, reduction, eq, saturation, doubler, delay, reverb };

struct ModuleSpec {
    ParamId on;
    int width;                              // in the chain, design pixels
    juce::Colour colour;
    std::vector<ParamId> knobs;             // always visible
    std::vector<ParamId> details;           // in the detail strip
    std::optional<ParamId> footer;          // choice under the knobs
    float Meters::* reduction = nullptr;    // gain-reduction meter under the knobs
    GraphKind graph = GraphKind::none;
};

// In signal order.
const std::vector<ModuleSpec>& moduleSpecs();

} // namespace nefes::ui
