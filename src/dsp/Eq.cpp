// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Eq.h"

namespace nefes {

namespace {
constexpr int kUpdateEvery = 16;   // samples between coefficient updates while a knob moves
constexpr double kBodyHz = 180.0, kBodyQ = 0.7, kMudQ = 1.2, kPresenceQ = 0.8, kAirHz = 10000.0, kAirQ = 0.6;
double octaves(float hz) noexcept { return std::log2(static_cast<double>(hz)); }
double hertz(float octave) noexcept { return std::exp2(static_cast<double>(octave)); }
}

void Eq::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    for (Smoother* s : {&lowCut_, &body_, &mudFreq_, &mudGain_, &presenceFreq_, &presenceGain_, &air_, &highCut_})
        s->prepare(fs_, 30.0);
    for (Smoother* s : {&enabled_, &lowCutMix_, &highCutMix_}) s->prepare(fs_, 10.0);
    reset();
}

void Eq::reset() noexcept
{
    for (Smoother* s : {&lowCut_, &body_, &mudFreq_, &mudGain_, &presenceFreq_, &presenceGain_, &air_, &highCut_,
                        &enabled_, &lowCutMix_, &highCutMix_})
        s->reset();
    for (Biquad* f : {&lowCutA_, &lowCutB_, &bodyF_, &mudF_, &presenceF_, &airF_, &highCutF_}) f->reset();
    untilUpdate_ = 0;
    forceUpdate_ = true;
}

void Eq::setParams(const ParamValues& v) noexcept
{
    const float low = v.get(P::eqLowCut), high = v.get(P::eqHighCut);
    lowCut_.setTarget(static_cast<float>(octaves(low)));
    highCut_.setTarget(static_cast<float>(octaves(high)));
    lowCutMix_.setTarget(low > info(P::eqLowCut).min + 0.01f ? 1.0f : 0.0f);    // the end stop means off
    highCutMix_.setTarget(high < info(P::eqHighCut).max - 1.0f ? 1.0f : 0.0f);
    body_.setTarget(v.get(P::eqBodyGain));
    mudFreq_.setTarget(static_cast<float>(octaves(v.get(P::eqMudFreq))));
    mudGain_.setTarget(v.get(P::eqMudGain));
    presenceFreq_.setTarget(static_cast<float>(octaves(v.get(P::eqPresenceFreq))));
    presenceGain_.setTarget(v.get(P::eqPresenceGain));
    air_.setTarget(v.get(P::eqAirGain));
    enabled_.setTarget(v.on(P::eqOn) ? 1.0f : 0.0f);
}

void Eq::updateCoeffs(bool force) noexcept
{
    if (force || lowCut_.isMoving()) {   // third-order Butterworth: Q = 1 plus one real pole
        const double hz = hertz(lowCut_.skip(kUpdateEvery));
        lowCutA_.setCoeffs(design::highpass(hz, 1.0, fs_));
        lowCutB_.setCoeffs(design::highpass1(hz, fs_));
    }
    if (force || body_.isMoving()) bodyF_.setCoeffs(design::lowShelf(kBodyHz, kBodyQ, body_.skip(kUpdateEvery), fs_));
    if (force || mudFreq_.isMoving() || mudGain_.isMoving())
        mudF_.setCoeffs(design::bell(hertz(mudFreq_.skip(kUpdateEvery)), kMudQ, mudGain_.skip(kUpdateEvery), fs_));
    if (force || presenceFreq_.isMoving() || presenceGain_.isMoving())
        presenceF_.setCoeffs(design::bell(hertz(presenceFreq_.skip(kUpdateEvery)), kPresenceQ, presenceGain_.skip(kUpdateEvery), fs_));
    if (force || air_.isMoving()) airF_.setCoeffs(design::highShelf(kAirHz, kAirQ, air_.skip(kUpdateEvery), fs_));
    if (force || highCut_.isMoving()) highCutF_.setCoeffs(design::lowpassMatched(hertz(highCut_.skip(kUpdateEvery)), 0.7071, fs_));
}

void Eq::process(float* mono, int n) noexcept
{
    for (int i = 0; i < n; ++i) {
        if (untilUpdate_ == 0) {
            updateCoeffs(forceUpdate_);
            forceUpdate_ = false;
            untilUpdate_ = kUpdateEvery;
        }
        --untilUpdate_;

        const float x = sanitize(mono[i]);
        double y = x;
        y += lowCutMix_.next() * (lowCutB_.process(lowCutA_.process(y)) - y);
        y = airF_.process(presenceF_.process(mudF_.process(bodyF_.process(y))));
        y += highCutMix_.next() * (highCutF_.process(y) - y);

        const float mix = enabled_.next();
        mono[i] = mix <= 0.0f ? x : static_cast<float>(x + mix * (y - x));
    }
    for (Biquad* f : {&lowCutA_, &lowCutB_, &bodyF_, &mudF_, &presenceF_, &airF_, &highCutF_}) f->flush();
}

} // namespace nefes
