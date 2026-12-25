// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Texts.h"

#include <cmath>
#include <string_view>

namespace nefes::ui {
namespace {

struct Raw { const char *label, *title, *tip; };

Raw rawText(ParamId id)
{
    using P = ParamId;
    switch (id) {
    case P::inputGain: return {"Giriş", "Giriş seviyesi", "Sesin zincire hangi seviyede gireceğini ayarlar; sonraki bütün modüller buna göre çalışır."};
    case P::outputGain: return {"Çıkış", "Çıkış seviyesi", "İşlenmiş sesin toplam seviyesini ayarlar, karakterini değiştirmez."};

    case P::tuneOn: return {"Autotune", "Autotune", "Sesi seçtiğin tondaki en yakın notaya çeker."};
    case P::tuneKey: return {"Ton", "Şarkının tonu", "Şarkının tonunu seç; ses bu tonun notalarına çekilir."};
    case P::tuneScale: return {"Dizi", "Şarkının dizisi", "Hangi notalara izin verileceğini belirler; yanlış dizi sesi yanlış notaya çeker."};
    case P::tuneSpeed: return {"Retune Speed", "Retune Speed", "Sesin notaya ne kadar hızlı çekildiği: 0 ms robotik ve sert, 50 ms üstü doğal."};
    case P::tuneAmount: return {"Amount", "Autotune miktarı", "Düzeltmenin gücü: düşük değerde sesin kendi iniş çıkışları kısmen kalır."};
    case P::tuneHumanize: return {"Humanize", "Humanize", "Uzun notalarda düzeltmeyi gevşetir, vibrato ve küçük oynamalar canlı kalır."};
    case P::tuneTranspose: return {"Transpose", "Transpose", "Sesi yarım ses adımlarıyla tizleştirir veya pesleştirir."};
    case P::tuneFormant: return {"Formant", "Formant", "Notayı değiştirmeden gırtlak boyunu değiştirir: aşağısı kalın, yukarısı ince bir ses verir."};
    case P::tuneRange: return {"Ses aralığı", "Ses aralığı", "Sesinin kalınlığını seçersen nota takibi yanlış oktava daha az atlar."};
    case P::tuneLatency: return {"Gecikme", "Autotune gecikmesi", "Studio miks için en temiz sonucu verir; Live kayıt sırasında kendini duyarken gecikmeyi azaltır."};
    case P::tuneReference: return {"Referans", "Akort referansı", "La notasının frekansı; altyapı 440 Hz dışında akortluysa ses ona göre çekilir."};

    case P::gateOn: return {"Gate", "Gate", "Sen susunca nefes, fan ve oda gürültüsünü kısar."};
    case P::gateThreshold: return {"Threshold", "Gate Threshold", "Bu seviyenin altındaki sesler kısılır; çok yüksekse kelime sonları yutulur."};
    case P::gateRange: return {"Range", "Gate Range", "Sessiz yerlerin en fazla ne kadar kısılacağı; az tutarsan geçiş daha doğal olur."};
    case P::gateRelease: return {"Release", "Gate Release", "Kelime bittikten sonra kapanma süresi; uzunu kelime sonlarını korur."};

    case P::eqOn: return {"EQ", "EQ", "Sesin kalın, orta ve tiz bölgelerini dengeler."};
    case P::eqLowCut: return {"Low Cut", "Low Cut", "Bu frekansın altındaki uğultuyu ve mikrofon patlamalarını temizler."};
    case P::eqBodyGain: return {"Body", "Body", "Sesin gövdesi: artırınca dolgun ve sıcak, azaltınca ince olur."};
    case P::eqMudFreq: return {"Mud Freq", "Mud frekansı", "Boğukluğun arandığı bölge; ses kutudan geliyormuş gibiyse burada gezdir."};
    case P::eqMudGain: return {"Mud", "Mud", "Boğuk bölgenin miktarı; biraz azaltmak sesi açar."};
    case P::eqPresenceFreq: return {"Pres. Freq", "Presence frekansı", "Sesi öne çıkaran bölgenin yeri; düşüğü ağırlık, yükseği parlaklık verir."};
    case P::eqPresenceGain: return {"Presence", "Presence", "Sözlerin anlaşılırlığı: artırınca ses miksin önüne gelir, fazlası sert duyulur."};
    case P::eqAirGain: return {"Air", "Air", "En tizdeki hava: artırınca ses parlak ve pahalı duyulur, fazlası tıslar."};
    case P::eqHighCut: return {"High Cut", "High Cut", "Bu frekansın üstünü keser; indirdikçe ses koyulaşır, telefon gibi olur."};

    case P::deessOn: return {"De-Ess", "De-Ess", "Sert s, ş ve ç seslerini yumuşatır."};
    case P::deessFreq: return {"Freq", "De-Ess frekansı", "Tıslamanın arandığı yer; kalın seslerde aşağıda, ince seslerde yukarıdadır."};
    case P::deessAmount: return {"Amount", "De-Ess miktarı", "Tıslamanın ne kadar kısılacağı; fazlası peltek duyulur."};

    case P::compOn: return {"Comp", "Compressor", "Bağıran ve fısıldayan yerleri birbirine yaklaştırır, ses hep önde kalır."};
    case P::compThreshold: return {"Threshold", "Comp Threshold", "Sıkıştırmanın başladığı seviye; indirdikçe ses daha sıkı ve yakın olur."};
    case P::compRatio: return {"Ratio", "Comp Ratio", "Threshold üstünün ne kadar sıkıştırılacağı: 2:1 yumuşak, 8:1 belirgin."};
    case P::compAttack: return {"Attack", "Comp Attack", "Tepki süresi: kısası sert heceleri bastırır, uzunu vuruşu korur."};
    case P::compRelease: return {"Release", "Comp Release", "Bırakma süresi: kısası enerjik ve nefesli, uzunu düz ve sakin duyulur."};
    case P::compMakeup: return {"Makeup", "Comp Makeup", "Sıkıştırmanın kıstığı seviyeyi geri verir."};
    case P::compMix: return {"Mix", "Comp Mix", "Sıkıştırılmış sesle doğal sesi karıştırır; düşük değerde nefes alan bir ses kalır."};
    case P::levelerAmount: return {"Leveler", "Leveler", "Cümleler arasındaki seviye farkını yavaşça dengeler, Comp daha rahat çalışır."};

    case P::satOn: return {"Saturation", "Saturation", "Sese sıcaklık ve doku ekler."};
    case P::satType: return {"Karakter", "Saturation karakteri", "Tape yumuşak ve sıcak, Tube dolgun, Hard kirli ve agresif."};
    case P::satDrive: return {"Drive", "Drive", "Doygunluğun gücü: azı sıcaklık, çoğu duyulur bir kırılma verir. Ses yüksekliği aynı kalır."};
    case P::satMix: return {"Mix", "Saturation Mix", "Doygun sesle temiz sesi karıştırır; sözler bulanıklaşırsa azalt."};

    case P::doublerOn: return {"Doubler", "Doubler", "Aynı sözü birkaç kez söylemişsin gibi sesi kalınlaştırır."};
    case P::doublerAmount: return {"Amount", "Doubler miktarı", "Yanlara eklenen kopyaların seviyesi; ana ses ortada kalır."};
    case P::doublerWidth: return {"Width", "Doubler genişliği", "Kopyaların sağa sola ne kadar açılacağı."};

    case P::delayOn: return {"Delay", "Delay", "Sözlerin arkasına yankı tekrarları ekler."};
    case P::delaySync: return {"Tempo", "Tempoya kilitle", "Açıkken tekrarlar projenin temposuna oturur, kapalıyken süreyi milisaniye olarak verirsin."};
    case P::delayNote: return {"Nota", "Delay nota değeri", "Tekrarların tempoya göre aralığı; 1/8D ve 1/4 rap ve pop için güvenli başlangıçtır."};
    case P::delayTime: return {"Time", "Delay Time", "Tempo kilidi kapalıyken tekrarların arasındaki süre."};
    case P::delayFeedback: return {"Feedback", "Delay Feedback", "Yankının kaç kez tekrar edeceği; fazlası sözlerin üstüne biner."};
    case P::delayTone: return {"Tone", "Delay Tone", "Tekrarların rengi: düşüğü koyu ve arkada, yükseği parlak ve önde."};
    case P::delayPingPong: return {"Ping Pong", "Ping Pong", "Tekrarların sağ ve sol arasında gezinme miktarı."};
    case P::delayDuck: return {"Duck", "Delay Duck", "Sen söylerken yankıyı kısar, susunca geri açar; sözler net kalır."};
    case P::delayMix: return {"Mix", "Delay Mix", "Yankının seviyesi; kuru sesin kendisi değişmez."};

    case P::reverbOn: return {"Reverb", "Reverb", "Sesi bir mekânın içine yerleştirir."};
    case P::reverbType: return {"Mekân", "Reverb tipi", "Plate parlak ve yoğun, Hall geniş ve uzun, Room kısa ve doğal."};
    case P::reverbDecay: return {"Decay", "Reverb Decay", "Mekânın sönme süresi: kısası yakın, uzunu büyük ve uzak duyulur."};
    case P::reverbPreDelay: return {"Pre-Delay", "Reverb Pre-Delay", "Reverb başlamadan önceki boşluk; artırınca sözler önde ve net kalır."};
    case P::reverbTone: return {"Tone", "Reverb Tone", "Mekânın rengi: düşüğü koyu, yükseği parlak."};
    case P::reverbDuck: return {"Duck", "Reverb Duck", "Sen söylerken reverb'ü kendiliğinden kısar, cümle bitince açar: yükseği sözleri öne alır, 0 kapatır."};
    case P::reverbMix: return {"Mix", "Reverb Mix", "Reverb'ün seviyesi; kuru sesin kendisi değişmez."};

    case P::limiterOn: return {"Limiter", "Limiter", "Ani tepeleri yakalar, çıkışın bozulmasını önler."};
    case P::limiterCeiling: return {"Ceiling", "Limiter Ceiling", "Çıkışın asla geçmeyeceği en yüksek seviye."};
    case P::count: break;
    }
    return {"", "", ""};
}

bool isOffPosition(ParamId id, float value)
{
    return (id == ParamId::eqLowCut && value <= info(id).min + 0.5f)
        || (id == ParamId::eqHighCut && value >= info(id).max - 5.0f);
}

juce::String withSign(float value, int decimals)
{
    const auto text = juce::String(value, decimals);
    return value > 0.0f && text.getFloatValue() > 0.0f ? "+" + text : text;
}

} // namespace

ControlText controlText(ParamId id)
{
    const auto raw = rawText(id);
    return {juce::String::fromUTF8(raw.label), juce::String::fromUTF8(raw.title), juce::String::fromUTF8(raw.tip)};
}

ControlText simpleText(ParamId id)
{
    using P = ParamId;
    struct Words { P id; const char *label, *tip; };
    static constexpr Words kWords[] {
        {P::eqAirGain, "Parlaklık", "Sağa çevirince ses parlak ve net, sola çevirince koyu ve yumuşak olur."},
        {P::compMix, "Kompresör", "Bağırdığın ve fısıldadığın yerleri birbirine yaklaştırır. %0 hiç, %100 seçtiğin stilin tam ayarı."},
        {P::satDrive, "Doygunluk", "Azı sesi ısıtır ve kalınlaştırır, çoğu kırıp kirletir (saturation). Ses yüksekliği aynı kalır."},
        {P::delayMix, "Delay", "Sözlerin arkasına tekrar eden yankı koyar; şarkının temposuna uyar."},
        {P::reverbMix, "Reverb", "Sesi bir odanın veya salonun içindeymiş gibi duyurur."},
        {P::reverbDuck, "Söylerken reverb kısılsın", "Sen söylerken reverb kendiliğinden geri çekilir, susunca dolar; sözler net kalır. Miktarı Gelişmiş'te Reverb Duck."},
        {P::tuneSpeed, "Autotune sertliği", "Sola doğru sesin kendi hâli kalır, sağa doğru notalar robot gibi keskinleşir (Retune Speed)."},
    };
    for (const auto& w : kWords)
        if (w.id == id) return {juce::String::fromUTF8(w.label), juce::String::fromUTF8(w.label), juce::String::fromUTF8(w.tip)};
    return controlText(id);
}

juce::StringArray choiceLabels(ParamId id)
{
    // Same order as kScaleNames and kRangeNames.
    const char* text = info(id).choices;
    if (id == ParamId::tuneScale)
        text = "Kromatik|Majör|Minör|Harmonik minör|Majör pentatonik|Minör pentatonik|Dorian|Frigyen";
    else if (id == ParamId::tuneRange)
        text = "Otomatik|Kalın ses|Orta ses|İnce ses";
    return juce::StringArray::fromTokens(juce::String::fromUTF8(text), "|", "");
}

juce::String formatValue(ParamId id, float value)
{
    const auto& p = info(id);
    const std::string_view unit = p.unit;

    if (p.kind == ParamKind::choice)
        return choiceLabels(id)[juce::roundToInt(value)];
    if (p.kind == ParamKind::toggle)
        return value >= 0.5f ? juce::String::fromUTF8("Açık") : juce::String::fromUTF8("Kapalı");
    if (isOffPosition(id, value))
        return juce::String::fromUTF8("Kapalı");

    if (unit == "%") return "%" + juce::String(juce::roundToInt(value));
    if (id == ParamId::gateRange) return juce::String(value, 1) + " dB";   // an amount, not a boost
    if (unit == "dB") return withSign(value, 1) + " dB";
    if (unit == "st") return withSign(value, std::abs(value - std::round(value)) < 0.05f ? 0 : 1) + " st";
    if (unit == ":1") return juce::String(value, value < 10.0f ? 1 : 0) + ":1";
    if (unit == "s") return juce::String(value, 1) + " s";
    if (id == ParamId::tuneReference) return juce::String(value, 1) + " Hz";
    if (unit == "Hz")
        return value >= 1000.0f ? juce::String(value / 1000.0f, 1) + " kHz" : juce::String(juce::roundToInt(value)) + " Hz";
    if (unit == "ms") {
        if (value >= 1000.0f) return juce::String(value / 1000.0f, 2) + " s";
        return juce::String(value, value < 10.0f && value > 0.0f ? 1 : 0) + " ms";
    }
    return juce::String(value, 1);
}

std::optional<float> parseValue(ParamId id, const juce::String& typed)
{
    const auto text = typed.toLowerCase().replaceCharacter(',', '.').removeCharacters(" %+");
    if (! text.containsAnyOf("0123456789")) return std::nullopt;

    float value = text.getFloatValue();
    const std::string_view unit = info(id).unit;
    if (unit == "Hz" && text.containsChar('k')) value *= 1000.0f;
    if (unit == "ms" && text.endsWithChar('s') && ! text.endsWith("ms")) value *= 1000.0f;
    if (unit == "s" && text.endsWith("ms")) value /= 1000.0f;
    if (! std::isfinite(value)) return std::nullopt;
    return juce::jlimit(info(id).min, info(id).max, value);
}

} // namespace nefes::ui
