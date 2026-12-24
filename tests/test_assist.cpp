// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "assist/Interpreter.h"
#include "assist/Styles.h"
#include "assist/Vocabulary.h"

#include <gtest/gtest.h>

#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <vector>

using namespace nefes;
using P = ParamId;

namespace {

const VocalAnalysis kNoAnalysis {};

AssistResult ask(const char* text, const ParamValues& from = defaultValues())
{
    return interpret(text, from, kNoAnalysis);
}

const Style& styleOf(const std::string& id)
{
    for (const auto& s : styles())
        if (id == s.id) return s;
    ADD_FAILURE() << "no style " << id;
    return styles().front();
}

void expectLegal(const ParamValues& values, const std::string& what)
{
    for (const auto& p : kParams) {
        const float x = values.get(p.id);
        EXPECT_TRUE(std::isfinite(x)) << what << " " << p.key;
        EXPECT_GE(x, p.min) << what << " " << p.key;
        EXPECT_LE(x, p.max) << what << " " << p.key;
        if (p.kind != ParamKind::continuous) { EXPECT_EQ(x, std::round(x)) << what << " " << p.key; }
    }
}

// Everything switched on, with room to move both ways.
ParamValues busy()
{
    return defaultValues().with(P::tuneOn, 1).with(P::tuneKey, 9).with(P::tuneScale, 2).with(P::doublerOn, 1)
        .with(P::gateOn, 1).with(P::reverbMix, 20).with(P::delayMix, 20).with(P::eqHighCut, 12000);
}

struct Phrase { const char* text; const char* style; };
struct KeyPhrase { const char* text; int key; int scale; };
enum class Way { up, down, on, off, same };
struct EditPhrase { const char* text; ParamId id; Way way; };
struct ValuePhrase { const char* text; ParamId id; float value; };

} // namespace

// ---------------------------------------------------------------- styles

TEST(Styles, ThereAreTenUniqueLegalStyles)
{
    std::set<std::string> ids;
    for (const auto& s : styles()) {
        ids.insert(s.id);
        EXPECT_FALSE(std::string(s.name).empty());
        EXPECT_FALSE(std::string(s.descriptionTr).empty());
        EXPECT_EQ(std::string(s.descriptionTr).find('\n'), std::string::npos);
        expectLegal(s.values, s.id);
    }
    EXPECT_EQ(styles().size(), 10u);
    EXPECT_EQ(ids.size(), 10u);
}

TEST(Vocabulary, ConceptTableIsInOrder)
{
    for (int i = 0; i < static_cast<int>(vocab::ConceptId::count); ++i)
        EXPECT_EQ(static_cast<int>(vocab::concept_(static_cast<vocab::ConceptId>(i)).id), i);
}

TEST(Styles, FollowTheMixTable)
{
    const auto check = [](const char* id, std::vector<std::pair<ParamId, float>> want) {
        for (auto [param, value] : want)
            EXPECT_FLOAT_EQ(styleOf(id).values.get(param), value) << id << " " << info(param).key;
    };
    check("dark-trap", {{P::tuneOn, 1}, {P::tuneSpeed, 10}, {P::eqAirGain, -2}, {P::eqHighCut, 11000}, {P::satType, 0},
                        {P::satDrive, 30}, {P::reverbType, 1}, {P::reverbDecay, 3.2f}, {P::reverbMix, 22}, {P::delayNote, 6}, {P::delayMix, 14}});
    check("bright-pop", {{P::tuneOn, 1}, {P::tuneSpeed, 30}, {P::eqMudGain, -3}, {P::eqPresenceGain, 2}, {P::eqAirGain, 4},
                         {P::compRatio, 4}, {P::levelerAmount, 45}, {P::reverbType, 0}, {P::reverbDecay, 1.4f}, {P::reverbMix, 12}});
    check("melodic-rap", {{P::tuneOn, 1}, {P::tuneSpeed, 0}, {P::tuneHumanize, 0}, {P::compAttack, 3}, {P::eqAirGain, 3},
                          {P::doublerOn, 1}, {P::doublerAmount, 25}, {P::delayNote, 5}, {P::delayMix, 14}});
    check("intimate-rnb", {{P::tuneSpeed, 60}, {P::tuneHumanize, 50}, {P::eqBodyGain, 1.5f}, {P::compRatio, 2.5f}, {P::compAttack, 15},
                           {P::satType, 1}, {P::satDrive, 15}, {P::reverbDecay, 1.8f}, {P::reverbMix, 14}, {P::deessAmount, 70}});
    check("raw-rap", {{P::tuneOn, 0}, {P::compRatio, 5}, {P::compAttack, 12}, {P::eqPresenceGain, 2}, {P::satDrive, 35},
                      {P::delayOn, 0}, {P::reverbType, 2}, {P::reverbDecay, 0.4f}, {P::reverbMix, 6}});
    check("lofi", {{P::eqLowCut, 250}, {P::eqHighCut, 4500}, {P::satDrive, 60}, {P::eqAirGain, 0}, {P::reverbType, 2},
                   {P::reverbDecay, 0.6f}, {P::reverbMix, 10}, {P::delayTone, 20}});
    check("arabesk", {{P::tuneOn, 1}, {P::tuneSpeed, 120}, {P::tuneAmount, 40}, {P::tuneHumanize, 70}, {P::eqPresenceGain, 2}, {P::levelerAmount, 50},
                      {P::reverbType, 1}, {P::reverbDecay, 2.8f}, {P::reverbMix, 20}, {P::delayNote, 5}, {P::delayMix, 16}, {P::delayFeedback, 35}});
    check("drill", {{P::tuneOn, 0}, {P::eqLowCut, 110}, {P::eqMudGain, -3}, {P::compRatio, 6}, {P::compAttack, 4},
                    {P::satType, 2}, {P::satDrive, 20}, {P::delayNote, 3}, {P::delayMix, 7}});
    check("ballad", {{P::tuneSpeed, 80}, {P::tuneHumanize, 60}, {P::compRatio, 2.5f}, {P::compAttack, 20}, {P::levelerAmount, 45},
                     {P::reverbType, 1}, {P::reverbDecay, 3.5f}, {P::reverbMix, 22}, {P::reverbPreDelay, 60}, {P::reverbDuck, 35}});
    check("podcast", {{P::tuneOn, 0}, {P::delayOn, 0}, {P::reverbOn, 0}, {P::satOn, 0}, {P::eqLowCut, 90}, {P::eqMudGain, -2},
                      {P::compRatio, 3}, {P::levelerAmount, 60}, {P::gateOn, 1}, {P::gateRange, 10}, {P::deessAmount, 60}});
}

