# Nefes: mix design

The sound targets behind the chain, and why. ARCHITECTURE.md defines the interfaces, `src/dsp/Params.h` the
parameters. Numbers come from audio engineering practice. **(T)** marks taste. The starting points have been
measured, not yet judged by ear on real recordings.

## 1. Decisions that shape the chain

1. **Styles keep calibration.** Applying a style never changes `inputGain`, `outputGain`, `tuneKey`, `tuneScale`,
   `tuneRange`, `gateThreshold` or `limiterCeiling` unless the user names them.
2. **Delay and Reverb duck from the dry vocal**, never from their own input, so echoes do not duck the reverb.
   This automatic sidechain is on by default (since 0.2) and compares the voice with its own phrase level.
3. **Mix law:** wet gain = mix / 100. Wet RMS equals input RMS within 1.5 dB for every reverb type and decay.
4. **Dry paths are delay-matched** and latency is constant when a module is off. The de-esser is the exception to
   fading: its crossover always runs and only its reduction ramps, because fading an LR4 allpass against the dry
   signal would notch the crossover frequency.
5. **Tuning is off by default.** Full correction to Chromatic before a key is set can pull notes to a wrong semitone.

Input is 0.5 (L + R), or the active side at unity. Loudness is measured as RMS over active voice, after the sum.

## 2. Module targets

**Gate.** 10 ms RMS detector behind a 100 Hz high-pass. Closes 4 dB below the opening threshold after a 60 ms hold.
Opens to 90% in about 1.4 ms; `gateRelease` is the time to 90% closed. Never attenuates more than `gateRange`.

**EQ.** Low cut 18 dB/oct and high cut 12 dB/oct, Butterworth. Body shelf 180 Hz, Q 0.7. Mud bell Q 1.2. Presence
bell Q 0.8. Air shelf 10 kHz, Q 0.6. Within 1 dB of the analogue curve up to 16 kHz, also at 44.1 kHz.

**De-esser.** LR4 split at `deessFreq`; only the high band is reduced. The detector compares the high band with the
full signal: reduction starts at -12 dB and is complete at -3 dB, so take level does not matter. Fades out between
-50 and -55 dBFS. Attack 1 ms, release 60 ms, maximum = amount x 12 dB. Turkish "ş" and "ç" sit lower than "s":
try 3.5 to 5 kHz.

**Leveler.** 50 ms RMS, threshold -26 dB, 4:1, knee 10 dB, attack 30 ms, release 300 ms blending into 1.5 s.
Gain = amount x (6 dB - reduction): a voice at -18 dBFS RMS passes at unity.

**Compressor.** Feed-forward, log domain, knee 6 dB. Detector = the larger of 10 ms RMS and peak - 6 dB. A sine at
-10 dBFS RMS with default threshold and ratio is reduced by 7.1 dB. Makeup acts on the wet path before `compMix`;
there is no hidden makeup. `compOn` switches leveler and compressor together.

**Saturation.** Goal: heard from low settings on, even steps over the whole knob, no mud, no fizz, no volume trick.
Total harmonic distortion for a 1 kHz sine at -18 dBFS RMS (0.1 had 0.5 / 3 / 10% for Tape at 15 / 50 / 100%):

| Type | Character | 15% | 30% | 50% | 100% |
|---|---|---|---|---|---|
| Tape | symmetric, odd harmonics, up to 3 dB less top | 2% | 4.5% | 8% | 17% |
| Tube | asymmetric, second harmonic dominant | 4% | 7.5% | 12% | 22% |
| Hard | tight-knee limiting, odd harmonics | 4% | 8% | 14% | 26% |

- *Band-aware.* Only a band is driven: 6 dB/oct below 250 Hz, 12 dB/oct above 4.5 kHz. The output is the untouched voice
  plus what the curve added to that band. A strong fundamental therefore does not modulate the formants (mud), and
  an "s" leaves no difference tones among the words. What is added passes an 8 kHz low-pass, so harmonics give presence
  up to there and little fizz above. With no drive the voice passes unchanged.
- *Follows the take.* The drive follows the phrase level (`src/dsp/PhraseLevel.h`) by 0.8 dB per dB, from +15 to
  -9 dB. A take at -30 dBFS saturates nearly like one at -12. Within a phrase the dynamics act on the curve in full.
  It rises in 50 ms, so a loud entry does not burst; a take far below -18 dBFS needs two to three seconds to settle.
- *Same loudness.* A table for an average voice (Laplace distribution) reacts at once; a slow comparison of input and output
  (0.7 s, only while somebody sings, at most 6 dB) corrects the rest. RMS and K-weighted level (ITU-R BS.1770) stay
  within 1 dB for test voices of 110 to 320 Hz at -12 to -26 dBFS and any drive.
- *Cost of density.* High drive lifts quiet detail in the driven band: about 2 dB at 20% Tape, 10 dB at 100% Hard.

4x oversampling at 44.1/48 kHz, 2x at 88.2/96, none above. Aliasing measured below -95 dB up to 20 kHz at full drive; the
limit in the tests is -70 dB. Principles: waveshaping and pre-emphasis as in U. Zoelzer (ed.), "DAFX: Digital Audio
Effects" (2011), ch. 4.

**Doubler.** Dry centre untouched. Two voices, 17 ms / -7 cents left and 26 ms / +7 cents right, slow random drift of
2 cents, high-pass 180 Hz, each -6 dB at 100%. At 30% the mono sum ripples by at most 1.5 dB.

