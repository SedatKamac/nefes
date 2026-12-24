// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Loads a VST3 the way a DAW does and checks scanning, layouts, processing, state, latency and the editor.
//
//   nefes_hostcheck Nefes.vst3         runs the checks
//   nefes_hostcheck Nefes.vst3 show    plays a tone and keeps the window open for 20 seconds
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <functional>
#include <iostream>
#include <memory>

namespace {
int failures = 0;

void check(bool ok, const juce::String& what)
{
    std::cout << (ok ? "ok    " : "FAIL  ") << what << '\n';
    if (!ok) ++failures;
}

using Plugin = std::unique_ptr<juce::AudioPluginInstance>;

juce::AudioProcessorParameter* find(juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* x : p.getParameters()) if (x->getName(100) == name) return x;
    return nullptr;
}

float play(juce::AudioPluginInstance& p, double rate, int block, double seconds)
{
    juce::AudioBuffer<float> buffer(juce::jmax(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    double phase = 0.0;
    for (int done = 0; done < seconds * rate; done += block) {
        for (int i = 0; i < block; ++i) {
            phase += 2.0 * juce::MathConstants<double>::pi * 220.0 / rate;
            float s = 0.0f;
            for (int h = 1; h < 12; ++h) s += static_cast<float>(0.12 / h * std::sin(phase * h));
            for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.setSample(c, i, s);
        }
        p.processBlock(buffer, midi);
        const float now = buffer.getMagnitude(0, block);
        if (!std::isfinite(now)) return -1.0f;
        peak = juce::jmax(peak, now);
    }
    return peak;
}

void run(const juce::String& path)
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, path);
    check(found.size() == 1, "one plugin found in the bundle");
    if (found.isEmpty()) return;
    std::cout << "      " << found[0]->name << ' ' << found[0]->version << ", " << found[0]->category << '\n';

    juce::String error;
    const Plugin p = format.createInstanceFromDescription(*found[0], 48000.0, 512, error);
    check(p != nullptr, "loads " + error);
    if (p == nullptr) return;

    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const int block : {32, 480, 2048}) {
            p->setRateAndBufferSizeDetails(rate, block);
            p->prepareToPlay(rate, block);
            const float peak = play(*p, rate, block, 1.0);
            check(peak > 0.05f && peak <= 1.0f, juce::String(rate) + " Hz, block " + juce::String(block) + ", peak " + juce::String(peak, 2));
            p->releaseResources();
        }

    p->prepareToPlay(48000.0, 512);
    check(p->getLatencySamples() > 0, "reports latency: " + juce::String(p->getLatencySamples()) + " samples");

    auto* drive = find(*p, "Drive");
    check(drive != nullptr && p->getBypassParameter() != nullptr, "parameters and host bypass are visible");
    if (drive == nullptr) return;
    drive->setValueNotifyingHost(0.73f);
    play(*p, 48000.0, 512, 0.1);
    juce::MemoryBlock state;
    p->getStateInformation(state);
    drive->setValueNotifyingHost(0.1f);
    play(*p, 48000.0, 512, 0.1);
    p->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    play(*p, 48000.0, 512, 0.1);
    check(std::abs(drive->getValue() - 0.73f) < 0.01f, "state round trip, " + juce::String(static_cast<int>(state.getSize())) + " bytes");

    const char garbage[] = "not a state";
    p->setStateInformation(garbage, sizeof(garbage));
    check(play(*p, 48000.0, 512, 0.2) > 0.05f, "ignores a broken state");

    for (int i = 0; i < 5; ++i) {
        const std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditorAndMakeActive());
        if (editor == nullptr || editor->getWidth() < 300) { check(false, "editor opens"); return; }
        editor->addToDesktop(0);
        editor->setVisible(true);
    }
    check(true, "editor opens and closes five times");
    p->releaseResources();
}

// To see whether the window is really painted, for example under Wine.
class Showcase : private juce::Timer {
public:
    explicit Showcase(const juce::String& path)
    {
        juce::OwnedArray<juce::PluginDescription> found;
        format_.findAllTypesForFile(found, path);
        juce::String error;
        if (!found.isEmpty()) plugin_ = format_.createInstanceFromDescription(*found[0], 48000.0, 512, error);
        if (plugin_ != nullptr) {
            plugin_->prepareToPlay(48000.0, 512);
            editor_.reset(plugin_->createEditorAndMakeActive());
        }
        check(editor_ != nullptr, "window for looking at " + error);
        if (editor_ != nullptr) {
            editor_->addToDesktop(0);
            editor_->setVisible(true);
        }
        startTimerHz(20);
    }

private:
    void timerCallback() override
    {
        if (editor_ != nullptr && ++ticks_ < 400) { play(*plugin_, 48000.0, 512, 0.05); return; }
        stopTimer();
        juce::MessageManager::getInstance()->stopDispatchLoop();
    }

    juce::VST3PluginFormat format_;
    Plugin plugin_;
    std::unique_ptr<juce::AudioProcessorEditor> editor_;
    int ticks_ = 0;
};
}

int main(int argc, char* argv[])
{
    if (argc < 2) { std::cerr << "nefes_hostcheck Nefes.vst3 [show]\n"; return 2; }
    const juce::ScopedJuceInitialiser_GUI juce;
    const juce::String path = juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(argv[1])).getFullPathName();
    if (argc > 2) {
        const Showcase showcase(path);
        juce::MessageManager::getInstance()->runDispatchLoop();
        return failures == 0 ? 0 : 1;
    }
    juce::MessageManager::callAsync([path] { run(path); juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    std::cout << (failures == 0 ? "all checks passed\n" : "some checks failed\n");
    return failures == 0 ? 0 : 1;
}