TEST(Styles, DeEssingAndCompressionFollowTheMeasurements)
{
    const std::vector<std::pair<const char*, float>> deEss {
        {"bright-pop", 70}, {"melodic-rap", 70}, {"drill", 70}, {"intimate-rnb", 70}, {"arabesk", 60}, {"ballad", 60},
        {"podcast", 60}, {"dark-trap", 55}, {"raw-rap", 55}, {"lofi", 20}};
    for (auto [id, amount] : deEss) EXPECT_FLOAT_EQ(styleOf(id).values.get(P::deessAmount), amount) << id;
    for (const char* id : {"drill", "raw-rap", "melodic-rap"}) EXPECT_FLOAT_EQ(styleOf(id).values.get(P::compThreshold), -24) << id;
    for (const auto& s : styles()) EXPECT_FLOAT_EQ(s.values.get(P::deessFreq), info(P::deessFreq).def) << s.id;
}

TEST(Interpret, FindsStylesByGenreMoodAndArtist)
{
    const std::vector<Phrase> phrases {
        {"bana travis scott gibi vokal yap", "dark-trap"},
        {"TRAVİS SCOTT GİBİ OLSUN", "dark-trap"},
        {"Travis Scott'ın vokali gibi", "dark-trap"},
        {"trawis scot tarzı bişey", "dark-trap"},
        {"karanlık atmosferik trap", "dark-trap"},
        {"karanlik trap vokali", "dark-trap"},
        {"make me sound like Ariana Grande", "bright-pop"},
        {"parlak pop vokal istiyorum", "bright-pop"},
        {"Tarkan gibi", "bright-pop"},
        {"melodik rap yap", "melodic-rap"},
        {"T-Pain style", "melodic-rap"},
        {"lvbel c5 gibi", "melodic-rap"},
        {"Future gibi olsun", "melodic-rap"},
        {"R&B vokal", "intimate-rnb"},
        {"rnb tarzında", "intimate-rnb"},
        {"SZA gibi", "intimate-rnb"},
        {"boom-bap", "raw-rap"},
        {"Ceza gibi rap vokali", "raw-rap"},
        {"Kendrick Lamar tarzı", "raw-rap"},
        {"lo-fi yap", "lofi"},
        {"lofi bir vokal", "lofi"},
        {"arabesk rap", "arabesk"},
        {"Müslüm Gürses gibi", "arabesk"},
        {"muslum gurses gibi yap", "arabesk"},
        {"uk drill vokali", "drill"},
        {"Pop Smoke gibi", "drill"},
        {"duygusal balad", "ballad"},
        {"Sezen Aksu gibi", "ballad"},
        {"podcast için temiz ses", "podcast"},
        {"youtube seslendirmesi", "podcast"},
        {"trap değil pop olsun", "bright-pop"},
        {"not trap, drill please", "drill"},
    };
    for (const auto& p : phrases) {
        const auto r = ask(p.text);
        EXPECT_TRUE(r.understood) << p.text;
        EXPECT_EQ(r.styleId, p.style) << p.text;
        EXPECT_FALSE(r.messageTr.empty());
        expectLegal(r.values, p.text);
    }
}

TEST(Interpret, ArtistMessageIsADirectionNotAClaim)
{
    const auto r = ask("travis scott gibi");
    EXPECT_NE(r.messageTr.find("esinlenen"), std::string::npos) << r.messageTr;
    EXPECT_EQ(r.messageTr.find("Travis"), std::string::npos) << r.messageTr;
    EXPECT_NE(r.messageTr.find("gerçek ayarları değil"), std::string::npos) << r.messageTr;
}

TEST(Interpret, AsksForTheKeyOnlyWhenItIsUnknown)
{
    EXPECT_NE(ask("melodik rap").messageTr.find("C# minör"), std::string::npos);
    EXPECT_EQ(ask("melodik rap, la minör").messageTr.find("C# minör"), std::string::npos);
}

// ---------------------------------------------------------------- keys

