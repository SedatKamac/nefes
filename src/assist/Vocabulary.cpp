// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Vocabulary.h"

namespace nefes::vocab {

const std::vector<ActionWords>& actionWords()
{
    static const std::vector<ActionWords> words {
        {"more|daha fazla|daha cok|extra|ekstra|biraz daha fazla", Act::more},
        {"less|daha az|=az|=azi|fewer|a little less|=down", Act::less},
        {"=artsin|=artsa|=cogalsin|=yukselsin|=guclensin|artir|arttir|arttirir|cogalt|yukselt|raise|increase|boost|guclendir|=ac biraz|turn up|=up|bump up", Act::raise},
        {"=azalsin|=azalsa|=dussun|=kisilsin|=insin|=alcalsin|=hafiflesin|azalt|dusur|=kis|=kisar|=kisin|=kisalim|=kissana|=kisalsin|indir|reduce|lower|decrease|=cut|turn down|tone down|asagi al|asagi cek|hafiflet", Act::lower},
        {"cok fazla|asiri|asiri fazla|too much|way too much|too|way too|=fazla|biraz fazla|fazlasiyla|haddinden fazla", Act::tooMuch},
        {"yetersiz|not enough|yetmiyor|=eksik|eksik kaldi", Act::notEnough},
        {"=ac|=acar|=acin|=acalim|=acsana|=acilsin|=acik|etkinlestir|aktif|enable|activate|turn on|switch on|devreye al", Act::on},
        {"ekle|=koy|=koyar|=koyalim|=ver|=at|=add|=adding|=put|kullan|=use|=ilave et", Act::add},
        {"kapat|=kapa|kapali|kapan|kapalim|=off|disable|=mute|bypass|turn off|switch off|kaldir|=cikar|=cikart|=sil|iptal|remove|delete|no more|=kes|devre disi|yok et|get rid of|=silinsin|=cikarilsin|=cikartilsin|=cikarilsa|=kesilsin", Act::off},
        {"=al|=alalim|=alin|=take", Act::take},   // "reverbü al" removes, "geriye al" moves
        {"olmasin|=yok|istemiyorum|istemem|gerek yok|=degil|=not|=no|without|=gitsin|kalksin|olmadan|gerekmez|istemez|yapma|bulunmasin", Act::negate},
        {"ekleme|=koyma|=acma|kullanma|=verme|=eklenmesin|=acilmasin|=gelmesin|=kullanilmasin|=konmasin", Act::negate},
        {"=dont|do not|=never|=stop", Act::dont},
        {"azaltma|=kisma|dusurme|artirma|arttirma|yukseltme|kapatma|kapama|kaldirma|=silme|dokunma|degistirme|elleme|kalsin|ayni kalsin|leave|=keep|=touch|=change|bozma|=azalmasin|=artmasin|=yukselmesin|=dusmesin|=kisilmasin|=kapanmasin|=gitmesin|=kalkmasin|=degismesin|=bozulmasin|"
         "=azaltilmasin|=artirilmasin|=kapatilmasin|=kaldirilmasin", Act::keep},
        {"olsun|=gelsin|istiyorum|isterim|=yap|=yapar|=yapalim|=yapsana|yapabilir|=et|=eder|=want|=make|=give|=need|lazim|=with|=getir|=olabilir|olmali", Act::wish},
        {"=daha|=even", Act::comparative},
        {"=var|oldu|olmus|=kaldi|kalmis|geliyor|duyuluyor|=oluyor|=kaliyor|=batiyor|=cikiyor|=sounds|=feels|=seems|=is|=has|gibi geliyor", Act::complaint},
        {"=belli|belirgin|hissedil|hissediyor|=fark ediliyor|=fark edilen|obvious|noticeable|=anlasiliyor", Act::obvious},
        {"hissedilmesin|hissedilmeden|hissettirmeden|hissettirme|fark edilmesin|fark edilmeden|=duyulmasin|=anlasilmasin|"
         "=belirsiz|=belirsizce|cakilmasin|invisible|transparent|unnoticeable|=hide", Act::hidden},
        {"=on", Act::afterTarget},
    };
    return words;
}

const std::vector<StrengthWords>& strengthWords()
{
    static const std::vector<StrengthWords> words {
        {"cok az|cok hafif|hafif|=light|=lighter|subtle|very little|just a hint of", 0.4f},   // kLight: "hafif reverb" is a level
        {"bir tik|=tik|azicik|birazcik|hafifce|hafiften|ufak|ucundan|slightly|a touch|a tad|=tad|=small|=minor|tiny", 0.45f},
        {"biraz|=bi tik|=some|somewhat|a bit|=bit|a little|a little bit|=little|bir miktar", 0.6f},
        {"=cok|cok cok|=way|=much|a lot|a lot of|lots of|=lots|iyice|=baya|bayagi|epey|=bol|bolca|heavy|heavily|=big|=huge|=major|=really|=very|oldukca", 1.8f},
        {"=full|=max|maximum|maksimum|tamamen|sonuna kadar|completely|totally|ekstrem|extremely|=en", 3.0f},
    };
    return words;
}

const std::vector<PresetWords>& presetWords()
{
    static const std::vector<PresetWords> words {
        {"plate reverb|reverb plate|pleyt reverb", "plate reverb", {{P::reverbOn, 1}, {P::reverbType, 0}}},
        {"hall reverb|reverb hall|salon reverb|konser salonu", "hall reverb", {{P::reverbOn, 1}, {P::reverbType, 1}}},
        {"room reverb|reverb room|oda reverb|=oda reverbu", "oda reverb'ü", {{P::reverbOn, 1}, {P::reverbType, 2}}},
        {"tape saturation|tape saturasyon|bant doygunluk|bant saturasyon|teyp saturasyon|=tape", "bant doygunluğu", {{P::satOn, 1}, {P::satType, 0}}},
        {"tube saturation|tube saturasyon|lambali|tup saturasyon|=tube", "tüp doygunluğu", {{P::satOn, 1}, {P::satType, 1}}},
        {"hard saturation|hard clip|hard clipping|sert saturasyon", "sert doygunluk", {{P::satOn, 1}, {P::satType, 2}}},
        {"hard tune|hard autotune|sert autotune|sert tune|full autotune|sert auto tune", "sert autotune",
         {{P::tuneOn, 1}, {P::tuneSpeed, 0}, {P::tuneHumanize, 0}, {P::tuneAmount, 100}}},
        {"butun efektleri kapat|tum efektleri kapat|efektleri kapat|efektleri kaldir|butun efektleri kaldir|tum efektleri kaldir|turn off all effects|"
         "turn off effects|remove all effects|remove effects|all effects off|effects off", "efektler kapandı", {{P::delayOn, 0}, {P::reverbOn, 0}, {P::doublerOn, 0}}},
        {"telefon efekti|telefon sesi|telephone effect|phone effect|telefondan geliyor|megafon", "telefon efekti",
         {{P::eqOn, 1}, {P::eqLowCut, 400}, {P::eqHighCut, 3200}, {P::eqPresenceFreq, 1800}, {P::eqPresenceGain, 4}, {P::satOn, 1}, {P::satDrive, 35}}},
        {"canli mod|canli modu|canli modda|canli dinleme|canli kayit|canli monitor|canli performans|live mode|live monitoring|live|dusuk gecikme|gecikme azalt|"
         "gecikmesiz|low latency|zero latency|latency azalt|latency dusur|lower latency|reduce latency|less latency", "düşük gecikmeli canlı mod", {{P::tuneLatency, 1}}},
        {"studyo mod|studyo modu|studyo moduna|studyo modunda|studio mode|studio quality|studyo kalitesi", "stüdyo modu", {{P::tuneLatency, 0}}},
        {"erkek vokal|male vocal|male vocals|kalin sesli vokal", "ses aralığı: kalın", {{P::tuneRange, 1}}},
        {"kadin vokal|female vocal|female vocals", "ses aralığı: ince", {{P::tuneRange, 3}}},
    };
    return words;
}

const char* const kFillers =
    "bir|=bi|=su|=bu|=sunu|=bunu|=onu|=o|=the|=a|=an|=it|=its|=this|=that|=my|=me|=to|=of|=for|icin|=please|lutfen|=sey|seyi|=de|=da|=ama|"
    "=ve|=and|=but|=or|=veya|=ile|=then|=sonra|bana|=ben|=i|=im|=can|=you|=mi|=mu|misin|musun|=just|=olur|=also|=too|=hadi|=la|=iyi|=now|simdi|"
    "=sound|efekt|effect|effects|=there|=in|=on|sarki|=song|tarafi|genel|olarak|=ki|patliyor|patliyorlar|patlayan";
const char* const kLinks = "=ve|=and|=or|=veya|=ile|=ama|=fakat|=ancak|=but|=then|=sonra|=hem|=while";
const char* const kQuestions = "nedir|=ne demek|ne ise yarar|ne ise yariyor|nasil calisir|nasil calisiyor|what is|what does|whats|how does|ne yapar|what are";
const char* const kResets = "sifirla|resetle|reset|varsayilan|bastan basla|fabrika ayarlari|start over|default";
// Correct words that sit one typo away from the vocabulary.
const char* const kTypoTraps =
    "reverse|reversed|revers|parmak|patlak|eminim|konusuyorum|kapasite|normal|complex|yuksel|dance|dancer|output|deneme|mutlu|"
    "clever|clearly|closet|closed|compose|composer|company|compare|computer|smoky|format|information|kapak|karar|olmasa|"
    "natural|national|autumn|reserve|present|present|parcala|parcalar|parti|ballet|trampet|vocal|local|savage";

} // namespace nefes::vocab
