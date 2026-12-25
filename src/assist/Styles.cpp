// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Styles.h"

#include <cmath>
#include <initializer_list>
#include <utility>

namespace nefes {
namespace {

using Setting = std::pair<ParamId, float>;

constexpr float kTape = 0, kTube = 1, kHard = 2;
constexpr float kPlate = 0, kHall = 1, kRoom = 2;
constexpr float kEighth = 2, kDottedEighth = 3, kQuarter = 5, kDottedQuarter = 6;

Style make(const char* id, const char* name, const char* descriptionTr, std::initializer_list<Setting> settings)
{
    ParamValues v = defaultValues();
    for (auto [param, value] : settings) v = v.with(param, value);
    return {id, name, descriptionTr, v.with(P::compMakeup, estimatedMakeup(v))};
}

std::vector<Style> build()
{
    return {
        make("dark-trap", "Dark Atmospheric Trap", "Koyu, puslu ve geniş; uzun hall ve noktalı delay ile uzakta süzülen vokal.", {
            {P::tuneOn, 1}, {P::tuneSpeed, 10}, {P::tuneHumanize, 10},
            {P::eqLowCut, 95}, {P::eqMudGain, -1.5f}, {P::eqPresenceGain, 0.5f}, {P::eqAirGain, -2}, {P::eqHighCut, 11000},
            {P::deessAmount, 55}, {P::compThreshold, -22}, {P::compRatio, 4}, {P::compAttack, 5}, {P::compRelease, 80}, {P::levelerAmount, 40},
            {P::satType, kTape}, {P::satDrive, 30}, {P::doublerOn, 1}, {P::doublerAmount, 18}, {P::doublerWidth, 90},
            {P::delayNote, kDottedQuarter}, {P::delayMix, 14}, {P::delayFeedback, 35}, {P::delayTone, 30}, {P::delayDuck, 55}, {P::delayPingPong, 60},
            {P::reverbType, kHall}, {P::reverbDecay, 3.2f}, {P::reverbMix, 30}, {P::reverbPreDelay, 35}, {P::reverbTone, 32}, {P::reverbDuck, 60}}),
        make("bright-pop", "Bright Modern Pop", "Parlak, önde ve temiz; dengeli dinamik ve kısa plate reverb.", {
            {P::tuneOn, 1}, {P::tuneSpeed, 30}, {P::tuneHumanize, 25},
            {P::eqLowCut, 100}, {P::eqMudGain, -3}, {P::eqPresenceGain, 2}, {P::eqAirGain, 4},
            {P::deessAmount, 70}, {P::compThreshold, -22}, {P::compRatio, 4}, {P::compAttack, 6}, {P::compRelease, 80}, {P::levelerAmount, 45},
            {P::satType, kTape}, {P::satDrive, 15}, {P::doublerOn, 1}, {P::doublerAmount, 15},
            {P::delayNote, kEighth}, {P::delayMix, 7}, {P::delayFeedback, 20}, {P::delayTone, 55},
            {P::reverbType, kPlate}, {P::reverbDecay, 1.4f}, {P::reverbMix, 17}, {P::reverbPreDelay, 25}, {P::reverbTone, 60}, {P::reverbDuck, 60}}),
        make("melodic-rap", "Hard-Tuned Melodic Rap", "Sert autotune'lu, parlak ve ikilenmiş; ritmik çeyreklik delay.", {
            {P::tuneOn, 1}, {P::tuneSpeed, 0}, {P::tuneAmount, 100}, {P::tuneHumanize, 0},
            {P::eqLowCut, 100}, {P::eqMudGain, -2.5f}, {P::eqPresenceGain, 1.5f}, {P::eqAirGain, 3},
            {P::deessAmount, 70}, {P::compThreshold, -24}, {P::compRatio, 4.5f}, {P::compAttack, 3}, {P::compRelease, 70}, {P::levelerAmount, 40},
            {P::satType, kTape}, {P::satDrive, 25}, {P::doublerOn, 1}, {P::doublerAmount, 25},
            {P::delayNote, kQuarter}, {P::delayMix, 14}, {P::delayFeedback, 30}, {P::delayTone, 45}, {P::delayDuck, 55},
            {P::reverbType, kPlate}, {P::reverbDecay, 1.8f}, {P::reverbMix, 19}, {P::reverbPreDelay, 25}}),
        make("intimate-rnb", "Intimate R&B", "Yakın, sıcak ve yumuşak; doğal tune ve ipeksi plate.", {
            {P::tuneOn, 1}, {P::tuneSpeed, 60}, {P::tuneHumanize, 50},
            {P::eqLowCut, 75}, {P::eqBodyGain, 1.5f}, {P::eqMudGain, -1.5f}, {P::eqPresenceGain, 0.5f}, {P::eqAirGain, 2},
            {P::deessAmount, 70}, {P::compThreshold, -22}, {P::compRatio, 2.5f}, {P::compAttack, 15}, {P::compRelease, 140}, {P::levelerAmount, 40},
            {P::satType, kTube}, {P::satDrive, 22}, {P::doublerOn, 1}, {P::doublerAmount, 12}, {P::doublerWidth, 70},
            {P::delayNote, kQuarter}, {P::delayMix, 7}, {P::delayFeedback, 22}, {P::delayTone, 35}, {P::delayDuck, 60},
            {P::reverbType, kPlate}, {P::reverbDecay, 1.8f}, {P::reverbMix, 19}, {P::reverbPreDelay, 30}, {P::reverbTone, 45}, {P::reverbDuck, 50}}),
        make("raw-rap", "Raw Boom-Bap Rap", "Kuru, sert ve yüzünüze konuşan; bant dolgunluğu, efekt yok denecek kadar az.", {
            {P::tuneOn, 0}, {P::tuneSpeed, 40}, {P::tuneHumanize, 30},
            {P::eqLowCut, 85}, {P::eqBodyGain, 1}, {P::eqMudGain, -2}, {P::eqPresenceGain, 2}, {P::eqAirGain, 0.5f},
            {P::deessAmount, 55}, {P::compThreshold, -24}, {P::compRatio, 5}, {P::compAttack, 12}, {P::compRelease, 80}, {P::levelerAmount, 35},
            {P::satType, kTape}, {P::satDrive, 40}, {P::doublerOn, 0}, {P::delayOn, 0},
            {P::reverbType, kRoom}, {P::reverbDecay, 0.4f}, {P::reverbMix, 6}, {P::reverbPreDelay, 5}, {P::reverbTone, 45}, {P::reverbDuck, 0}}),
        make("lofi", "Lo-Fi", "Dar bantlı, tozlu ve nostaljik; bol bant doygunluğu, küçük oda.", {
            {P::tuneOn, 0}, {P::tuneSpeed, 50}, {P::tuneHumanize, 40},
            {P::eqLowCut, 250}, {P::eqMudGain, 0}, {P::eqPresenceFreq, 2000}, {P::eqPresenceGain, 1.5f}, {P::eqAirGain, 0}, {P::eqHighCut, 4500},
            {P::deessAmount, 20}, {P::compThreshold, -24}, {P::compRatio, 4}, {P::compAttack, 10}, {P::compRelease, 120}, {P::levelerAmount, 40},
            {P::satType, kTape}, {P::satDrive, 60}, {P::doublerOn, 0},
            {P::delayNote, kQuarter}, {P::delayMix, 8}, {P::delayFeedback, 30}, {P::delayTone, 20}, {P::delayPingPong, 20},
            {P::reverbType, kRoom}, {P::reverbDecay, 0.6f}, {P::reverbMix, 11}, {P::reverbPreDelay, 8}, {P::reverbTone, 30}, {P::reverbDuck, 20}}),
        make("arabesk", "Arabesk", "Duygulu ve geniş; koma seslerini koruyan yumuşak tune, uzun hall ve eko.", {
            // Slow and partial: hard semitone correction would flatten the koma intervals.
            {P::tuneOn, 1}, {P::tuneSpeed, 120}, {P::tuneAmount, 40}, {P::tuneHumanize, 70},
            {P::eqLowCut, 85}, {P::eqBodyGain, 1}, {P::eqMudGain, -2}, {P::eqPresenceGain, 2}, {P::eqAirGain, 1.5f},
            {P::deessAmount, 60}, {P::compThreshold, -22}, {P::compRatio, 3.5f}, {P::compAttack, 10}, {P::compRelease, 120}, {P::levelerAmount, 50},
            {P::satType, kTube}, {P::satDrive, 20}, {P::doublerOn, 0},
            {P::delayNote, kQuarter}, {P::delayMix, 16}, {P::delayFeedback, 35}, {P::delayTone, 45}, {P::delayDuck, 45},
            {P::reverbType, kHall}, {P::reverbDecay, 2.8f}, {P::reverbMix, 27}, {P::reverbPreDelay, 40}, {P::reverbTone, 50}, {P::reverbDuck, 50}}),
        make("drill", "Drill", "Kuru, agresif ve keskin; sıkı kompresyon ve sert doygunluk.", {
            {P::tuneOn, 0}, {P::tuneSpeed, 25}, {P::tuneHumanize, 20},
            {P::eqLowCut, 110}, {P::eqMudGain, -3}, {P::eqPresenceGain, 2}, {P::eqAirGain, 1},
            {P::deessAmount, 70}, {P::compThreshold, -24}, {P::compRatio, 6}, {P::compAttack, 4}, {P::compRelease, 60}, {P::levelerAmount, 35},
            {P::satType, kHard}, {P::satDrive, 25}, {P::doublerOn, 1}, {P::doublerAmount, 12},
            {P::delayNote, kDottedEighth}, {P::delayMix, 7}, {P::delayFeedback, 20}, {P::delayTone, 35}, {P::delayDuck, 60},
            {P::reverbType, kPlate}, {P::reverbDecay, 1.0f}, {P::reverbMix, 10}, {P::reverbPreDelay, 15}, {P::reverbTone, 40}}),
        make("ballad", "Spacious Ballad", "Ferah ve duygusal; nefes alan dinamik, uzun ve geri çekilen hall.", {
            {P::tuneOn, 1}, {P::tuneSpeed, 80}, {P::tuneHumanize, 60},
            {P::eqLowCut, 80}, {P::eqBodyGain, 0.5f}, {P::eqMudGain, -2}, {P::eqPresenceGain, 1}, {P::eqAirGain, 2.5f},
            {P::deessAmount, 60}, {P::compThreshold, -22}, {P::compRatio, 2.5f}, {P::compAttack, 20}, {P::compRelease, 180}, {P::levelerAmount, 45},
            {P::satType, kTube}, {P::satDrive, 12}, {P::doublerOn, 0},
            {P::delayNote, kQuarter}, {P::delayMix, 8}, {P::delayFeedback, 25}, {P::delayTone, 40}, {P::delayDuck, 60},
            {P::reverbType, kHall}, {P::reverbDecay, 3.5f}, {P::reverbMix, 30}, {P::reverbPreDelay, 60}, {P::reverbTone, 50}, {P::reverbDuck, 60}}),
        make("podcast", "Clean Podcast", "Doğal ve anlaşılır konuşma sesi; efekt yok, seviye sabit.", {
            {P::tuneOn, 0}, {P::gateOn, 1}, {P::gateRange, 10}, {P::gateRelease, 300},
            {P::eqLowCut, 90}, {P::eqBodyGain, 0.5f}, {P::eqMudGain, -2}, {P::eqPresenceGain, 1.5f}, {P::eqAirGain, 1},
            {P::deessAmount, 60}, {P::compThreshold, -22}, {P::compRatio, 3}, {P::compAttack, 10}, {P::compRelease, 150}, {P::levelerAmount, 60},
            {P::satOn, 0}, {P::doublerOn, 0}, {P::delayOn, 0}, {P::reverbOn, 0}}),
    };
}

} // namespace

// Makeup that restores about 70 % of the static reduction of a phrase sitting at -14 dBFS (a vocal at the
// -18 dBFS RMS working level). It gives the default 3 dB for the default threshold and ratio.
float estimatedMakeup(const ParamValues& v)
{
    constexpr float phraseLevelDb = -14.0f, restored = 0.7f;
    const float over = std::max(0.0f, phraseLevelDb - v.get(P::compThreshold));
    return std::round(over * (1.0f - 1.0f / v.get(P::compRatio)) * restored * 10.0f) / 10.0f;
}

const std::vector<Style>& styles()
{
    static const std::vector<Style> all = build();
    return all;
}

const Style* findStyle(std::string_view id)
{
    for (const auto& s : styles())
        if (id == s.id) return &s;
    return nullptr;
}

bool isCalibration(ParamId id)
{
    switch (id) {
        case P::inputGain: case P::outputGain: case P::tuneKey: case P::tuneScale: case P::tuneRange:
        case P::tuneLatency: case P::tuneReference: case P::gateThreshold: case P::limiterCeiling: return true;
        default: return false;
    }
}

ParamValues keepCalibration(const ParamValues& target, const ParamValues& source)
{
    ParamValues out = target;
    for (const auto& p : kParams)
        if (isCalibration(p.id)) out = out.with(p.id, source.get(p.id));
    return out;
}

} // namespace nefes
