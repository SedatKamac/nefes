# Nefes: architecture contract

Open source (AGPL-3.0-or-later) vocal chain for Linux DAWs: VST3 and standalone, JUCE 9.
Everything runs locally. No network, no web view, no account.

## Rules for everyone

1. `src/dsp` and `src/assist` are plain C++20. No JUCE there. Only `src/plugin` may use JUCE.
2. `src/dsp/Params.h` is the single source of truth. Do not edit it; report a needed change instead.
3. Audio thread: no allocation, locks, exceptions, file access or logging in `process`. Allocate in `prepare`.
4. Every module is safe for: any sample rate from 44.1 to 192 kHz, block sizes from 1 to maxBlock,
   1 or 2 channels, silence, full-scale input, NaN-free output, parameter changes in the middle of playback.
5. Parameter changes are smoothed (no zipper noise). On/off switches crossfade over about 10 ms.
6. Original code only. Published algorithms are fine: cite them in a comment. Never copy code from other
   plugins, and never use another product's presets, names or artwork.
7. Namespace `nefes`, `#pragma once`, 4-space indent, files under 400 lines.
8. This machine has little free memory: compile only your own small test programs with `g++ -std=c++20 -O2`,
   one at a time. Never build JUCE. Build output goes to `/tmp/claude-1000/s/097323490372/scratchpad/<your-role>/`.

## Signal flow

    input gain -> gate -> tune -> EQ -> de-esser -> leveler + compressor -> saturation -> doubler
      -> [dry + delay send + reverb send (delay also feeds reverb a little)] -> output gain -> limiter

Input is summed to mono up to the doubler (a vocal is a mono source); stereo starts at the doubler.

## Module interface

Each module is a class in `src/dsp/<Name>.h/.cpp`:

    void prepare(double sampleRate, int maxBlock);        // may allocate
    void reset() noexcept;                                // clears state, no allocation
    void setParams(const ParamValues&) noexcept;          // called once per block
    void process(float* mono, int n) noexcept;            // Gate, Tuner, Eq, DeEsser, Dynamics, Saturator
    void process(float* l, float* r, int n) noexcept;     // Doubler, Delay, Reverb, Limiter
    int  latencySamples() const noexcept;                 // constant after prepare

Delay and Reverb take the dry vocal as the ducking key, so echoes never duck the reverb:

    void process(float* l, float* r, const float* dryKey, int n) noexcept;

Mix law: wet gain = mix / 100. Delay and Reverb wet output is normalised to the input RMS within 1.5 dB.
Dry paths inside a module (mix knobs, bypass fades) are delay-matched, and latency stays constant when a
module is switched off. Input mono sum is 0.5 (L + R), or the one active side at unity if the other is silent.

Calibration parameters survive a style change unless the user names them: `inputGain`, `outputGain`,
`tuneKey`, `tuneScale`, `tuneRange`, `tuneLatency`, `tuneReference`, `gateThreshold`, `limiterCeiling`.

Tuner is prepared with its latency choice: `prepare(double sampleRate, int maxBlock, bool live, int voiceRange)`.
Studio latency is the same for every range; Live latency depends on the range. When either choice changes, the
plugin suspends processing on the message thread, re-prepares and reports the new total latency.
Offline rendering uses exactly the same path as playback. Meters are relaxed `std::atomic<float>`, written once
per block; 0 Hz means unvoiced. The Chain splits blocks longer than maxBlock and replaces non-finite input by 0.

Extras: `Delay::setTempo(double bpm)`; meters through `float` getters on Gate, DeEsser, Dynamics, Limiter
(`gainReductionDb()`), and `Tuner::detectedHz()`, `Tuner::targetHz()`, `Tuner::correctionCents()`.
Delay and Reverb output WET ONLY into the buffers they are given; the chain does the mixing.

## Assistant interface (`src/assist`)

    struct Style { const char* id; const char* name; const char* descriptionTr; ParamValues values; };
    const std::vector<Style>& styles();
    struct VocalAnalysis { float loudnessDb, peakDb, noiseFloorDb, medianHz, sibilanceRatio, mudRatio, brightnessRatio; bool valid; };
    struct AssistResult { ParamValues values; std::string styleId; std::string messageTr; bool understood; };
    AssistResult interpret(std::string_view text, const ParamValues& current, const VocalAnalysis&);

`interpret` understands Turkish and English, artist references (as a sound direction, never an endorsement),
keys such as "C# minor" / "do diyez minör", and relative requests such as "biraz daha karanlık".

## File ownership

| Role | Files |
|---|---|
| Pitch engineer | `src/dsp/PitchDetector.*`, `src/dsp/PitchCorrector.*`, `src/dsp/PsolaShifter.*`, `src/dsp/Tuner.*`, `tests/test_tuner.cpp` |
| Mix engineer | Gate, Eq, DeEsser, Dynamics, Saturator, Doubler, Delay, Reverb, Limiter, `tests/test_effects.cpp` |
| Producer | `src/assist/*`, `tests/test_assist.cpp` |
| UI designer | `src/plugin/ui/*` |
| Lead | everything else: Params, Chain, Analyzer, plugin processor, build, integration tests |
