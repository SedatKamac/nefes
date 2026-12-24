// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Interpreter.h"
#include "Calibration.h"
#include "Edits.h"
#include "KeyParser.h"
#include "Styles.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace nefes {
namespace {

using text::Hit;
using text::HitKind;
using vocab::Act;

constexpr const char* kHelp =
    "Bunu anlayamadım, hiçbir ayarı değiştirmedim. Şöyle yazabilirsin: \"travis scott gibi vokal yap\" ya da \"biraz daha karanlık, C# minör\".";

bool isAct(const Hit& h, std::initializer_list<Act> acts)
{
    return h.kind == HitKind::action && std::find(acts.begin(), acts.end(), vocab::actionWords()[h.index].act) != acts.end();
}

bool isStyleCue(const text::Token& t) { return text::matchAny(vocab::kStyleCues, t.text); }

// Index of the "not / olmasın / değil" that rejects the phrase at hits[i], if there is one right next to it.
std::optional<std::size_t> rejection(const std::vector<text::Token>& t, const std::vector<Hit>& hits, std::size_t i, bool offCounts)
{
    const auto rejects = [&](const Hit& h) { return isAct(h, {Act::negate, Act::dont}) || (offCounts && isAct(h, {Act::off})); };
    std::size_t after = hits[i].last + 1;
    while (after < t.size() && !t[after].breakBefore && isStyleCue(t[after])) ++after;
    if (i + 1 < hits.size() && hits[i + 1].first == after && !t[after].breakBefore && rejects(hits[i + 1])) return i + 1;

    for (std::size_t k = i; k-- > 0;) {
        if (t[hits[k + 1].first].breakBefore) break;
        if (rejects(hits[k])) {
            // "kapat trap yap" is not a rejection of trap; only English puts the negation in front.
            const auto& word = t[hits[k].first].text;
            return text::matchAny("not|no|dont|never|without|do", word) ? std::optional(k) : std::nullopt;
        }
        if (hits[k].kind != HitKind::filler && !isAct(hits[k], {Act::wish})) break;
    }
    return std::nullopt;
}

struct StyleChoice { const vocab::StyleWords* words = nullptr; bool several = false; };

// Picks the first artist, or the first genre, that the user did not reject; spent negations are removed from `hits`.
StyleChoice chooseStyle(const std::vector<text::Token>& t, std::vector<Hit>& hits)
{
    StyleChoice choice;
    std::vector<std::size_t> spent;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].kind != HitKind::style) continue;
        if (const auto r = rejection(t, hits, i, false)) { spent.push_back(*r); continue; }
        const auto& words = vocab::styleWords()[hits[i].index];
        choice.several = choice.several || (choice.words && std::string_view(choice.words->styleId) != words.styleId && choice.words->artist == words.artist);
        if (!choice.words || (words.artist && !choice.words->artist)) choice.words = &words;
    }
    for (auto it = spent.rbegin(); it != spent.rend(); ++it) hits.erase(hits.begin() + static_cast<std::ptrdiff_t>(*it));
    return choice;
}

struct Draft {
    ParamValues values;
    std::vector<std::string> done;   // what was applied, in order
    std::string warning, question;
    bool relative = false, keyChanged = false;
};

std::string joined(const std::vector<std::string>& parts)
{
    constexpr std::size_t most = 5;   // keep the message short
    std::string out;
    for (std::size_t i = 0; i < std::min(parts.size(), most); ++i) out += (i ? ", " : "") + parts[i];
    return parts.size() > most ? out + " ve diğerleri" : out;
}

const char* scaleTr(int scale)
{
    static constexpr const char* names[] {"kromatik", "majör", "minör", "harmonik minör", "majör pentatonik", "minör pentatonik", "doryan", "frigyen"};
    return names[scale];
}

void applyKey(Draft& d, const text::KeyRequest& request)
{
    const auto keyName = [](int key) { return std::string(text::split(kKeyNames, '|')[static_cast<std::size_t>(key)]); };
    const bool keyKnown = d.values.index(P::tuneScale) != 0 || d.values.index(P::tuneKey) != 0;
    if (request.key < 0 && request.scale > 0 && !keyKnown) {
        d.question = "Gam tamam, hangi notadan? Örneğin \"C# minör\" ya da \"la minör\" yaz.";
        return;
    }
    if (request.key >= 0) d.values = d.values.with(P::tuneKey, static_cast<float>(request.key));
    if (request.scale >= 0) d.values = d.values.with(P::tuneScale, static_cast<float>(request.scale));
    const int scale = d.values.index(P::tuneScale);
    const std::string name = keyName(d.values.index(P::tuneKey));
    if (scale == 0 && request.scale != 0) {
        d.done.push_back("ton " + name);
        d.question = "Bu ton minör mü majör mü? Örneğin \"" + name + " minör\" yazarsan autotune'u ona göre açarım.";
        return;
    }
    d.keyChanged = true;
    d.values = d.values.with(P::tuneOn, 1);
    d.done.push_back(scale == 0 ? "gam kromatik" : "ton " + name + " " + scaleTr(scale));
}

