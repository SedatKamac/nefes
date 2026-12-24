// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
//   nefes_render render in.wav out.wav ["text request"]   processes a file, latency removed
//   nefes_render shots in.wav out-dir                     screenshots of the editor while the file plays
//   nefes_render check                                    undo, A/B, project state and tail length
#include "assist/Interpreter.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

namespace {
constexpr int kBlock = 512;
constexpr double kTailSeconds = 4.0;

struct Audio { juce::AudioBuffer<float> samples; double rate = 48000.0; };

bool load(const juce::File& file, Audio& out)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples == 0) {
        std::cerr << "Cannot read " << file.getFullPathName() << '\n';
        return false;
    }
    out.rate = reader->sampleRate;
    out.samples.setSize(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&out.samples, 0, out.samples.getNumSamples(), 0, true, true);   // mono fills both sides
    return true;
}

bool save(const juce::File& file, const juce::AudioBuffer<float>& samples, double rate)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return false;
    juce::WavAudioFormat wav;
    const auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer(samples, 0, samples.getNumSamples());
}

nefes::VocalAnalysis measure(const Audio& audio)
{
    nefes::VocalAnalyzer analyzer;
    analyzer.prepare(audio.rate);
    analyzer.start();
    analyzer.process(audio.samples.getReadPointer(0), audio.samples.getNumSamples());
    return analyzer.result();
}

void write(nefes::NefesProcessor& p, const nefes::ParamValues& values)
{
    for (const auto& i : nefes::kParams) {
        auto* parameter = p.parameters().getParameter(i.key);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(values.get(i.id)));
    }
}

int render(const juce::File& in, const juce::File& out, const juce::String& request)
{
    Audio audio;
    if (!load(in, audio)) return 1;
    nefes::NefesProcessor p;

    const auto analysis = measure(audio);
    auto values = nefes::defaultValues();
    if (analysis.valid) {
        const auto calibrated = nefes::calibrate(values, analysis);
        values = calibrated.values;
        std::cout << "voice " << analysis.loudnessDb << " dBFS, noise " << analysis.noiseFloorDb << " dBFS\n"
                  << calibrated.messageTr << '\n';
    }
    if (request.isNotEmpty()) {
        const auto result = nefes::interpret(request.toStdString(), values, analysis);
        std::cout << result.messageTr << '\n';
        if (!result.understood) return 2;
        values = result.values;
    }
    write(p, values);
    p.setPlayConfigDetails(2, 2, audio.rate, kBlock);
    p.prepareToPlay(audio.rate, kBlock);

    const int length = audio.samples.getNumSamples() + static_cast<int>(kTailSeconds * audio.rate);
    const int latency = p.getLatencySamples();
    juce::AudioBuffer<float> all(2, length + latency);
    all.clear();
    for (int c = 0; c < 2; ++c) all.copyFrom(c, 0, audio.samples, c, 0, audio.samples.getNumSamples());
    juce::MidiBuffer midi;
    for (int at = 0; at < all.getNumSamples(); at += kBlock) {
        const int n = juce::jmin(kBlock, all.getNumSamples() - at);
        juce::AudioBuffer<float> view(all.getArrayOfWritePointers(), 2, at, n);
        p.processBlock(view, midi);
    }
    const juce::AudioBuffer<float> aligned(all.getArrayOfWritePointers(), 2, latency, length);
    if (!save(out, aligned, audio.rate)) {
        std::cerr << "Cannot write " << out.getFullPathName() << '\n';
        return 1;
    }
    std::cout << "latency " << latency << " samples, wrote " << out.getFullPathName() << '\n';
    return 0;
}

int checkSession()
{
    int failures = 0;
    const auto expect = [&](bool ok, const char* what) {
        std::cout << (ok ? "ok    " : "FAIL  ") << what << '\n';
        if (!ok) ++failures;
    };
    const auto drive = [](nefes::NefesProcessor& p) { return p.parameters().getRawParameterValue("satDrive")->load(); };
    const auto setDrive = [](nefes::NefesProcessor& p, float v) {
        auto* parameter = p.parameters().getParameter("satDrive");
        parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
    };
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.05f; };

    nefes::NefesProcessor p;
    expect(!p.canUndo() && !p.isSlotB() && !p.isStyleEdited(), "starts clean");
    p.applyStyle("lofi");
    expect(p.currentStyleId() == "lofi" && !p.isStyleEdited(), "a fresh style is not marked as edited");
    setDrive(p, 77.0f);
    expect(p.isStyleEdited(), "a moved knob marks it as edited");
    p.applyStyle("podcast");
    p.undo();
    expect(p.currentStyleId() == "lofi" && near(drive(p), 77.0f) && p.isStyleEdited(), "undo brings back style and knobs");

    p.toggleSlot();
    expect(p.isSlotB() && near(drive(p), 77.0f) && !p.canUndo(), "B starts as a copy with its own history");
    p.applyStyle("drill");
    const float drill = drive(p);
    p.toggleSlot();
    expect(!p.isSlotB() && p.currentStyleId() == "lofi" && near(drive(p), 77.0f), "A is untouched by changes in B");

    juce::MemoryBlock state;
    p.getStateInformation(state);
    nefes::NefesProcessor q;
    q.applyStyle("ballad");
    q.toggleSlot();
    q.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    expect(!q.isSlotB() && !q.canUndo() && q.currentStyleId() == "lofi" && near(drive(q), 77.0f) && q.isStyleEdited(),
           "a loaded project replaces everything");
    q.toggleSlot();
    expect(q.currentStyleId() == "drill" && near(drive(q), drill), "B survives saving and loading");

    const auto before = p.ask("zxcv qwer");
    expect(!before.understood && near(drive(p), 77.0f), "a request it cannot read changes nothing");
    expect(p.getTailLengthSeconds() > 1.0 && p.getTailLengthSeconds() <= 60.0, "tail length is sensible");
    return failures == 0 ? 0 : 1;
}

