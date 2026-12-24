// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "VocalAnalyzer.h"

#include "Smoother.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace nefes {

namespace {
constexpr double kFrameSeconds = 0.05;
constexpr float kQuietestVoiceDb = -60.0f;   // below this nothing counts as voice
constexpr float kAboveNoiseDb = 12.0f;
constexpr float kDigitalSilenceDb = -90.0f;  // stopped transport or a muted input
constexpr float kBelowLoudestDb = 25.0f;
constexpr double kRumbleHz = 100.0;          // bumps and plosives do not decide the level
constexpr float kLouderIsBumpDb = 3.0f;      // above the loud frames: counted, but not at its full power
constexpr double kPeakShare = 0.99;
constexpr float kSibilantShare = 0.5f;       // an S has most of its power between 4 and 10 kHz
constexpr std::size_t kFewestSibilants = 3;
constexpr double kQuietShare = 0.02;         // singers leave short pauses: only the quietest few frames are room noise
constexpr std::size_t kQuietFrame = 2;       // at least the third quietest, so one cut-off frame does not decide
constexpr float kAssumedCleanDb = 45.0f;     // distance assumed when the take has no pause to measure

float percentile(std::vector<float> v, double fraction)
{
    if (v.empty()) return 0.0f;
    const auto at = v.begin() + static_cast<std::ptrdiff_t>(fraction * static_cast<double>(v.size() - 1));
    std::nth_element(v.begin(), at, v.end());
    return *at;
}

float mean(const std::vector<float>& v)
{
    double sum = 0.0;
    for (const float x : v) sum += x;
    return v.empty() ? 0.0f : static_cast<float>(sum / static_cast<double>(v.size()));
}
}

void VocalAnalyzer::prepare(double sampleRate) noexcept
{
    constexpr double q = 0.7071;
    frameLength_ = std::max(1, static_cast<int>(sampleRate * kFrameSeconds));
    sibilanceBand_[0].setCoeffs(design::highpass(4000.0, q, sampleRate));
    sibilanceBand_[1].setCoeffs(design::lowpass(10000.0, q, sampleRate));
    mudBand_[0].setCoeffs(design::highpass(200.0, q, sampleRate));
    mudBand_[1].setCoeffs(design::lowpass(500.0, q, sampleRate));
    brightnessBand_.setCoeffs(design::highpass(8000.0, q, sampleRate));
    rumbleCut_.setCoeffs(design::highpass(kRumbleHz, q, sampleRate));

    // A measurement cannot survive a change of sample rate.
    if (state_.load() == State::listening) start();
}

VocalAnalyzer::State VocalAnalyzer::state() const noexcept
{
    // Report the request at once, even before the next audio block picks it up.
    return startRequested_.load(std::memory_order_acquire) ? State::listening : state_.load(std::memory_order_acquire);
}

void VocalAnalyzer::begin() noexcept
{
    for (auto& f : sibilanceBand_) f.reset();
    for (auto& f : mudBand_) f.reset();
    brightnessBand_.reset();
    rumbleCut_.reset();
    frameCount_ = activeCount_ = elapsedFrames_ = inFrame_ = 0;
    total_ = sibilance_ = mud_ = brightness_ = 0.0;
    framePeak_ = 0.0f;
    quietestDb_ = 0.0f;
    progress_.store(0.0f, std::memory_order_relaxed);
    state_.store(State::listening, std::memory_order_release);
}

void VocalAnalyzer::process(const float* mono, int n) noexcept
{
    if (startRequested_.exchange(false, std::memory_order_acq_rel)) begin();
    if (state_.load(std::memory_order_relaxed) != State::listening) return;

    for (int i = 0; i < n; ++i) {
        const double x = mono[i];
        const double s = sibilanceBand_[1].process(sibilanceBand_[0].process(x));
        const double m = mudBand_[1].process(mudBand_[0].process(x));
        const double b = brightnessBand_.process(x);
        total_ += x * x;
        sibilance_ += s * s;
        mud_ += m * m;
        brightness_ += b * b;
        framePeak_ = std::max(framePeak_, static_cast<float>(std::abs(rumbleCut_.process(x))));
        if (++inFrame_ == frameLength_) {
            endFrame();
            if (state_.load(std::memory_order_relaxed) != State::listening) return;
        }
    }
}