TEST(Interpret, ReadsKeysAndScales)
{
    const std::vector<KeyPhrase> phrases {
        {"C# minör", 1, 2}, {"c# minor", 1, 2}, {"Cm", 0, 2}, {"C#m", 1, 2}, {"Am", 9, 2}, {"La minör", 9, 2},
        {"do diyez minör", 1, 2}, {"DO DİYEZ MİNÖR", 1, 2}, {"F sharp major", 6, 1}, {"si bemol majör", 10, 1},
        {"Bb major", 10, 1}, {"Bbm", 10, 2}, {"F♯ minor", 6, 2}, {"sol minörde söylüyorum", 7, 2},
        {"şarkı re minör", 2, 2}, {"key of G", 7, 1}, {"A harmonic minor", 9, 3}, {"la harmonik minör", 9, 3},
        {"E minor pentatonic", 4, 5}, {"re doryan", 2, 6}, {"mi frigyen", 4, 7}, {"in A minor please", 9, 2},
        {"ton fa minör", 5, 2}, {"laminör", 9, 2}, {"C minör değil A minör", 9, 2}, {"mi bemol majör yap", 3, 1},
        {"tonu C#'a al, minör", 1, 2},
    };
    for (const auto& p : phrases) {
        const auto r = ask(p.text);
        EXPECT_TRUE(r.understood) << p.text;
        EXPECT_EQ(r.values.index(P::tuneKey), p.key) << p.text;
        EXPECT_EQ(r.values.index(P::tuneScale), p.scale) << p.text;
        EXPECT_TRUE(r.values.on(P::tuneOn)) << p.text;
    }
}

TEST(Interpret, KeyDoesNotForceTuneOnAgainstTheUser)
{
    for (const char* text : {"C# minör ama autotune olmasın", "autotune kapalı, la minör", "Cm, no autotune"}) {
        const auto r = ask(text);
        EXPECT_FALSE(r.values.on(P::tuneOn)) << text;
        EXPECT_EQ(r.values.index(P::tuneScale), 2) << text;
    }
}

TEST(Interpret, OrdinaryWordsAreNotKeys)
{
    for (const char* text : {"hadi la bi reverb ekle", "bu iyi mi reverb artır", "do it with more reverb", "si no more delay",
                             "add a reverb", "a bit more reverb", "make a minor tweak to the reverb, more reverb",
                             "I am recording, add delay", "emin değilim ama reverb azalt", "mikrofona 10 cm uzaktan söyledim, reverb azalt",
                             "output 3 db artır", "do major changes, more reverb", "give me a major reverb boost",
                             "bu minör mü majör mü bilmiyorum, reverb azalt", "saat 3 AM, reverb azalt"}) {
        const auto r = ask(text, busy());
        EXPECT_EQ(r.values.index(P::tuneKey), 9) << text;
        EXPECT_EQ(r.values.index(P::tuneScale), 2) << text;
    }
}

TEST(Interpret, KeyWithoutScaleAsksInsteadOfGuessing)
{
    const auto r = ask("ton C#");
    EXPECT_TRUE(r.understood);
    EXPECT_EQ(r.values.index(P::tuneKey), 1);
    EXPECT_EQ(r.values.index(P::tuneScale), 0);
    EXPECT_FALSE(r.values.on(P::tuneOn));
    EXPECT_NE(r.messageTr.find("minör mü majör mü"), std::string::npos) << r.messageTr;
}

// ---------------------------------------------------------------- edits