void applyPresets(Draft& d, const std::vector<text::Token>& t, std::vector<Hit>& hits)
{
    std::vector<std::size_t> spent;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].kind != HitKind::preset) continue;
        const auto& preset = vocab::presetWords()[hits[i].index];
        const auto rejected = rejection(t, hits, i, true);
        if (rejected && preset.settings.front().id == P::tuneLatency) {
            // Leaving one mode means choosing the other.
            const float other = 1.0f - preset.settings.front().value;
            d.values = d.values.with(P::tuneLatency, other);
            d.done.push_back(other > 0.5f ? "düşük gecikmeli canlı mod" : "stüdyo modu");
        }
        if (rejected) {
            if (preset.settings.front().id == P::tuneLatency || preset.settings.front().id == P::eqOn || preset.settings.front().id == P::tuneRange)
                spent.push_back(*rejected);
            continue;       // for reverb, tape and tune the negation reaches the module itself
        }
        for (const auto& s : preset.settings) d.values = d.values.with(s.id, s.value);
        d.done.push_back(preset.messageTr);
    }
    std::sort(spent.begin(), spent.end());
    spent.erase(std::unique(spent.begin(), spent.end()), spent.end());
    for (auto it = spent.rbegin(); it != spent.rend(); ++it) hits.erase(hits.begin() + static_cast<std::ptrdiff_t>(*it));
}

std::string capitalised(std::string s)
{
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = s[0] == 'i' ? s[0] : static_cast<char>(s[0] - 32);
    if (s.starts_with("ü")) s.replace(0, 2, "Ü");
    return s;
}

std::string styleMessage(const vocab::StyleWords& words, const Style& style)
{
    const std::string name = "\"" + std::string(style.name) + "\"";
    if (words.artist) return "Bu tarzdan esinlenen bir ses yönü kurdum: " + name + ". Sanatçının gerçek ayarları değil.";
    return name + " yönünde bir ses kurdum.";
}

// Relative to the measured voice when there is one, else for a voice at the working level.
float breathThreshold(const ParamValues& v, const VocalAnalysis& a)
{
    if (!a.valid || !std::isfinite(a.loudnessDb)) return kBreathThresholdDb;
    return a.loudnessDb + v.get(P::inputGain) + kBreathThresholdDb - kWorkingLoudnessDb;
}

std::string hint(const Draft& d, bool styled, bool several)
{
    if (!d.question.empty()) return d.question;
    if (d.values.on(P::tuneOn) && d.values.index(P::tuneScale) == 0)
        return "Şarkının tonunu da yaz (örneğin \"C# minör\"); autotune doğru notalara otursun.";
    if (several) return "Birden fazla tarz geçiyordu, ilkini aldım.";
    if (styled) return "İstersen \"biraz daha karanlık\" ya da \"reverb azalt\" diye devam et.";
    if (d.values.index(P::tuneLatency) == 1 && !d.relative && !d.keyChanged) return "Kayıttan sonra \"stüdyo modu\" yazarak geri dönebilirsin.";
    if (!d.relative && d.keyChanged && d.values.on(P::tuneOn)) return "Autotune etkisini \"daha robotik\" ya da \"daha doğal\" diye değiştirebilirsin.";
    if (!d.relative) return "İstersen \"biraz daha karanlık\" gibi isteklerle devam et.";
    return "Az geldiyse \"daha\", fazla geldiyse \"biraz azalt\" diye yazabilirsin.";
}

} // namespace

AssistResult interpret(std::string_view input, const ParamValues& current, const VocalAnalysis& analysis)
{
    const AssistResult refused {current, "", kHelp, false};
    const auto tokens = text::tokenise(input);
    std::vector<bool> used(tokens.size(), false);
    const auto key = text::parseKey(tokens, used);
    auto hits = text::findWords(tokens, used);
    const auto has = [&](HitKind kind) { return std::any_of(hits.begin(), hits.end(), [&](const Hit& h) { return h.kind == kind; }); };
    if (has(HitKind::question)) return refused;

    Draft draft;
    draft.values = current;
    const StyleChoice choice = chooseStyle(tokens, hits);
    const Style* style = choice.words ? findStyle(choice.words->styleId) : nullptr;
    std::string opening;
    if (style) {
        ParamValues v = keepCalibration(style->values, current);
        for (const auto& tweak : choice.words->tweaks) v = v.with(tweak.id, tweak.value);
        const auto fitted = fitStyle(v, analysis);
        draft.values = fitted.values;
        opening = styleMessage(*choice.words, *style);
        if (fitted.noisy) draft.warning = kNoisyMessage;
    } else if (has(HitKind::reset)) {
        draft.values = keepCalibration(defaultValues(), current);
        draft.done.push_back("ayarlar başa döndü");
    }

    if (key) applyKey(draft, *key);
    applyPresets(draft, tokens, hits);
    const auto edited = applyEdits(text::findTargets(tokens, used, hits), draft.values, current, breathThreshold(draft.values, analysis));
    draft.values = edited.values;
    draft.relative = edited.relative;
    draft.done.insert(draft.done.end(), edited.notes.begin(), edited.notes.end());

    if (!style && draft.done.empty()) {
        if (!draft.question.empty()) return {current, "", draft.question, false};
        return refused;
    }
    std::string message = opening;
    const auto append = [&](const std::string& sentence) { if (!sentence.empty()) message += (message.empty() ? "" : " ") + sentence; };
    if (!draft.done.empty()) append(capitalised(joined(draft.done)) + ".");
    append(draft.warning);
    append(hint(draft, style != nullptr, choice.several));
    return {draft.values, style ? style->id : "", message, true};
}

} // namespace nefes
