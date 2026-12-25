// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "KeyNotice.h"

#include "ParamAccess.h"
#include "Scales.h"

namespace nefes::ui {
namespace {

bool isSensible(const KeyGuess& g)
{
    return g.ready && juce::isPositiveAndBelow(g.key, 12) && g.scale != kChromatic
        && juce::isPositiveAndBelow(g.scale, static_cast<int>(kScaleMasks.size()));
}

} // namespace

KeyNotice::KeyNotice(UiBridge& bridge, Wording wording)
    : bridge_(bridge), wording_(wording),
      major_(tr("Majör"), tr("Neşeli ve açık duyulan şarkıların çoğu majördür."), ActionButton::Style::onSaffron),
      minor_(tr("Minör"), tr("Hüzünlü veya karanlık duyulan şarkıların çoğu minördür; rap ve trap'te en sık görülen budur."), ActionButton::Style::onSaffron),
      keep_(tr("Kromatik kalsın"), tr("Ses en yakın yarım sese çekilir. Tonu bilmiyorsan güvenli ama daha zayıf sonuç verir."), ActionButton::Style::onSaffron),
      use_(tr("Kullan"), tr("Şarkının tonunu buna çevirir. Geri al ile eski tona dönebilirsin."), ActionButton::Style::primary),
      close_(tr("Kapat"), tr("Bu satırı kapatır, ton olduğu gibi kalır."))
{
    setOpaque(true);
    major_.onClick = [this] { setFromUi(bridge_.parameters(), ParamId::tuneScale, static_cast<float>(kMajor)); userChoseKey(); };
    minor_.onClick = [this] { setFromUi(bridge_.parameters(), ParamId::tuneScale, static_cast<float>(kMinor)); userChoseKey(); };
    keep_.onClick = [this] { close(); };
    close_.onClick = [this] { close(); };
    use_.onClick = [this] { bridge_.applyKeyGuess(offered_); };
    for (auto* b : std::initializer_list<juce::Component*> {&major_, &minor_, &keep_, &use_, &close_}) addChildComponent(*b);
    setVisible(false);
}

void KeyNotice::close()
{
    if (mode_ == Mode::offer) bridge_.dismissKeyGuess();
    else questionClosed_ = true;
}

void KeyNotice::userChoseKey()
{
    // Only the root is no key yet: the offer still helps then.
    if (juce::roundToInt(valueOf(bridge_.parameters(), ParamId::tuneScale)) == kChromatic) return;
    if (isSensible(bridge_.keyGuess())) bridge_.dismissKeyGuess();
}

KeyNotice::Mode KeyNotice::wantedMode(bool tuneOn, int key, int scale, const KeyGuess& guess) const
{
    if (! tuneOn) return Mode::hidden;   // the key changes nothing then
    if (isSensible(guess) && ! bridge_.isKeyGuessSettled() && ! isSameKey(key, scale, guess.key, guess.scale)) return Mode::offer;
    return scale == kChromatic && ! questionClosed_ ? Mode::question : Mode::hidden;
}

void KeyNotice::refresh(bool tuneOn, int key, int scale)
{
    if (scale != kChromatic) questionClosed_ = false;
    const auto guess = bridge_.keyGuess();
    show(wantedMode(tuneOn, key, scale, guess), guess);
}

void KeyNotice::show(Mode mode, const KeyGuess& guess)
{
    const bool newOffer = mode == Mode::offer && (guess.key != offered_.key || guess.scale != offered_.scale);
    if (mode == mode_ && ! newOffer) return;
    const bool wasVisible = mode_ != Mode::hidden;
    mode_ = mode;
    if (mode == Mode::offer) offered_ = guess;

    const bool full = wording_ == Wording::full, question = mode == Mode::question;
    major_.setVisible(question && full);
    minor_.setVisible(question && full);
    keep_.setVisible(question && full);
    use_.setVisible(mode == Mode::offer);
    close_.setVisible(mode == Mode::offer || (question && ! full));
    close_.setInk(question ? colour::ink : colour::soft);
    resized();
    repaint();

    setVisible(mode != Mode::hidden);
    if (isVisible() != wasVisible && onShowOrHide) onShowOrHide();
    if (isShowing()) juce::AccessibilityHandler::postAnnouncement(text(), juce::AccessibilityHandler::AnnouncementPriority::medium);
}

juce::String KeyNotice::text() const
{
    if (mode_ == Mode::offer)
        return tr("Tonun ") + choiceLabels(ParamId::tuneKey)[offered_.key] + " "
             + choiceLabels(ParamId::tuneScale)[offered_.scale].toLowerCase() + tr(" gibi duruyor.");
    if (wording_ == Wording::simple && bridge_.isKeyGuessSettled())   // no more guesses in this project
        return tr("Şarkının tonunu seç, autotune doğru notaları bulsun.");
    return wording_ == Wording::full ? tr("Şarkının tonunu yukarıdan seç, sonra:")
                                     : tr("Şarkının tonunu seç. Bilmiyorsan söylemeye başla, tahmin edeyim.");
}

void KeyNotice::paint(juce::Graphics& g)
{
    const bool question = mode_ == Mode::question;
    g.fillAll(question ? colour::saffron : colour::raised);
    auto area = getLocalBounds();
    if (! question) {
        g.setColour(colour::saffron);
        g.fillRect(area.removeFromLeft(4));
    }
    const int buttons = ! question ? use_.getX() : wording_ == Wording::full ? major_.getX() : close_.getX();
    drawText(g, text(), area.withTrimmedLeft(12).withRight(buttons - 8), question ? colour::ink : colour::text,
             size::section, juce::Justification::centredLeft, true);
}

void KeyNotice::resized()
{
    auto area = getLocalBounds();
    if (mode_ == Mode::question && wording_ == Wording::full) {
        area.reduce(5, 5);
        keep_.setBounds(area.removeFromRight(130));
        area.removeFromRight(6);
        minor_.setBounds(area.removeFromRight(84));
        area.removeFromRight(6);
        major_.setBounds(area.removeFromRight(84));
        return;
    }
    close_.setBounds(area.removeFromRight(area.getHeight()));
    use_.setBounds(area.removeFromRight(96).reduced(0, 4));
}

} // namespace nefes::ui
