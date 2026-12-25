// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "HandEdits.h"

namespace nefes {
namespace {

constexpr juce::uint32 kBurstMs = 700;
constexpr juce::uint32 kInstantMs = 50;   // wheel, keys and clicks open and close their gesture at once; a drag takes longer

} // namespace

HandEdits::HandEdits(juce::AudioProcessor& p, std::function<void()> onBegin, std::function<void(const Touched&, bool)> onEnd)
    : processor_(p), onBegin_(std::move(onBegin)), onEnd_(std::move(onEnd))
{
    processor_.addListener(this);
}

HandEdits::~HandEdits() { processor_.removeListener(this); }

bool HandEdits::ignores(int index) const
{
    // The parameters are registered in the order of ParamId; bypass comes after them.
    return paused_ > 0 || ! juce::isPositiveAndBelow(index, static_cast<int>(kNumParams))
        || ! juce::MessageManager::existsAndIsCurrentThread();
}

void HandEdits::audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index)
{
    if (ignores(index)) return;
    if (open_++ == 0) {
        control_ = index;
        began_ = juce::Time::getMillisecondCounter();
        touched_.reset();
        onBegin_();
    }
    touched_.set(static_cast<std::size_t>(index));
}

void HandEdits::audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index)
{
    if (ignores(index) || open_ == 0 || --open_ > 0) return;
    const auto now = juce::Time::getMillisecondCounter();
    const bool instant = now - began_ <= kInstantMs;
    const bool continues = instant && last_ && last_->control == control_ && began_ - last_->ended <= kBurstMs;
    last_.reset();
    if (instant) last_ = Last {control_, now};
    onEnd_(touched_, continues);
}

} // namespace nefes