TEST(Interpret, RelativeAndSwitchEdits)
{
    const std::vector<EditPhrase> phrases {
        {"biraz daha karanlık", P::eqAirGain, Way::down}, {"biraz daha karanlik olsun", P::eqHighCut, Way::down},
        {"KARANLIK YAP", P::eqAirGain, Way::down}, {"daha parlak", P::eqAirGain, Way::up},
        {"way brighter", P::eqAirGain, Way::up}, {"too bright", P::eqAirGain, Way::down},
        {"vokal çok karanlık", P::eqAirGain, Way::up}, {"çok karanlık yap", P::eqAirGain, Way::down},
        {"çok daha karanlık", P::eqAirGain, Way::down}, {"çok karanlık olmasın", P::eqAirGain, Way::up},
        {"daha sıcak", P::eqBodyGain, Way::up}, {"make it warmer", P::eqBodyGain, Way::up},
        {"sesi biraz incelt", P::eqBodyGain, Way::down}, {"thinner please", P::eqBodyGain, Way::down},
        {"daha net olsun", P::eqMudGain, Way::down}, {"clearer", P::eqPresenceGain, Way::up},
        {"vokal boğuk geliyor", P::eqMudGain, Way::down}, {"boğukluğu al", P::eqMudGain, Way::down},
        {"reverbü azalt", P::reverbMix, Way::down}, {"reverb'ü biraz artır", P::reverbMix, Way::up},
        {"revreb azalt", P::reverbMix, Way::down}, {"daha az reverb", P::reverbMix, Way::down},
        {"a bit more reverb", P::reverbMix, Way::up}, {"too much reverb", P::reverbMix, Way::down},
        {"reverb çok fazla", P::reverbMix, Way::down}, {"reverb çok fazla, azalt", P::reverbMix, Way::down},
        {"çok reverb olmasın", P::reverbMix, Way::down}, {"reverb kapat", P::reverbOn, Way::off},
        {"reverbsüz", P::reverbOn, Way::off}, {"reverb istemiyorum", P::reverbOn, Way::off},
        {"without reverb", P::reverbOn, Way::off}, {"yankıyı azalt", P::delayMix, Way::down},
        {"biraz eko ekle", P::delayMix, Way::up}, {"no delay", P::delayOn, Way::off},
        {"turn off the delay", P::delayOn, Way::off}, {"don't add delay", P::delayOn, Way::off},
        {"delayi kapatma", P::delayOn, Way::same}, {"reverbe dokunma", P::reverbMix, Way::same},
        {"autotune olmasın", P::tuneOn, Way::off}, {"oto tune kapat", P::tuneOn, Way::off},
        {"autotune'u artır", P::tuneSpeed, Way::down}, {"daha az autotune", P::tuneSpeed, Way::up},
        {"daha robotik", P::tuneSpeed, Way::down}, {"çok robotik olmasın", P::tuneSpeed, Way::up},
        {"kompresörü artır", P::compRatio, Way::up}, {"less compression", P::compRatio, Way::down},
        {"daha fazla saturasyon", P::satDrive, Way::up}, {"distortion azalt", P::satDrive, Way::down},
        {"s'leri azalt", P::deessAmount, Way::up}, {"more de-ess", P::deessAmount, Way::up},
        {"de-esser kapat", P::deessOn, Way::off}, {"daha geniş", P::doublerWidth, Way::up},
        {"make it wider", P::doublerAmount, Way::up}, {"daha kuru", P::reverbMix, Way::down},
        {"drier", P::delayMix, Way::down}, {"too dry", P::reverbMix, Way::up},
        {"vokali öne çıkar", P::reverbMix, Way::down}, {"closer", P::eqPresenceGain, Way::up},
        {"daha uzak", P::reverbMix, Way::up}, {"further away", P::reverbMix, Way::up},
        {"louder", P::outputGain, Way::up}, {"sesi aç", P::outputGain, Way::up},
        {"sesi biraz kıs", P::outputGain, Way::down}, {"quieter", P::outputGain, Way::down},
        {"gate kapat", P::gateOn, Way::off}, {"doubler off", P::doublerOn, Way::off},
        {"limiteri kapat", P::limiterOn, Way::off}, {"saturation'ı kaldır", P::satOn, Way::off},
        {"eq kapat", P::eqOn, Way::off}, {"kompresör kapansın", P::compOn, Way::off},
        {"vokali biraz daha geriye al", P::reverbMix, Way::up}, {"vokal arkada kalıyor", P::reverbMix, Way::down},
        {"vokal müziğin altında kalıyor", P::eqPresenceGain, Way::up}, {"reverb biraz daha uzun olsun", P::reverbDecay, Way::up},
        {"autotune çok belli oluyor", P::tuneSpeed, Way::up}, 
        {"hafif autotune", P::tuneSpeed, Way::up}, {"autotune sert olsun", P::tuneSpeed, Way::down},
        {"autotune çok sert olmasın", P::tuneSpeed, Way::up}, {"reverb daha koyu olsun", P::reverbTone, Way::down},
        {"reverb daha koyu olsun", P::eqAirGain, Way::same}, {"hafif reverb", P::reverbMix, Way::down},
        {"reverb çok az gelsin", P::reverbMix, Way::down}, {"bütün efektleri kapat", P::reverbOn, Way::off},
        {"bütün efektleri kapat", P::delayOn, Way::off}, {"nefeslerim çok duyuluyor", P::gateThreshold, Way::up},
        {"reverbü al", P::reverbOn, Way::off}, {"harsh geliyor", P::eqPresenceGain, Way::down},
        {"yarın kayıt var, reverb azalt", P::reverbMix, Way::down},
    };
    const auto from = busy();
    for (const auto& p : phrases) {
        const auto r = ask(p.text, from);
        const float before = from.get(p.id), after = r.values.get(p.id);
        EXPECT_TRUE(r.understood) << p.text;
        EXPECT_TRUE(r.styleId.empty()) << p.text;
        switch (p.way) {
            case Way::up: EXPECT_GT(after, before) << p.text; break;
            case Way::down: EXPECT_LT(after, before) << p.text; break;
            case Way::on: EXPECT_EQ(after, 1.0f) << p.text; break;
            case Way::off: EXPECT_EQ(after, 0.0f) << p.text; break;
            case Way::same: EXPECT_EQ(after, before) << p.text; break;
        }
        expectLegal(r.values, p.text);
    }
}

TEST(Interpret, SwitchesModulesOn)
{
    ParamValues allOff = defaultValues();
    for (auto id : {P::tuneOn, P::gateOn, P::eqOn, P::deessOn, P::compOn, P::satOn, P::doublerOn, P::delayOn, P::reverbOn, P::limiterOn})
        allOff = allOff.with(id, 0);
    const std::vector<EditPhrase> phrases {
        {"autotune aç", P::tuneOn, Way::on}, {"gate'i aç", P::gateOn, Way::on}, {"eq aç", P::eqOn, Way::on},
        {"de-esser olsun", P::deessOn, Way::on}, {"add compression", P::compOn, Way::on}, {"saturasyon ekle", P::satOn, Way::on},
        {"doubler aç", P::doublerOn, Way::on}, {"turn on the delay", P::delayOn, Way::on}, {"biraz reverb", P::reverbOn, Way::on},
        {"reverb on", P::reverbOn, Way::on}, {"limiter aç", P::limiterOn, Way::on}, {"arkadaki gürültüyü temizle", P::gateOn, Way::on},
    };
    for (const auto& p : phrases)
        EXPECT_TRUE(ask(p.text, allOff).values.on(p.id)) << p.text;
}

TEST(Interpret, DirectValues)
{
    const std::vector<ValuePhrase> phrases {
        {"reverb %20", P::reverbMix, 20}, {"reverb 35%", P::reverbMix, 35}, {"reverbü yüzde 30 yap", P::reverbMix, 30},
        {"reverbü %10'a düşür", P::reverbMix, 10}, {"reverb'ü %50 azalt", P::reverbMix, 10}, {"retune 0", P::tuneSpeed, 0},
        {"retune speed 40 ms", P::tuneSpeed, 40}, {"120 ms delay", P::delayTime, 120}, {"120ms delay", P::delaySync, 0},
        {"1/8 delay", P::delayNote, 2}, {"1/4 noktalı delay", P::delayNote, 6}, {"reverb 2,5 saniye", P::reverbDecay, 2.5f},
        {"low cut 100 hz", P::eqLowCut, 100}, {"high cut 8 kHz", P::eqHighCut, 8000}, {"output -3 dB", P::outputGain, -3},
        {"ratio 4:1", P::compRatio, 4}, {"attack 5 ms", P::compAttack, 5}, {"reverb %900", P::reverbMix, 100},
        {"formant -2", P::tuneFormant, -2}, {"hall reverb", P::reverbType, 1}, {"tape saturation", P::satType, 0},
    };
    for (const auto& p : phrases)
        EXPECT_FLOAT_EQ(ask(p.text, busy()).values.get(p.id), p.value) << p.text;
    const auto two = ask("reverb %20 delay %10", busy()).values;
    EXPECT_FLOAT_EQ(two.get(P::reverbMix), 20);
    EXPECT_FLOAT_EQ(two.get(P::delayMix), 10);
}