template <typename T>
void collect(juce::Component& root, std::vector<T*>& found)
{
    for (auto* child : root.getChildren()) {
        if (auto* match = dynamic_cast<T*>(child)) found.push_back(match);
        collect(*child, found);
    }
}

// Plays the file in real time and walks through the states worth looking at.
class Photographer : private juce::Timer {
public:
    Photographer(Audio audio, juce::File folder) : audio_(std::move(audio)), folder_(std::move(folder))
    {
        folder_.createDirectory();
        processor_.setPlayConfigDetails(2, 2, audio_.rate, kBlock);
        processor_.prepareToPlay(audio_.rate, kBlock);
        editor_.reset(processor_.createEditor());
        editor_->setVisible(true);
        editor_->addToDesktop(0);
        startTimerHz(30);
    }

private:
    struct Step { int frames; const char* name; std::function<void()> then; };

    void timerCallback() override
    {
        const int n = static_cast<int>(audio_.rate / 30.0);
        juce::AudioBuffer<float> block(2, n);
        for (int i = 0; i < n; ++i, position_ = (position_ + 1) % audio_.samples.getNumSamples())
            for (int c = 0; c < 2; ++c) block.setSample(c, i, playing_ ? audio_.samples.getSample(c, position_) : 0.0f);
        juce::MidiBuffer midi;
        processor_.processBlock(block, midi);

        if (++frame_ < steps_[step_].frames) return;
        shoot(steps_[step_].name);
        steps_[step_].then();
        frame_ = 0;
        if (++step_ == steps_.size()) {
            stopTimer();
            editor_ = nullptr;
            juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    }

    void shoot(const juce::String& name)
    {
        const auto image = editor_->createComponentSnapshot(editor_->getLocalBounds());
        const auto file = folder_.getChildFile(name + ".png");
        file.deleteFile();
        juce::FileOutputStream stream(file);
        if (!stream.openedOk() || !juce::PNGImageFormat().writeImageToStream(image, stream))
            std::cerr << "Cannot write " << file.getFullPathName() << '\n';
    }

    // Types into the prompt and presses Enter, as a person does.
    void type(const char* text)
    {
        std::vector<juce::TextEditor*> fields;
        collect(*editor_, fields);
        if (fields.empty()) return;
        fields.front()->setText(juce::String::fromUTF8(text), true);
        if (fields.front()->onReturnKey) fields.front()->onReturnKey();
    }

    void selectModule(std::size_t index)
    {
        std::vector<nefes::ui::ModuleCell*> cells;
        collect(*editor_, cells);
        if (index >= cells.size()) return;
        for (auto* child : cells[index]->getChildren())
            if (auto* button = dynamic_cast<juce::Button*>(child); button != nullptr && dynamic_cast<nefes::ui::Toggle*>(child) == nullptr)
                button->triggerClick();
    }

    void set(const char* key, float value)
    {
        auto* parameter = processor_.parameters().getParameter(key);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }

    void size(double scale)
    {
        using nefes::ui::MainView;
        editor_->setSize(juce::roundToInt(MainView::kDesignWidth * scale), juce::roundToInt(MainView::kDesignHeight * scale));
    }

    Audio audio_;
    juce::File folder_;
    nefes::NefesProcessor processor_;
    std::unique_ptr<juce::AudioProcessorEditor> editor_;
    int position_ = 0, frame_ = 0;
    std::size_t step_ = 0;
    bool playing_ = false;
    std::vector<Step> steps_ {
        {20, "1-empty", [this] { playing_ = true; processor_.applyStyle("melodic-rap"); }},
        {90, "2-style-needs-key", [this] { processor_.ask(juce::String::fromUTF8("bana travis scott gibi vokal yap, C# minör")); }},
        {180, "3-singing", [this] { processor_.ask(juce::String::fromUTF8("biraz daha karanlık, reverb artsın")); }},
        {60, "4-edited", [this] { type("asdf qwerty"); }},
        {20, "5-not-understood", [this] { processor_.startListening(); }},
        {60, "6-listening", [this] { selectModule(4); set("satDrive", 50.0f); }},
        {60, "9-saturation", [this] { selectModule(3); set("compThreshold", -32.0f); }},
        {60, "10-compressor", [this] { size(0.7); }},
        {15, "7-small", [this] { size(1.5); }},
        {15, "8-large", [] {}},
    };
};
}

int main(int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add(juce::String::fromUTF8(argv[i]));
    const auto path = [&](int i) { return juce::File::getCurrentWorkingDirectory().getChildFile(args[i]); };

    if (args.size() >= 3 && args[0] == "render") return render(path(1), path(2), args[3]);
    if (args.size() == 1 && args[0] == "check") return checkSession();
    if (args.size() == 3 && args[0] == "shots") {
        Audio audio;
        if (!load(path(1), audio)) return 1;
        Photographer photographer(std::move(audio), path(2));
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
    std::cerr << "nefes_render render in.wav out.wav [\"request\"]\nnefes_render shots in.wav out-dir\n";
    return 1;
}
