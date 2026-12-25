// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "PromptBar.h"

#include "Meter.h"

#include <array>

namespace nefes::ui {
namespace {

constexpr int kFramesPerExample = 5 * kFramesPerSecond;
constexpr int kInputHeight = 42;
constexpr int kWordmarkWidth = 96;

constexpr std::array<const char*, 6> kExamples {
    "karanlık melodik trap, C# minör",
    "biraz daha koyu, reverb azalt",
    "sesim boğuk, sözler öne çıksın",
    "parlak pop, doğal autotune",
    "arabesk, la minör, bol yankı",
    "sert autotune, kuru ve agresif rap"};

} // namespace

PromptBar::PromptBar(UiBridge& bridge)
    : bridge_(bridge),
      apply_(tr("Uygula"), tr("Yazdığını ayarlara çevirir. Enter da aynı işi yapar."), ActionButton::Style::primary),
      undo_(tr("Geri al"), tr("Son değişikliği geri alır: bir istek, bir stil ya da elinle çevirdiğin bir düğme."), ActionButton::Style::plain),
      slot_("A", "B", tr("A/B karşılaştırma"),
            tr("İki ayrı ayar arasında geçiş yapar; hangisinin daha iyi olduğunu kulağınla karşılaştır."), PairSwitch::Weight::choice),
      listen_(tr("Sesimi dinle"), tr("Birkaç saniye şarkı söyle; giriş seviyesi ve gate senin sesine göre ayarlansın."), ActionButton::Style::plain),
      view_(tr("Basit"), tr("Gelişmiş"), tr("Görünüm"),
            tr("Basit görünümde en çok işe yarayan ayarlar var, Gelişmiş hepsini gösterir. Ses değişmez."), PairSwitch::Weight::quiet)
{
    input_.setTitle(tr("Nasıl bir ses istiyorsun?"));
    input_.setHelpText(tr("İstediğin sesi yaz ve Enter'a bas."));
    input_.setFont(font(size::prompt));
    input_.setColour(juce::TextEditor::backgroundColourId, colour::paper);
    input_.setColour(juce::TextEditor::textColourId, colour::ink);
    input_.setColour(juce::CaretComponent::caretColourId, colour::ink);
    input_.setJustification(juce::Justification::centredLeft);
    input_.setIndents(12, 0);
    input_.setBorder({});
    input_.setInputRestrictions(300);
    input_.setPopupMenuEnabled(false);
    input_.onReturnKey = [this] { submit(); };
    input_.onEscapeKey = [this] { input_.giveAwayKeyboardFocus(); };

    apply_.onClick = [this] { submit(); };
    undo_.onClick = [this] {
        bridge_.undo();
        lastMessage_ = bridge_.lastMessage();
        say(tr("Son değişiklik geri alındı."), Tone::reply);
    };
    slot_.onClick = [this] { bridge_.toggleSlot(); };
    view_.onClick = [this] { bridge_.setAdvancedView(! bridge_.isAdvancedView()); };
    listen_.onClick = [this] {
        if (bridge_.listenState() != ListenState::listening) bridge_.startListening();
    };

    for (auto* c : std::initializer_list<juce::Component*> {&input_, &apply_, &undo_, &slot_, &listen_, &view_}) addAndMakeVisible(*c);

    rotatePlaceholder();
    lastMessage_ = bridge_.lastMessage();
    if (lastMessage_.isNotEmpty()) say(lastMessage_, Tone::reply);
    else say(tr("Bir stil seç ya da istediğin sesi yaz: tarz, his, ton veya \"biraz daha koyu\" gibi bir düzeltme."), Tone::hint);
}

void PromptBar::rotatePlaceholder()
{
    input_.setTextToShowWhenEmpty(tr("Örnek: ") + tr(kExamples[example_]), colour::inkSoft);
    if (input_.isEmpty()) input_.repaint();
    example_ = (example_ + 1) % kExamples.size();
    framesToNextExample_ = kFramesPerExample;
}

void PromptBar::submit()
{
    const auto text = input_.getText().trim();
    if (text.isEmpty()) {
        input_.grabKeyboardFocus();
        return;
    }
    const auto result = bridge_.ask(text);
    lastMessage_ = bridge_.lastMessage();
    auto message = tr(result.messageTr.c_str());
    if (message.isEmpty())
        message = result.understood ? tr("Uygulandı.") : tr("Bunu anlamadım. Şöyle dene: ") + tr(kExamples[1]);
    say(message, result.understood ? Tone::reply : Tone::problem);

    if (result.understood) input_.clear();
    else input_.selectAll();
}

void PromptBar::say(const juce::String& text, Tone tone)
{
    if (reply_ == text && tone_ == tone) return;
    const bool announce = tone != Tone::hint && isShowing();
    reply_ = text;
    tone_ = tone;
    repaint(replyArea_);
    if (announce) juce::AccessibilityHandler::postAnnouncement(text, juce::AccessibilityHandler::AnnouncementPriority::medium);
}

void PromptBar::showListenState(ListenState s)
{
    switch (s) {
    case ListenState::listening: say(tr("Dinliyorum. Şarkıyı normal sesinle söyle; susarsan sayaç bekler."), Tone::reply); break;
    case ListenState::done: say(tr("Tamam. Giriş seviyesi ve gate sesine göre ayarlandı."), Tone::reply); break;
    case ListenState::tooQuiet: say(tr("Sesini duyamadım, bir şey değiştirmedim. Mikrofonun açık olduğuna bak, biraz yaklaş ve tekrar dene."), Tone::problem); break;
    case ListenState::idle: break;
    }
    listen_.setButtonText(s == ListenState::listening ? tr("Dinliyorum") : tr("Sesimi dinle"));
}

void PromptBar::refresh()
{
    if (--framesToNextExample_ <= 0 && ! input_.hasKeyboardFocus(true)) rotatePlaceholder();

    const auto state = bridge_.listenState();
    const bool changed = state != listenState_;
    listenState_ = state;
    if (changed) showListenState(state);
    listen_.setProgress(state == ListenState::listening ? bridge_.listenProgress() : -1.0f);

    // Messages that did not come from this prompt, such as a style change.
    if (const auto message = bridge_.lastMessage(); message != lastMessage_) {
        lastMessage_ = message;
        if (message.isNotEmpty() && state != ListenState::tooQuiet) say(message, Tone::reply);
    }

    undo_.setEnabled(bridge_.canUndo());
    slot_.setToggleState(bridge_.isSlotB(), juce::dontSendNotification);
    view_.setToggleState(bridge_.isAdvancedView(), juce::dontSendNotification);
}

void PromptBar::paint(juce::Graphics& g)
{
    drawText(g, "nefes", {size::margin, 10, kWordmarkWidth, kInputHeight}, colour::text, size::wordmark,
             juce::Justification::centredLeft, true);

    if (! g.clipRegionIntersects(replyArea_)) return;
    auto area = replyArea_;
    if (tone_ != Tone::hint) {
        g.setColour(tone_ == Tone::problem ? colour::coral : colour::turquoise);
        g.fillRect(area.removeFromLeft(3).reduced(0, 7));
        area.removeFromLeft(9);
    }
    paintReply(g, area);
}

// One line at a comfortable size, or two slightly smaller ones. The glyphs are never squeezed.
void PromptBar::paintReply(juce::Graphics& g, juce::Rectangle<int> area) const
{
    const auto textColour = tone_ == Tone::hint ? colour::soft : colour::text;
    const auto oneLine = font(size::body + 1.0f);
    const bool fits = juce::GlyphArrangement::getStringWidthInt(oneLine, reply_) <= area.getWidth();

    juce::AttributedString s;
    s.setWordWrap(juce::AttributedString::byWord);
    s.setJustification(juce::Justification::centredLeft);
    s.append(reply_, fits ? oneLine : font(size::body), textColour);
    juce::Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(replyArea_);
    s.draw(g, area.toFloat());
}

void PromptBar::setLayout(Layout l)
{
    layout_ = l;
    resized();
}

int PromptBar::heightOf(Layout l) { return l == Layout::oneRow ? 88 : 140; }

void PromptBar::resized()
{
    constexpr int kWideGap = 14, kSmallGap = 8, kViewWidth = 152;
    const bool oneRow = layout_ == Layout::oneRow;
    auto area = getLocalBounds().reduced(size::margin, 0).withTrimmedTop(10);
    auto top = area.removeFromTop(kInputHeight);
    top.removeFromLeft(kWordmarkWidth);
    const auto place = [&top](juce::Component& c, int width, int gap) {
        c.setBounds(top.removeFromRight(width).reduced(0, 1));
        top.removeFromRight(gap);
    };
    place(view_, kViewWidth, kWideGap);
    place(listen_, 116, kSmallGap);
    place(slot_, 76, kSmallGap);
    place(undo_, 76, kWideGap);

    auto row = top;
    if (! oneRow) {
        area.removeFromTop(kSmallGap);
        row = area.removeFromTop(kInputHeight + 2);
    }
    apply_.setBounds(row.removeFromRight(oneRow ? 86 : 116));
    row.removeFromRight(6);
    input_.setBounds(row);
    replyArea_ = area.withTrimmedLeft(oneRow ? kWordmarkWidth : 0);
}

} // namespace nefes::ui