TEST(Interpret, StrengthWordsScaleTheEdit)
{
    const auto air = [](const char* t) { return ask(t).values.get(P::eqAirGain); };
    EXPECT_GT(air("biraz daha karanlık"), air("daha karanlık"));
    EXPECT_GT(air("daha karanlık"), air("çok daha karanlık"));
    EXPECT_LT(air("a bit brighter"), air("way brighter"));
}

TEST(Interpret, CombinesSeveralRequests)
{
    const auto trap = styleOf("dark-trap").values;
    auto v = ask("travis scott gibi ama autotune olmasın, reverb biraz az, C# minör").values;
    EXPECT_FALSE(v.on(P::tuneOn));
    EXPECT_EQ(v.index(P::tuneKey), 1);
    EXPECT_LT(v.get(P::reverbMix), trap.get(P::reverbMix));
    EXPECT_FLOAT_EQ(v.get(P::satDrive), trap.get(P::satDrive));

    v = ask("biraz daha karanlık, C# minör").values;
    EXPECT_LT(v.get(P::eqAirGain), 0);
    EXPECT_EQ(v.index(P::tuneKey), 1);

    v = ask("reverb ve delay kapat", busy()).values;
    EXPECT_FALSE(v.on(P::reverbOn) || v.on(P::delayOn));
    v = ask("no reverb or delay", busy()).values;
    EXPECT_FALSE(v.on(P::reverbOn) || v.on(P::delayOn));

    v = ask("reverbü azalt delayi artır", busy()).values;
    EXPECT_LT(v.get(P::reverbMix), 20);
    EXPECT_GT(v.get(P::delayMix), 20);
    v = ask("more reverb less delay", busy()).values;
    EXPECT_GT(v.get(P::reverbMix), 20);
    EXPECT_LT(v.get(P::delayMix), 20);

    v = ask("trap gibi yap ama reverbe dokunma", busy()).values;
    EXPECT_FLOAT_EQ(v.get(P::reverbMix), 20);
    EXPECT_FLOAT_EQ(v.get(P::satDrive), trap.get(P::satDrive));

    v = ask("trap reverbsüz").values;
    EXPECT_FALSE(v.on(P::reverbOn));
    EXPECT_FLOAT_EQ(v.get(P::satDrive), trap.get(P::satDrive));
}

// ---------------------------------------------------------------- calibration

TEST(Interpret, StyleKeepsCalibration)
{
    const std::vector<std::pair<ParamId, float>> calibration {
        {P::inputGain, 5}, {P::outputGain, -2}, {P::tuneKey, 7}, {P::tuneScale, 3},
        {P::tuneRange, 2}, {P::tuneLatency, 1}, {P::tuneReference, 442}, {P::gateThreshold, -61}, {P::limiterCeiling, -3}};
    auto from = defaultValues();
    for (auto [id, value] : calibration) from = from.with(id, value);
    for (const char* text : {"trap", "pop", "melodik rap", "rnb", "boom bap", "lofi", "arabesk", "drill", "balad", "podcast", "ayarları sıfırla"}) {
        const auto r = ask(text, from);
        EXPECT_TRUE(r.understood) << text;
        for (auto [id, value] : calibration) EXPECT_FLOAT_EQ(r.values.get(id), value) << text << " " << info(id).key;
    }
    const auto named = ask("trap ama output -6 dB", from);
    EXPECT_FLOAT_EQ(named.values.get(P::outputGain), -6);
}

TEST(Interpret, StyleRequestLeavesManualLevelsAlone)
{
    const VocalAnalysis a {-30, -14, -75, 150, 0, 0, 0, true};
    const auto from = defaultValues().with(P::inputGain, 3).with(P::gateThreshold, -44);
    for (const char* text : {"trap", "podcast", "drake gibi"}) {
        const auto v = interpret(text, from, a).values;
        for (const auto& p : kParams)
            if (isCalibration(p.id)) { EXPECT_FLOAT_EQ(v.get(p.id), from.get(p.id)) << text << " " << p.key; }
    }
}

TEST(Interpret, NoisyRecordingIsTreatedGently)
{
    const VocalAnalysis noisy {-25, -12, -50, 150, 0, 0, 0, true};
    for (const char* text : {"podcast", "pop"}) {
        const auto r = interpret(text, defaultValues(), noisy);
        EXPECT_TRUE(r.values.on(P::gateOn)) << text;
        EXPECT_LE(r.values.get(P::gateRange), 12) << text;
        EXPECT_FLOAT_EQ(r.values.get(P::gateRelease), 250) << text;
        EXPECT_LE(r.values.get(P::levelerAmount), 30) << text;
        EXPECT_NE(r.messageTr.find("gürültü"), std::string::npos) << r.messageTr;
    }
    EXPECT_FALSE(interpret("pop, gate kapat", defaultValues(), noisy).values.on(P::gateOn));
}

