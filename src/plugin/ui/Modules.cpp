// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Modules.h"

namespace nefes::ui {

const std::vector<ModuleSpec>& moduleSpecs()
{
    using P = ParamId;
    static const std::vector<ModuleSpec> specs {
        {P::gateOn, 111, colour::turquoise, {P::gateThreshold, P::gateRange}, {P::gateRelease},
         std::nullopt, &Meters::gateDb, GraphKind::reduction},
        {P::eqOn, 162, colour::turquoise, {P::eqBodyGain, P::eqPresenceGain, P::eqAirGain},
         {P::eqLowCut, P::eqMudGain, P::eqMudFreq, P::eqPresenceFreq, P::eqHighCut},
         std::nullopt, nullptr, GraphKind::eq},
        {P::deessOn, 76, colour::turquoise, {P::deessAmount}, {P::deessFreq},
         std::nullopt, &Meters::deessDb, GraphKind::reduction},
        {P::compOn, 162, colour::turquoise, {P::compThreshold, P::compRatio, P::compMakeup},
         {P::compAttack, P::compRelease, P::compMix, P::levelerAmount},
         std::nullopt, &Meters::compDb, GraphKind::reduction},
        {P::satOn, 96, colour::turquoise, {P::satDrive}, {P::satMix}, P::satType, nullptr, GraphKind::saturation},
        {P::doublerOn, 111, colour::cobalt, {P::doublerAmount, P::doublerWidth}, {},
         std::nullopt, nullptr, GraphKind::doubler},
        {P::delayOn, 111, colour::cobalt, {P::delayMix, P::delayFeedback},
         {P::delaySync, P::delayTime, P::delayTone, P::delayPingPong, P::delayDuck}, P::delayNote, nullptr, GraphKind::delay},
        {P::reverbOn, 159, colour::cobalt, {P::reverbMix, P::reverbDecay, P::reverbDuck},
         {P::reverbPreDelay, P::reverbTone}, P::reverbType, nullptr, GraphKind::reverb},
        {P::limiterOn, 76, colour::turquoise, {P::limiterCeiling}, {},
         std::nullopt, &Meters::limiterDb, GraphKind::reduction},
    };
    return specs;
}

} // namespace nefes::ui
