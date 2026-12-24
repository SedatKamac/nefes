// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Vocabulary.h"

namespace nefes::vocab {
namespace {

using C = ConceptId;
using U = Unit;
constexpr auto kAdd = Step::add;
constexpr auto kLevel = Step::level;
constexpr auto kScale = Step::scale;
constexpr P kNone = P::count;

std::vector<Concept> build()
{
    const auto module = [](C id, const char* label, const char* more, const char* less, P toggle, P last,
                           std::vector<Delta> deltas, std::vector<Direct> directs) {
        return Concept {id, label, more, less, toggle, true, std::move(deltas), std::move(directs), toggle, last};
    };
    const auto knob = [](C id, const char* label, const char* more, const char* less, P toggle,
                         std::vector<Delta> deltas, std::vector<Direct> directs) {
        return Concept {id, label, more, less, toggle, false, std::move(deltas), std::move(directs), kNone, kNone};
    };
    return {
        module(C::reverb, "Reverb", "reverb arttı", "reverb azaldı", P::reverbOn, P::reverbMix, {{P::reverbMix, kLevel, 5}},
               {{U::percent, P::reverbMix, 1}, {U::none, P::reverbMix, 1}, {U::seconds, P::reverbDecay, 1}, {U::ms, P::reverbDecay, 0.001f}}),
        module(C::delay, "Delay", "delay arttı", "delay azaldı", P::delayOn, P::delayMix, {{P::delayMix, kLevel, 4}, {P::delayFeedback, kAdd, 3}},
               {{U::percent, P::delayMix, 1}, {U::none, P::delayMix, 1}, {U::ms, P::delayTime, 1}, {U::seconds, P::delayTime, 1000}, {U::note, P::delayNote, 1}}),
        module(C::tune, "Autotune", "autotune sertleşti", "autotune yumuşadı", P::tuneOn, P::tuneFormant,
               {{P::tuneSpeed, kScale, 0.55f}, {P::tuneAmount, kAdd, 12}, {P::tuneHumanize, kAdd, -10}},
               {{U::percent, P::tuneAmount, 1}, {U::none, P::tuneAmount, 1}, {U::ms, P::tuneSpeed, 1}}),
        module(C::comp, "Kompresör", "kompresyon arttı", "kompresyon azaldı", P::compOn, P::levelerAmount,
               {{P::compRatio, kScale, 1.35f}, {P::compThreshold, kAdd, -2}, {P::levelerAmount, kAdd, 8}},
               {{U::percent, P::compMix, 1}, {U::none, P::compRatio, 1}, {U::ratio, P::compRatio, 1}, {U::db, P::compThreshold, 1}}),
        module(C::satur, "Satürasyon", "doygunluk arttı", "doygunluk azaldı", P::satOn, P::satMix, {{P::satDrive, kLevel, 10}},
               {{U::percent, P::satDrive, 1}, {U::none, P::satDrive, 1}}),
        module(C::deess, "De-esser", "de-esser arttı", "de-esser azaldı", P::deessOn, P::deessAmount, {{P::deessAmount, kLevel, 12}},
               {{U::percent, P::deessAmount, 1}, {U::none, P::deessAmount, 1}, {U::hz, P::deessFreq, 1}}),
        module(C::doubler, "Doubler", "doubler arttı", "doubler azaldı", P::doublerOn, P::doublerWidth, {{P::doublerAmount, kLevel, 10}},
               {{U::percent, P::doublerAmount, 1}, {U::none, P::doublerAmount, 1}}),
        module(C::gate, "Gate", "gürültü daha çok kısılıyor", "gate yumuşadı", P::gateOn, P::gateRelease, {{P::gateRange, kLevel, 6}},
               {{U::db, P::gateThreshold, 1}, {U::none, P::gateThreshold, 1}}),
        module(C::eq, "EQ", "EQ açık", "EQ açık", P::eqOn, P::eqHighCut, {}, {}),
        module(C::limiter, "Limiter", "limiter açık", "limiter açık", P::limiterOn, P::limiterCeiling, {}, {{U::db, P::limiterCeiling, 1}}),

        knob(C::leveler, "Leveler", "leveler arttı", "leveler azaldı", P::compOn, {{P::levelerAmount, kLevel, 12}},
             {{U::percent, P::levelerAmount, 1}, {U::none, P::levelerAmount, 1}}),
        knob(C::retune, "Retune", "retune hızlandı", "retune yavaşladı", P::tuneOn, {{P::tuneSpeed, kScale, 0.55f}},
             {{U::ms, P::tuneSpeed, 1}, {U::none, P::tuneSpeed, 1}}),
        knob(C::humanize, "Humanize", "humanize arttı", "humanize azaldı", kNone, {{P::tuneHumanize, kLevel, 15}},
             {{U::percent, P::tuneHumanize, 1}, {U::none, P::tuneHumanize, 1}}),
        knob(C::transpose, "Transpoze", "perde yükseldi", "perde alçaldı", P::tuneOn, {{P::tuneTranspose, kAdd, 2}},
             {{U::semitone, P::tuneTranspose, 1}, {U::none, P::tuneTranspose, 1}}),
        knob(C::formant, "Formant", "formant yükseldi", "formant alçaldı", P::tuneOn, {{P::tuneFormant, kAdd, 2}},
             {{U::semitone, P::tuneFormant, 1}, {U::none, P::tuneFormant, 1}}),
        knob(C::reference, "Referans", "referans yükseldi", "referans alçaldı", kNone, {},
             {{U::hz, P::tuneReference, 1}, {U::none, P::tuneReference, 1}}),
        knob(C::lowCut, "Low cut", "low cut yükseldi", "low cut alçaldı", P::eqOn, {{P::eqLowCut, kScale, 1.35f}},
             {{U::hz, P::eqLowCut, 1}, {U::none, P::eqLowCut, 1}}),
        knob(C::highCut, "High cut", "tizler daha çok kesiliyor", "tizler açıldı", P::eqOn, {{P::eqHighCut, kScale, 0.75f}},
             {{U::hz, P::eqHighCut, 1}, {U::none, P::eqHighCut, 1}}),
        knob(C::body, "Alt frekans", "baslar arttı", "baslar azaldı", P::eqOn, {{P::eqBodyGain, kAdd, 2}}, {{U::db, P::eqBodyGain, 1}}),
        knob(C::mud, "Alt-orta", "alt-ortalar arttı", "boğukluk azaldı", P::eqOn, {{P::eqMudGain, kAdd, 2}}, {{U::db, P::eqMudGain, 1}, {U::hz, P::eqMudFreq, 1}}),
        knob(C::presence, "Presence", "presence arttı", "presence azaldı", P::eqOn, {{P::eqPresenceGain, kAdd, 1.5f}},
             {{U::db, P::eqPresenceGain, 1}, {U::hz, P::eqPresenceFreq, 1}}),
        knob(C::air, "Hava", "tizler arttı", "tizler azaldı", P::eqOn, {{P::eqAirGain, kAdd, 2}}, {{U::db, P::eqAirGain, 1}}),
        knob(C::threshold, "Threshold", "threshold yükseldi", "threshold alçaldı", P::compOn, {{P::compThreshold, kAdd, 3}},
             {{U::db, P::compThreshold, 1}, {U::none, P::compThreshold, 1}}),
        knob(C::ratio, "Ratio", "ratio arttı", "ratio azaldı", P::compOn, {{P::compRatio, kScale, 1.4f}},
             {{U::ratio, P::compRatio, 1}, {U::none, P::compRatio, 1}}),
        knob(C::attack, "Attack", "attack uzadı", "attack kısaldı", P::compOn, {{P::compAttack, kScale, 1.6f}},
             {{U::ms, P::compAttack, 1}, {U::none, P::compAttack, 1}}),
        knob(C::release, "Release", "release uzadı", "release kısaldı", P::compOn, {{P::compRelease, kScale, 1.6f}},
             {{U::ms, P::compRelease, 1}, {U::none, P::compRelease, 1}}),
        knob(C::makeup, "Makeup", "makeup arttı", "makeup azaldı", P::compOn, {{P::compMakeup, kAdd, 2}},
             {{U::db, P::compMakeup, 1}, {U::none, P::compMakeup, 1}}),
        knob(C::feedback, "Feedback", "delay tekrarı arttı", "delay tekrarı azaldı", P::delayOn, {{P::delayFeedback, kLevel, 10}},
             {{U::percent, P::delayFeedback, 1}, {U::none, P::delayFeedback, 1}}),
        knob(C::preDelay, "Pre-delay", "pre-delay uzadı", "pre-delay kısaldı", P::reverbOn, {{P::reverbPreDelay, kLevel, 15}},
             {{U::ms, P::reverbPreDelay, 1}, {U::none, P::reverbPreDelay, 1}}),
        knob(C::decay, "Reverb süresi", "reverb uzadı", "reverb kısaldı", P::reverbOn, {{P::reverbDecay, kScale, 1.4f}},
             {{U::seconds, P::reverbDecay, 1}, {U::none, P::reverbDecay, 1}, {U::ms, P::reverbDecay, 0.001f}}),
        knob(C::reverbTone, "Reverb tonu", "reverb parladı", "reverb koyulaştı", P::reverbOn, {{P::reverbTone, kAdd, 18}},
             {{U::percent, P::reverbTone, 1}}),
        knob(C::pingPong, "Ping pong", "ping pong arttı", "ping pong azaldı", P::delayOn, {{P::delayPingPong, kLevel, 30}},
             {{U::percent, P::delayPingPong, 1}}),
        knob(C::input, "Giriş", "giriş yükseldi", "giriş kısıldı", kNone, {{P::inputGain, kAdd, 2}}, {{U::db, P::inputGain, 1}, {U::none, P::inputGain, 1}}),
        knob(C::output, "Çıkış", "çıkış yükseldi", "çıkış kısıldı", kNone, {{P::outputGain, kAdd, 2}}, {{U::db, P::outputGain, 1}, {U::none, P::outputGain, 1}}),
        knob(C::ceiling, "Limiter tavanı", "tavan yükseldi", "tavan alçaldı", P::limiterOn, {{P::limiterCeiling, kAdd, 1}},
             {{U::db, P::limiterCeiling, 1}, {U::none, P::limiterCeiling, 1}}),

        knob(C::bright, "Parlaklık", "daha parlak", "daha karanlık", P::eqOn,
             {{P::eqAirGain, kAdd, 3.5f}, {P::eqPresenceGain, kAdd, 1.2f}, {P::eqHighCut, kScale, 1.35f}}, {}),
        knob(C::warm, "Sıcaklık", "daha sıcak", "daha soğuk", P::eqOn,
             {{P::eqBodyGain, kAdd, 1.7f}, {P::eqAirGain, kAdd, -0.6f}, {P::satDrive, kAdd, 5}}, {}),
        knob(C::thick, "Dolgunluk", "daha dolgun", "daha ince", P::eqOn, {{P::eqBodyGain, kAdd, 2}, {P::eqLowCut, kScale, 0.8f}}, {}),
        knob(C::clear, "Netlik", "daha net", "daha yumuşak ve örtülü", P::eqOn,
             {{P::eqMudGain, kAdd, -2.5f}, {P::eqPresenceGain, kAdd, 2}, {P::eqAirGain, kAdd, 0.5f}}, {}),
        knob(C::wet, "Islaklık", "daha ıslak", "daha kuru", P::reverbOn, {{P::reverbMix, kLevel, 5}, {P::delayMix, kLevel, 4}}, {}),
        knob(C::distance, "Uzaklık", "daha uzak", "daha yakın", P::reverbOn,
             {{P::reverbMix, kLevel, 5}, {P::delayMix, kLevel, 2}, {P::eqPresenceGain, kAdd, -0.8f}, {P::eqBodyGain, kAdd, -0.5f}}, {}),
        knob(C::width, "Genişlik", "daha geniş", "daha dar", P::doublerOn,
             {{P::doublerAmount, kLevel, 15}, {P::doublerWidth, kAdd, 15}, {P::delayPingPong, kAdd, 15}}, {{U::percent, P::doublerWidth, 1}}),
        knob(C::loud, "Seviye", "ses yükseldi", "ses kısıldı", kNone, {{P::outputGain, kAdd, 2}}, {{U::db, P::outputGain, 1}}),
        knob(C::aggressive, "Sertlik", "daha sert", "daha yumuşak", P::compOn,
             {{P::compRatio, kScale, 1.25f}, {P::compThreshold, kAdd, -3}, {P::satDrive, kLevel, 8}, {P::eqPresenceGain, kAdd, 1}}, {}),
        knob(C::natural, "Doğallık", "daha doğal", "daha robotik", P::tuneOn,
             {{P::tuneSpeed, kScale, 2.2f}, {P::tuneHumanize, kAdd, 15}, {P::tuneAmount, kAdd, -8}}, {}),
        // The next two are recordings' faults; Edits.cpp knows how to treat them.
        knob(C::breath, "Nefes", "nefesler daha duyulur", "nefesler kısıldı", P::gateOn, {}, {}),
        knob(C::plosive, "Patlama", "alt kesim gevşedi", "p patlamaları azaldı", P::eqOn, {}, {}),
    };
}

} // namespace

const Concept& concept_(ConceptId id)
{
    static const std::vector<Concept> all = build();   // in ConceptId order, checked by the tests
    return all[static_cast<std::size_t>(id)];
}

const std::vector<ConceptWords>& conceptWords()
{
    static const std::vector<ConceptWords> words {
        {"reverb|riverb|reverp|rewerb|reverbu|reverberation", C::reverb, 1, plainWord},
        {"delay|deley|dilay|diley|dley|eko|=ekoyu|=ekosu|=ekolar|=ekolu|=ekosuz|echo|yanki", C::delay, 1, plainWord},
        {"autotune|auto tune|oto tune|ototune|ototune|ototun|ototyun|otomatik tune|tune|pitch correction|ton duzeltme|pitch duzeltme", C::tune, 1, plainWord},
        {"kompresor|kompresyon|kompres|kompress|kompressor|compressor|compression|compress|comp|komp|sikistirma|sikistir", C::comp, 1, plainWord},
        {"saturasyon|saturation|saturator|saturate|satur|doygunluk|distortion|distorsiyon|distort|overdrive|=drive|=drivei", C::satur, 1, plainWord},
        {"de ess|de esser|de essing|deess|deesser|di esser|de es", C::deess, 1, plainWord},
        {"=sler|=sleri|=slere|=slerin|=slerim|=ssler|=ssleri|=sslar|=sslari|s ler|s leri|s sounds|=esses|ess sounds|essler|s harfi|s harfleri|s sesi|s sesleri|sibilance|sibilant|tislama|cizirti|islik|harsh s", C::deess, -1, fault},
        {"doubler|dabler|double|dublaj vokal|cift vokal|ikileme|doubling", C::doubler, 1, plainWord},
        {"gate|geyt|noise gate|gurultu kapisi", C::gate, 1, plainWord},
        {"gurultu|noise|dip ses|ugultu|hiss|background noise|arka plan sesi|cizilti", C::gate, -1, fault},
        {"nefesler|nefes sesi|nefes sesleri|=nefesi|=nefesimi|nefes alis|breaths|breath noise|breath sounds|breathing", C::breath, 1, fault},
        {"p sesi|p sesleri|p harfi|p harfleri|patlak p|patlak p sesi|patlak p sesleri|patlak p harfleri|=pler|=pleri|p ler|p leri|"
         "patlama|patlayan p sesleri|p patlamasi|plosive|p sounds|p pops|pops", C::plosive, 1, fault},
        {"=eq|=eqyu|=eqyi|=eqnun|ekolayzer|ekolayzir|equalizer|equaliser", C::eq, 1, plainWord},
        {"limiter|limitleyici", C::limiter, 1, plainWord},
        {"leveler|leveller|seviye dengeleyici", C::leveler, 1, plainWord},
        {"retune|retune speed|tune speed|tune hizi|retune hizi|autotune hizi", C::retune, 1, plainWord},
        {"humanize|insanilik", C::humanize, 1, plainWord},
        {"transpose|transpoze|pitch|perde", C::transpose, 1, plainWord},
        {"formant", C::formant, 1, plainWord},
        {"referans|reference|akort|diyapazon|tuning reference|=tuning|=la frekansi", C::reference, 1, plainWord},
        {"low cut|lowcut|high pass|highpass|hpf|alt kesim|bas kesim", C::lowCut, 1, plainWord},
        {"high cut|highcut|low pass|lowpass|lpf|ust kesim|tiz kesim", C::highCut, 1, plainWord},
        {"=bas|=basi|=baslari|=baslar|=bass|low end|alt frekans|body", C::body, 1, plainWord},
        {"=mud|low mid|alt orta", C::mud, 1, fault},
        {"presence|prezens|high mid|ust orta", C::presence, 1, plainWord},
        {"=hava|=havayi|=havasini|=air|=tiz|=tizi|=tizler|=tizleri|=tizlik|treble|highs|ust frekans", C::air, 1, plainWord},
        {"havadar|airy|daha havali|biraz havali|havali yap|havali olsun|havalandir", C::air, 1, adjective},
        {"threshold|esik", C::threshold, 1, plainWord},
        {"ratio|kompresyon orani|sikistirma orani", C::ratio, 1, plainWord},
        {"attack|atak", C::attack, 1, plainWord},
        {"=release|=releasei|kompresor release", C::release, 1, plainWord},
        {"makeup|make up gain", C::makeup, 1, plainWord},
        {"feedback|fidbek|delay tekrari|eko tekrari", C::feedback, 1, plainWord},
        {"pre delay|predelay|on gecikme", C::preDelay, 1, plainWord},
        {"decay|reverb suresi|reverb kuyrugu|reverb tail|reverb time|kuyruk", C::decay, 1, plainWord},
        {"uzun bir reverb|uzun reverb|longer reverb|long reverb|reverb uzat|reverb uzun|reverb longer", C::decay, 1, adjective},
        {"kisa bir reverb|kisa reverb|shorter reverb|short reverb|reverb kisalt|reverb kisa|reverb shorter", C::decay, -1, adjective},
        {"=uzun|uzat|=longer|=long", C::decay, 1, adjective},
        {"=kisa|kisalt|=shorter|=short", C::decay, -1, adjective},
        {"uzun bir delay|uzun delay|long delay|longer delay|uzun eko", C::feedback, 1, adjective},
        {"kisa bir delay|kisa delay|short delay|shorter delay|kisa eko", C::feedback, -1, adjective},
        {"parlak reverb|bright reverb|brighter reverb", C::reverbTone, 1, adjective},
        {"karanlik reverb|koyu reverb|dark reverb|darker reverb", C::reverbTone, -1, adjective},
        {"ping pong", C::pingPong, 1, adjective},
        {"input|input gain|giris|giris seviyesi", C::input, 1, plainWord},
        {"output|output gain|cikis|cikis seviyesi", C::output, 1, plainWord},
        {"ceiling|tavan|limiter tavani", C::ceiling, 1, plainWord},

        {"parlak|keskin|keskinlestir|parlat|parlaklastir|parlaklik|aydinlik|aydinlat|isiltili|bright|brighten|=crisp|=crispy|sparkle", C::bright, 1, adjective},
        {"karanlik|karart|karanlast|karanliklastir|koyu|koyulastir|kasvetli|puslu|dark|darken|=dull", C::bright, -1, adjective},
        {"sicak|=isit|sicaklastir|sicaklik|warm|warmth", C::warm, 1, adjective},
        {"soguk|soguklastir|=cold|=colder", C::warm, -1, adjective},
        {"kalin|kalinlastir|kalinlik|dolgun|=dolu|=doldur|dolgunlastir|tok|thick|thicker|thicken|=fat|=fatter|fuller|=deep|=deeper", C::thick, 1, adjective},
        {"=ince|incelt|=incelik|=thin|=thinner|zayif", C::thick, -1, adjective},
        {"=net|netlik|netlestir|berrak|temiz|temizle|anlasilir|clear|clearer|clarity|clean|cleaner|articulate", C::clear, 1, adjective},
        {"boguk|bogukluk|camur|camurlu|bulanik|muffled|muddy|boxy", C::clear, -1, adjective | fault},
        {"islak|=wet|=wetter|ferah|ferahlat|spacious|=space", C::wet, 1, adjective},
        {"=kuru|=kurut|kuruluk|=dry|=drier|=dryer|efektsiz|no effects|no fx", C::wet, -1, adjective},
        {"=uzak|uzaklastir|=uzaga|=uzakta|uzaktan|=arkada|=arkaya|geriye|=geride|derin|derinlik|far|farther|further|further away|distant|further back", C::distance, 1, adjective},
        {"=yakin|=yakina|yakinlastir|=yakindan|one cikar|one al|one gelsin|one getir|one ciksin|=onde|daha one|on planda|close|closer|upfront|up front|in your face|intimate", C::distance, -1, adjective},
        {"altinda kaliyor|altinda kalmis|kayboluyor|gomulu|buried|getting lost", C::distance, 1, adjective | fault},
        {"genis|genislet|genislik|stereo|wide|widen|width", C::width, 1, adjective},
        {"=dar|daralt|mono|narrow", C::width, -1, adjective},
        {"loud|yuksek|=louder|volume up|ses yuksek|gurlestir", C::loud, 1, adjective},
        {"quiet|quieter|=softer volume|volume down|kisik|sessiz|sessizlestir", C::loud, -1, adjective},
        {"volume|loudness|ses seviyesi|seviye|=ses|=sesi|=sesimi|=sesim|=sesini|=sesin|vokal|vocal|voice|=vocals", C::loud, 1, weak},
        {"agresif|agresiflestir|=sert|sertlestir|vurucu|aggressive|punchy|gritty|=harder|=harsher", C::aggressive, 1, adjective},
        {"=harsh", C::aggressive, 1, adjective | fault},
        {"yumusak|yumusat|=soft|=softer|smooth|smoother|gentle|gentler", C::aggressive, -1, adjective},
        {"dogal|dogallastir|dogallik|natural|organik", C::natural, 1, adjective},
        {"robotik|robotiklestir|=robot|robotic|=robot gibi", C::natural, -1, adjective},
    };
    return words;
}

} // namespace nefes::vocab