TEST(Interpret, AnalysisNudgesDeEssAndMud)
{
    const auto base = styleOf("bright-pop").values;
    const auto fitted = [](float sibilanceDb, float mud) {
        return interpret("pop", defaultValues(), {-20, -8, -80, 200, sibilanceDb, mud, 0.01f, true}).values;
    };
    const float deEss = base.get(P::deessAmount), mudGain = base.get(P::eqMudGain);
    EXPECT_GT(fitted(-3, 0.3f).get(P::deessAmount), deEss);
    EXPECT_GT(fitted(2, 0.3f).get(P::deessAmount), fitted(-4, 0.3f).get(P::deessAmount));
    EXPECT_LE(fitted(12, 0.3f).get(P::deessAmount), deEss + 20);
    for (float normal : {-7.0f, -10.0f, -14.0f, -15.0f, 0.0f}) EXPECT_FLOAT_EQ(fitted(normal, 0.3f).get(P::deessAmount), deEss) << normal;
    EXPECT_LT(fitted(-22, 0.3f).get(P::deessAmount), deEss);
    EXPECT_FLOAT_EQ(fitted(-10, 0.3f).get(P::eqMudGain), mudGain);
    EXPECT_LT(fitted(-10, 0.65f).get(P::eqMudGain), mudGain);
    EXPECT_GE(fitted(-10, 0.95f).get(P::eqMudGain), mudGain - 3);
}

TEST(Calibrate, SetsOnlyLevels)
{
    const auto from = defaultValues().with(P::gateRange, 40).with(P::levelerAmount, 60);
    const auto clean = calibrate(from, {-30, -20, -75, 150, 3, 0.9f, 0, true});
    EXPECT_TRUE(clean.understood);
    EXPECT_TRUE(clean.styleId.empty());
    EXPECT_EQ(clean.values.v, from.with(P::inputGain, 12).with(P::gateThreshold, -55).v);

    const auto noisy = calibrate(from, {-30, -20, -55, 150, 0, 0, 0, true});
    EXPECT_EQ(noisy.values.v, from.with(P::inputGain, 12).with(P::gateThreshold, -35).with(P::gateOn, 1).with(P::gateRange, 12)
                                  .with(P::gateRelease, 250).with(P::levelerAmount, 30).v);
    EXPECT_NE(noisy.messageTr.find("gürültü"), std::string::npos);

    for (auto analysis : {kNoAnalysis, VocalAnalysis {-std::numeric_limits<float>::infinity(), -10, -70, 0, 0, 0, 0, true}}) {
        const auto invalid = calibrate(from, analysis);
        EXPECT_FALSE(invalid.understood);
        EXPECT_EQ(invalid.values.v, from.v);
        EXPECT_FALSE(invalid.messageTr.empty());
    }
}

TEST(Calibrate, PeaksMayReachMinusOne)
{
    EXPECT_FLOAT_EQ(calibrate(defaultValues(), {-29.4f, -12.8f, -75, 0, 0, 0, 0, true}).values.get(P::inputGain), 11.4f);
    EXPECT_FLOAT_EQ(calibrate(defaultValues(), {-29, -9, -75, 0, 0, 0, 0, true}).values.get(P::inputGain), 8);
}

TEST(Calibrate, GateNeverSitsInsideTheVoice)
{
    const auto v = calibrate(defaultValues(), {-30, -18, -36, 0, 0, 0, 0, true}).values;
    EXPECT_LE(v.get(P::gateThreshold), -18 - 12);
}

// ---------------------------------------------------------------- requests checked by ear and by measurement

TEST(Interpret, SSoundsAreNotTheVoice)
{
    for (const char* text : {"s harfleri çok sert", "s ler çok parlak", "s'ler çok parlak", "the s sounds are too harsh", "esses are harsh",
                             "sslar rahatsız ediyor", "s harfleri keskin", "s sesleri çok bright", "make the esses less harsh", "sert s harfleri var",
                             "s harfleri çok sert olmasın", "s sounds are too sharp", "s harfleri daha yumuşak olsun", "s'leri yumuşat", "s'ler çok yüksek"}) {
        const auto from = busy();
        const auto r = ask(text, from);
        EXPECT_TRUE(r.understood) << text;
        EXPECT_GT(r.values.get(P::deessAmount), from.get(P::deessAmount)) << text;
        EXPECT_EQ(r.values.with(P::deessAmount, from.get(P::deessAmount)).v, from.v) << text;
    }
    // A verb closes the topic: the second half is about the voice again.
    const auto both = ask("s harflerini azalt daha parlak yap", busy()).values;
    EXPECT_GT(both.get(P::deessAmount), busy().get(P::deessAmount));
    EXPECT_GT(both.get(P::eqAirGain), 0);
    EXPECT_LT(ask("s'ler çok boğuk", busy()).values.get(P::deessAmount), busy().get(P::deessAmount));
}

TEST(Interpret, BreathsNeedAGateNearTheVoice)
{
    for (const char* text : {"nefes sesleri çok fazla", "nefeslerim çok duyuluyor", "nefesler çok yüksek", "breaths are too loud", "nefes seslerini azalt"}) {
        const auto v = ask(text).values;
        EXPECT_TRUE(v.on(P::gateOn)) << text;
        EXPECT_FLOAT_EQ(v.get(P::gateThreshold), -28) << text;
        EXPECT_FLOAT_EQ(v.get(P::gateRange), 8) << text;
        EXPECT_FLOAT_EQ(v.get(P::outputGain), 0) << text;
    }
    // Relative to the measured voice: -24 dBFS after the input gain.
    const VocalAnalysis quiet {-30, -10, -80, 150, 0, 0, 0, true};
    EXPECT_FLOAT_EQ(interpret("nefes sesleri çok fazla", defaultValues().with(P::inputGain, 6), quiet).values.get(P::gateThreshold), -34);
    const auto once = ask("nefes sesleri çok fazla").values;
    EXPECT_GT(ask("nefes sesleri çok fazla", once).values.get(P::gateRange), 8);
}

