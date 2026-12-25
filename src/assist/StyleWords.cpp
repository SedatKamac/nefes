// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Vocabulary.h"

namespace nefes::vocab {

// Genres, moods and artist references. An artist name selects a genre direction; it is not a copy of, or a claim
// about, that artist's real settings. Names that are also ordinary words need a cue such as "gibi" or "style".
const std::vector<StyleWords>& styleWords()
{
    static const std::vector<StyleWords> words {
        {"karanlik atmosferik trap|karanlik trap|atmosferik trap|dark trap|atmospheric trap|trap|atmosferik|atmospheric|psychedelic|psikedelik", "dark-trap", false, false, {}},
        {"parlak pop|modern pop|turkce pop|=pop|=popu|=popa|pop vokal|pop sarki|=kpop|k pop|dance|edm|radyo hit", "bright-pop", false, false, {}},
        {"rock|=metal", "bright-pop", false, false, {{P::satDrive, 35}, {P::eqAirGain, 2}, {P::tuneSpeed, 60}}},
        {"melodik rap|melodic rap|emo rap|emo trap|melodik trap|melodic trap|autotune rap|autotunelu rap|rage|plugg|cloud rap|hyperpop", "melodic-rap", false, false, {}},
        {"rnb|r n b|r and b|r b|soul|neo soul|romantik|sensual", "intimate-rnb", false, false, {}},
        {"boom bap|boombap|old school|oldschool|eski okul|hip hop|hiphop|turkce rap|=rap|=rapi|rap vokal|freestyle|battle rap", "raw-rap", false, false, {}},
        {"lofi|lo fi|low fi|nostaljik|vintage|kaset|cassette", "lofi", false, false, {}},
        {"arabesk rap|arabesk|arabesque|damar|turku|halk muzigi|sanat muzigi|fantezi muzik|uzun hava|ilahi|koma sesleri", "arabesk", false, false, {}},
        {"uk drill|ny drill|drill|dril|grime", "drill", false, false, {}},
        {"ballad|balad|slow sarki|slow parca|duygusal|emotional ballad|akustik|acoustic", "ballad", false, false, {}},
        {"podcast|padkest|seslendirme|voiceover|voice over|dis ses|konusma|spoken word|radyo programi|yayin sesi|audiobook|sesli kitap", "podcast", false, false, {}},

        {"travis scott|travis", "dark-trap", true, false, {}},
        {"don toliver", "dark-trap", true, false, {{P::eqAirGain, 0}, {P::doublerAmount, 25}}},
        {"metro boomin", "dark-trap", true, false, {}},
        {"21 savage", "dark-trap", true, false, {{P::reverbMix, 15}, {P::tuneSpeed, 30}}},
        {"khontkar", "dark-trap", true, false, {}},
        {"the weeknd|weeknd|weekend gibi|the weekend gibi", "bright-pop", true, false, {{P::reverbType, 1}, {P::reverbDecay, 2.6f}, {P::reverbMix, 23}}},
        {"ariana grande|ariana", "bright-pop", true, false, {{P::eqAirGain, 5}, {P::doublerAmount, 22}}},
        {"dua lipa|taylor swift|justin bieber|bruno mars|rihanna|beyonce", "bright-pop", true, false, {}},
        {"tarkan|hadise|hande yener|gulsen|aleyna tilki|zeynep bastik|edis gorgulu|murat boz|kenan dogulu", "bright-pop", true, false, {}},
        {"mabel matiz", "bright-pop", true, false, {{P::reverbMix, 20}, {P::tuneSpeed, 70}, {P::tuneHumanize, 50}}},
        {"=edis|=simge", "bright-pop", true, true, {}},
        {"t pain|tpain", "melodic-rap", true, false, {}},
        {"playboi carti|carti|lil uzi vert|lil uzi|lil baby|young thug|=gunna|bad bunny|lil peep", "melodic-rap", true, false, {}},
        {"post malone|juice wrld", "melodic-rap", true, false, {{P::tuneSpeed, 12}, {P::reverbMix, 23}, {P::reverbDecay, 2.4f}}},
        {"=future|=motive|=uzi|=murda", "melodic-rap", true, true, {}},
        {"lvbel c 5|lvbel|blok 3|ben fero|reynmen|cakal|batuflex|ati 242", "melodic-rap", true, false, {}},
        {"ezhel", "melodic-rap", true, false, {{P::tuneSpeed, 15}, {P::tuneHumanize, 15}}},
        {"drake", "intimate-rnb", true, false, {{P::tuneSpeed, 30}, {P::tuneHumanize, 30}, {P::compRatio, 3.5f}}},
        {"=sza|frank ocean|brent faiyaz|bryson tiller|daniel caesar|kehlani|chris brown", "intimate-rnb", true, false, {}},
        {"billie eilish|billie", "intimate-rnb", true, false, {{P::reverbMix, 12}, {P::levelerAmount, 55}, {P::eqAirGain, 3}}},
        {"kendrick lamar|kendrick|eminem|=nas|jay z|50 cent|j cole|2 pac|tupac|biggie|notorious big|kanye west|kanye", "raw-rap", true, false, {}},
        {"sagopa kajmer|sagopa", "raw-rap", true, false, {{P::reverbMix, 11}, {P::reverbDecay, 0.9f}, {P::reverbDuck, 40}}},
        {"=ceza|=cezanin|=hidra|=allame|=sansar|=joker", "raw-rap", true, true, {}},
        {"saniser|norm ender|sansar salvo", "raw-rap", true, false, {}},
        {"joji|xxxtentacion", "lofi", true, false, {{P::eqHighCut, 6500}, {P::satDrive, 40}}},
        {"muslum gurses|muslum|muslum baba|orhan gencebay|ferdi tayfur|ibrahim tatlises|tatlises|azer bulbul|ebru gundes|hakki bulut|kibariye", "arabesk", true, false, {}},
        {"=bergen|taladro|heijan|=muti|=velet", "arabesk", true, true, {{P::reverbMix, 20}}},
        {"pop smoke|central cee|headie one|fivio foreign|digga d", "drill", true, false, {}},
        {"adele|sam smith|celine dion|lewis capaldi|whitney houston", "ballad", true, false, {}},
        {"sezen aksu|=sezen|sertab erener|sebnem ferah|cem adrian|melike sahin|ajda pekkan|zuhal olcay", "ballad", true, false, {}},
        {"=sila|=yalin", "ballad", true, true, {}},
    };
    return words;
}

const char* const kStyleCues = "gibi|gibisi|tarzi|tarzinda|tarz|vari|havasinda|like|style|type|vibe|vibes|stili|stilinde|tadinda|benzer|benzeri";

} // namespace nefes::vocab