void VocalAnalyzer::endFrame() noexcept
{
    const float rmsDb = powerToDb(total_ / inFrame_);
    if (rmsDb > kDigitalSilenceDb) {
        const double scale = 1.0 / total_;
        const auto ratio = [&](double power) { return static_cast<float>(std::min(1.0, power * scale)); };
        frames_[static_cast<std::size_t>(frameCount_++)] = {rmsDb, gainToDb(framePeak_), ratio(sibilance_), ratio(mud_), ratio(brightness_)};
        quietestDb_ = frameCount_ == 1 ? rmsDb : std::min(quietestDb_, rmsDb);

        // A provisional guess that only drives the progress bar. result() decides again with all frames.
        if (rmsDb > kQuietestVoiceDb && (rmsDb > quietestDb_ + kAboveNoiseDb || rmsDb > -35.0f)) ++activeCount_;
        progress_.store(std::min(1.0f, static_cast<float>(activeCount_) / kActiveFrames), std::memory_order_relaxed);
    }
    inFrame_ = 0;
    total_ = sibilance_ = mud_ = brightness_ = 0.0;
    framePeak_ = 0.0f;

    if (activeCount_ >= kActiveFrames) state_.store(State::done, std::memory_order_release);
    else if (++elapsedFrames_ >= kMaxFrames)   // silent frames count too, so a muted input ends as well
        state_.store(State::tooQuiet, std::memory_order_release);
}

VocalAnalysis VocalAnalyzer::result() const
{
    VocalAnalysis out {};
    if (state() != State::done) return out;

    std::vector<float> levels;
    levels.reserve(static_cast<std::size_t>(frameCount_));
    for (int i = 0; i < frameCount_; ++i) levels.push_back(frames_[static_cast<std::size_t>(i)].rmsDb);
    const float loudest = percentile(levels, 0.95);
    // A soft S is quiet too, but it is not the room.
    std::vector<float> room;
    for (int i = 0; i < frameCount_; ++i) {
        const Frame& f = frames_[static_cast<std::size_t>(i)];
        if (f.sibilance <= kSibilantShare) room.push_back(f.rmsDb);
    }
    if (room.empty()) return out;
    std::sort(room.begin(), room.end());
    const auto quiet = std::max(kQuietFrame, static_cast<std::size_t>(kQuietShare * static_cast<double>(room.size())));
    out.noiseFloorDb = room[std::min(quiet, room.size() - 1)];
    // Without a pause the quietest frames are voice and say nothing about the room.
    if (out.noiseFloorDb > loudest - kAboveNoiseDb) out.noiseFloorDb = loudest - kAssumedCleanDb;

    // Voice sits near the loudest frames.
    const float threshold = std::max(kQuietestVoiceDb, std::max(loudest - kBelowLoudestDb,
                                     std::min(out.noiseFloorDb + 6.0f, loudest - kAboveNoiseDb)));
    double power = 0.0, sibilantPower = 0.0;
    std::size_t sibilants = 0;
    std::vector<float> vowels, peaks, mud, brightness;
    for (int i = 0; i < frameCount_; ++i) {
        const Frame& f = frames_[static_cast<std::size_t>(i)];
        if (f.rmsDb < threshold) continue;
        const double framePower = std::pow(10.0, f.rmsDb * 0.1);
        power += std::pow(10.0, std::min(f.rmsDb, loudest + kLouderIsBumpDb) * 0.1);
        if (f.sibilance > kSibilantShare) {
            sibilantPower += framePower * f.sibilance;
            ++sibilants;
        } else {
            vowels.push_back(f.rmsDb);
        }
        peaks.push_back(f.peakDb);
        mud.push_back(f.mud);
        brightness.push_back(f.brightness);
    }
    if (peaks.empty()) return out;

    out.loudnessDb = powerToDb(power / static_cast<double>(peaks.size()));
    out.peakDb = percentile(peaks, kPeakShare);
    out.medianHz = 0.0f;
    if (sibilants >= kFewestSibilants && !vowels.empty())
        out.sibilanceDb = powerToDb(sibilantPower / static_cast<double>(sibilants)) - percentile(vowels, 0.5);
    out.mudRatio = mean(mud);
    out.brightnessRatio = mean(brightness);
    out.valid = true;
    return out;
}

} // namespace nefes