TEST(Interpret, EditsAreLargeEnoughToHear)
{
    const auto from = busy().with(P::eqHighCut, 20000);
    auto v = ask("daha karanlık", from).values;
    EXPECT_NEAR(v.get(P::eqAirGain), -3.5f, 0.01f);
    EXPECT_NEAR(v.get(P::eqPresenceGain), -1.2f, 0.01f);
    EXPECT_NEAR(v.get(P::eqHighCut), 16000 / 1.35f, 1);
    EXPECT_NEAR(ask("daha karanlık", from.with(P::eqHighCut, 11000)).values.get(P::eqHighCut), 11000 / 1.35f, 1);

    v = ask("daha geniş", from).values;
    EXPECT_FLOAT_EQ(v.get(P::doublerAmount), 45);
    v = ask("sesim boğuk", from).values;
    EXPECT_FLOAT_EQ(v.get(P::eqMudGain), -2.5f);
    EXPECT_FLOAT_EQ(v.get(P::eqPresenceGain), 2);
    v = ask("daha agresif", from).values;
    EXPECT_FLOAT_EQ(v.get(P::compThreshold), from.get(P::compThreshold) - 3);
    EXPECT_GT(v.get(P::compMakeup), from.get(P::compMakeup));
    EXPECT_GT(ask("daha dolu", from).values.get(P::eqBodyGain), 0);
    EXPECT_GT(ask("daha havalı", from).values.get(P::eqAirGain), 0);
    EXPECT_GT(ask("biraz daha havalı olsun", from).values.get(P::eqAirGain), 0);
}

TEST(Interpret, PlosivesRaiseTheLowCutOnly)
{
    for (const char* text : {"patlak p sesleri", "p harfleri patlıyor", "p'ler çok sert", "plosives are too loud", "patlamaları azalt", "p sesleri çok fazla"}) {
        const auto v = ask(text).values;
        EXPECT_GE(v.get(P::eqLowCut), 120) << text;
        EXPECT_LE(v.get(P::eqLowCut), 130) << text;
        EXPECT_EQ(v.with(P::eqLowCut, 80).v, defaultValues().v) << text;
    }
    EXPECT_GE(ask("patlak p sesleri", defaultValues().with(P::eqLowCut, 250)).values.get(P::eqLowCut), 250);
}

TEST(Interpret, HiddenTuneHasFloors)
{
    const auto hard = styleOf("melodic-rap").values;
    for (const char* text : {"autotune belli olmasın", "autotune hissedilmesin", "autotune çok belli oluyor", "doğal autotune"}) {
        const auto v = ask(text, hard).values;
        EXPECT_TRUE(v.on(P::tuneOn)) << text;
        EXPECT_GE(v.get(P::tuneSpeed), 60) << text;
        EXPECT_GE(v.get(P::tuneHumanize), 50) << text;
        EXPECT_LE(v.get(P::tuneAmount), 80) << text;
    }
}

TEST(Interpret, SaysWhenALimitIsReached)
{
    const auto r = ask("daha robotik", styleOf("melodic-rap").values);
    EXPECT_TRUE(r.understood);
    EXPECT_EQ(r.values.v, styleOf("melodic-rap").values.v);
    EXPECT_NE(r.messageTr.find("sınır"), std::string::npos) << r.messageTr;
    EXPECT_NE(ask("daha robotik").messageTr, r.messageTr);
}

TEST(Interpret, ThirdPersonWishes)
{
    const std::vector<EditPhrase> phrases {
        {"reverb azalsın", P::reverbMix, Way::down}, {"reverb biraz azalsın", P::reverbMix, Way::down}, {"reverb artsın", P::reverbMix, Way::up},
        {"delay kısılsın", P::delayMix, Way::down}, {"delay azaltılsın", P::delayMix, Way::down}, {"ses kısılsın", P::outputGain, Way::down},
        {"ses açılsın", P::outputGain, Way::up}, {"sesim yükselsin", P::outputGain, Way::up}, {"bas düşsün", P::eqBodyGain, Way::down},
        {"ses kısılsın reverb artsın", P::outputGain, Way::down}, {"ses kısılsın reverb artsın", P::reverbMix, Way::up},
        {"reverb kapansın", P::reverbOn, Way::off}, {"reverb gitsin", P::reverbOn, Way::off}, {"delay kaldırılsın", P::delayOn, Way::off},
        {"autotune kapatılsın", P::tuneOn, Way::off}, {"delay gelmesin", P::delayOn, Way::off}, {"daha çok delay gelsin", P::delayMix, Way::up},
        {"reverb azalmasın", P::reverbMix, Way::same}, {"reverb kapanmasın", P::reverbOn, Way::same},
        {"REVERB AZALSIN", P::reverbMix, Way::down}, {"reverb ve delay azalsın", P::reverbMix, Way::down},
    };
    const auto from = busy();
    for (const auto& p : phrases) {
        const auto r = ask(p.text, from);
        const float before = from.get(p.id), after = r.values.get(p.id);
        EXPECT_TRUE(r.understood) << p.text;
        if (p.way == Way::up) { EXPECT_GT(after, before) << p.text; }
        else if (p.way == Way::same) { EXPECT_EQ(after, before) << p.text; }
        else { EXPECT_LT(after, before) << p.text; }
    }
    const auto off = defaultValues().with(P::reverbOn, 0).with(P::delayOn, 0).with(P::doublerOn, 0);
    EXPECT_TRUE(ask("reverb gelsin", off).values.on(P::reverbOn));
    EXPECT_TRUE(ask("delay açılsın", off).values.on(P::delayOn));
    EXPECT_TRUE(ask("doubler eklensin", off).values.on(P::doublerOn));
}