**Sidechain (Reverb and Delay).** While the singer sings the space steps back; when the phrase ends it blooms.
The ear is a 10 ms RMS level compared with the running phrase level. Within 8 dB of the phrase counts as singing, 16 dB below it
does not, so the depth is the same for takes at -12 and at -30 dBFS while breaths and room noise are ignored. The phrase level rises in
50 ms, sinks 3 dB/s while somebody sings (12 dB/s when a line stays quieter for half a second) and stands still in
pauses. Attack 12 ms. A 110 ms hold bridges stop consonants: gaps up to 100 ms leave no ripple, 140 ms less than 1 dB.
Everything is smoothed in dB (side-chain practice as in Giannoulis, Massberg, Reiss, "Digital Dynamic Range
Compressor Design", JAES 60(6), 2012).

**Delay.** 200 Hz high-pass and tone low-pass (2 to 12 kHz, logarithmic) inside the feedback loop. Duck up to 12 dB on the
sidechain above, release 100 ms. Time changes crossfade over 50 ms. 120 BPM without a host tempo.

**Reverb.** `reverbDecay` is T60 at 1 kHz within 10%; T60 at 8 kHz is about half. Plate: dense at once, no early
reflections. Hall: early reflections 20 to 80 ms, slow build. Room: 5 to 35 ms, short lines. Modulation 0.3 to 0.8 Hz
without audible pitch movement. Send high-pass 200 Hz, low-pass 3 to 14 kHz from tone.
`reverbDuck` is the one control of the sidechain: at 100% the whole tail drops by 13 dB and the band around 2.5 kHz,
where words are understood, by 6 dB more. The default of 60% gives 8 dB at 700 Hz and 11 dB at 2.5 kHz. The release follows the
decay (50 ms per second of T60, 60 to 150 ms): a short tail must be uncovered quickly or nothing of it is left. With
1.6 s it is half open 235 ms and open 365 ms after the last word. The default mix went from 14 to 20% with it: about 2 dB
drier than 0.1 under the words and 2 dB wetter in the gaps. The delay enters the reverb at the level it is heard.

**Limiter.** Stereo linked, 1.5 ms look-ahead, release 80 ms, 4x inter-sample peak reading. It aims 0.15 dB below the
ceiling; true peaks stay within 0.3 dB of it.

## 3. Gain staging

Active-voice RMS with default settings:

| Input | EQ, de-esser | Leveler | Compressor | + makeup 3 dB | Saturation | With sends |
|---|---|---|---|---|---|---|
| -18 | -18 | -18 | about -21 | -18 | -18 | about -17.5 |

Average compressor reduction is 2 to 3 dB, 5 to 7 dB on loud syllables. Sensible output is -18 to -14 dBFS RMS: this
is a track, not a master. More than 3 dB of limiting means the output is too hot. Podcasts are commonly delivered at
-16 LUFS stereo or -19 LUFS mono.

**Quiet recordings.** Set `inputGain` = -18 - loudness, limited so that peaks stay below -6 dBFS (-35 dBFS needs +17).
Do not use makeup for this: the signal would never reach the compressor threshold. Noise rises equally, so set
`gateThreshold` to the boosted noise floor + 8 dB. With less than 30 dB between voice and noise, limit `gateRange` to
10 to 12 dB and the leveler to 30%, and tell the user.

## 4. Styles

All are starting points (T). Parameters that are not listed stay at their default.

| Style | Defining decisions | Why |
|---|---|---|
| Dark atmospheric trap | tune 10 ms; air -2; high cut 11k; tape 30%; hall 3.2 s at 30%, duck 60; 1/4D delay 14% | dark top leaves room for long space |
| Bright modern pop | tune 30 ms; mud -3; presence +2; air +4; ratio 4, leveler 45; tape 15%; plate 1.4 s at 17%, duck 60 | forward, steady, sheen |
| Hard-tuned melodic rap | tune 0 ms; humanize 0; attack 3 ms; air +3; tape 25%; doubler 25; 1/4 delay 14%; plate 1.8 s at 19%, duck 60 | audible note steps, dense level |
| Intimate R&B | tune 60 ms, humanize 50; body +1.5; ratio 2.5, attack 15 ms; tube 22%; plate 1.8 s at 19%, duck 50; de-ess 45 | keeps runs and breath |
| Raw boom-bap rap | tune off; ratio 5, attack 12 ms; presence +2; tape 40%; delay off; room 0.4 s at 6%, no duck | consonant punch, dry |
| Lo-fi | low cut 250; high cut 4.5k; tape 60%; air 0; room 0.6 s at 11%, duck 20; delay tone 20 | band limiting is the effect |
| Arabesk, arabesk-rap | tune 120 ms, amount 40, humanize 70; presence +2; leveler 50; tube 20%; hall 2.8 s at 27%, duck 50; 1/4 delay 16%, feedback 35 | hard semitone tuning destroys koma intervals and ornaments |
| Drill | tune off; low cut 110; mud -3; ratio 6, attack 4 ms; hard saturation 25%; 1/8D delay 7%; plate 1 s at 10%, duck 60 | clears sliding 808s, aggressive |
| Spacious ballad | tune 80 ms, humanize 60; ratio 2.5, attack 20 ms; leveler 45; tube 12%; hall 3.5 s at 30%; pre-delay 60 ms; duck 60 | dynamics kept, words ahead of the tail |
| Clean podcast | tune, delay, reverb, saturation off; low cut 90; mud -2; ratio 3, leveler 60; gate range 10; de-ess 40 | intelligible and even, no effects |

A room of half a second glues the voice to the beat and ends before the next word: it is ducked little or not at all.

**Established practice:** subtractive EQ before compression, serial light compression, filtered and ducked sends,
pre-delay for clarity. **Taste:** saturation amounts, reverb type per genre, darkness, tuning speed.