TEST(Interpret, UnobtrusiveTuneStaysOn)
{
    for (const char* text : {"autotune belli olmasın", "autotune çok belli oluyor", "autotune hissedilmesin", "doğal autotune", "autotune fark edilmesin",
                             "autotune belli", "autotune çok belli olmasın", "autotune'u hissettirme", "autotune daha az belli olsun", "doğal bir autotune istiyorum",
                             "autotune çok hissediliyor", "autotune is too obvious", "natural autotune"}) {
        const auto r = ask(text, busy());
        EXPECT_TRUE(r.understood) << text;
        EXPECT_TRUE(r.values.on(P::tuneOn)) << text;
        EXPECT_GT(r.values.get(P::tuneSpeed), busy().get(P::tuneSpeed)) << text;
        EXPECT_GT(r.values.get(P::tuneHumanize), busy().get(P::tuneHumanize)) << text;
    }
    const auto fromOff = ask("doğal autotune", busy().with(P::tuneOn, 0)).values;
    EXPECT_TRUE(fromOff.on(P::tuneOn));
    EXPECT_GT(fromOff.get(P::tuneSpeed), 25);
    EXPECT_LT(ask("autotune belli olsun", busy()).values.get(P::tuneSpeed), 25);
    const auto reverb = ask("reverb çok belli olmasın", busy()).values;
    EXPECT_TRUE(reverb.on(P::reverbOn));
    EXPECT_LT(reverb.get(P::reverbMix), 20);
    const auto trap = ask("trap ama autotune belli olmasın").values;
    EXPECT_TRUE(trap.on(P::tuneOn));
    EXPECT_GT(trap.get(P::tuneSpeed), 10);
}

TEST(Interpret, LatencyMode)
{
    for (const char* text : {"canlı mod", "canlı moda geç", "düşük gecikme istiyorum", "live monitoring", "low latency please", "stüdyo modu olmasın"})
        EXPECT_EQ(ask(text).values.index(P::tuneLatency), 1) << text;
    const auto live = defaultValues().with(P::tuneLatency, 1);
    for (const char* text : {"stüdyo modu", "stüdyo moduna geç", "studio mode", "canlı modu kapat"})
        EXPECT_EQ(ask(text, live).values.index(P::tuneLatency), 0) << text;
    for (const char* text : {"daha canlı bir pop", "stüdyoda kaydettim, reverb azalt"})
        EXPECT_EQ(ask(text).values.index(P::tuneLatency), 0) << text;
}

TEST(Interpret, ReferencePitch)
{
    const std::vector<ValuePhrase> phrases {
        {"442 Hz", P::tuneReference, 442}, {"referans 442", P::tuneReference, 442}, {"C# minör, 432 hz", P::tuneReference, 432},
        {"reference 443 hz please", P::tuneReference, 443}, {"akort 441,5 hz", P::tuneReference, 441.5f},
        {"referansı 442 Hz'e al", P::tuneReference, 442},
        {"80 Hz low cut", P::tuneReference, 440}, {"low cut 435 hz", P::tuneReference, 440}, {"435 hz low cut", P::eqLowCut, 400},
        {"445 hz'i kıs", P::tuneReference, 440}, {"mud freq 445 hz", P::tuneReference, 440}, {"445 ms delay", P::tuneReference, 440},
        {"80 hz", P::tuneReference, 440}, {"445", P::tuneReference, 440},
    };
    for (const auto& p : phrases) EXPECT_FLOAT_EQ(ask(p.text).values.get(p.id), p.value) << p.text;
}

TEST(Interpret, PraiseIsNotARequest)
{
    for (const char* text : {"reverb çok güzel", "reverb çok güzel olmuş", "autotune harika", "delay süper olmuş"})
        EXPECT_EQ(ask(text, busy()).values.v, busy().v) << text;
}

// ---------------------------------------------------------------- refusal

TEST(Interpret, UnknownTextChangesNothing)
{
    for (const char* text : {"", "   ", "merhaba", "bugün hava çok güzel", "asdf qwer", "reverb nedir", "what is a compressor?",
                             "make the vocal more emotional", "emin değilim", "play it in reverse", "nasılsın", "la", "do", "a", "42", "%20",
                             "\xff\xfe\xc3", "!!!", "yakında görüşürüz", "motive oldum", "the future is now", "önce bir dinleyeyim"}) {
        const auto r = ask(text, busy());
        EXPECT_FALSE(r.understood) << text << " -> " << r.messageTr;
        EXPECT_EQ(r.values.v, busy().v) << text;
        EXPECT_TRUE(r.styleId.empty()) << text;
        EXPECT_NE(r.messageTr.find("travis scott"), std::string::npos) << text;
    }
}

TEST(Interpret, SurvivesHostileInput)
{
    std::string text;
    for (int i = 0; i < 5000; ++i) text += "reverb %99999999999999999999999999999999999999999999 daha ";
    expectLegal(interpret(text, busy(), kNoAnalysis).values, "long text");
    std::string bytes;
    for (int i = 1; i < 256; ++i) bytes += static_cast<char>(i);
    expectLegal(interpret(bytes, busy(), kNoAnalysis).values, "all bytes");
}
