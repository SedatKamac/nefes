# Tuner design record

Code: `PitchDetector` -> `PitchCorrector` -> `PsolaShifter`, joined by `Tuner`. `PitchRing.h` is a ring
buffer addressed by absolute sample time, which is why results never depend on the host block size.

## Latency

Studio: 3 periods of 65 Hz + 2 ms, whatever the range. Live: 1.75 periods of the lowest pitch + 2 ms.

| Mode | Range | Pitches | At 48 kHz |
|---|---|---|---|
| Studio | all | as below | 2311 samples, 48.1 ms |
| Live | Auto | 65-1100 Hz | 1388 samples, 28.9 ms |
| Live | Low | 65-350 Hz | 1388 samples, 28.9 ms |
| Live | Mid | 100-600 Hz | 936 samples, 19.5 ms |
| Live | High | 150-1100 Hz | 656 samples, 13.7 ms |

Studio looks ahead, so each grain uses the pitch measured at its own centre. Live holds the newest estimate.

## Detector

- 50 Hz high-pass, 3.3 kHz linear-phase low-pass, search at about 12 kHz, one frame every 2 ms.
- Candidates from the YIN cumulative mean normalised difference (de Cheveigne & Kawahara 2002), refined with
  the normalised difference (McLeod & Wyvill 2005) at full lag resolution and a parabola.
- Two views of the signal, plain and with the low end tilted down (1 kHz corner); each candidate keeps the
  cleaner one. Breath hides the bright view. A first formant below the pitch hides the plain view and used
  to cause sub-octave errors on high notes.
- Fixed-lag Viterbi tracking: 3 frames in Studio, none in Live. Octave cost 0.06 per octave: 0.03 lets
  sub-octaves through, 0.09 starts to cause upward errors.
- Voicing: enter below 0.15 aperiodicity on two frames, leave above 0.30 on two frames, plus level and
  high-band ratio. A fall faster than 1 dB/ms blocks entry: in vocal fry the formant rings after each pulse
  and looks like a 700 Hz note. A leap of more than 0.6 octave between frames ends the voiced run.

## Corrector

- Smooths the correction, not the pitch, so vibrato faster than the retune time survives. 0 ms is exact.
- A new note needs 20 cents past the midpoint for 15 ms (hard; 45 ms if under 35 cents past) to 60 ms (20 ms
  speed and slower), or a vibrato-averaged pitch past it, or a decisive move. The first 60 ms of a phrase may revise freely.
- Held notes are judged again on their centre, because that hysteresis alone let a scoop choose the wrong note
  for good. The first verdict needs 3 cents past the midpoint: after 100 ms if the pitch is steady, else on the
  mean of a 200 ms vibrato cycle. Later ones need 8 cents plus a share of the swing, so the note cannot alternate.
- Movement within the swing a note already had is vibrato and never switches it. The newest 80 ms do not count
  towards that swing: this must stay longer than the 60 ms wait, or a new note excuses itself.
- A correction of an earlier choice glides (40 ms time constant); a sung step of 60 cents or more jumps.
- A history spanning over 3 semitones holds octave errors, so it gives no verdict.
- Stated settling time: 0.55 s from onset, for notes 30-40 cents off (with random pitch jitter, 0 to 5 of 13,500 takes stay on the wrong note, depending on the draw).
- Rejected: only narrowing the margin and lengthening the opening; QA measured 4-8 cents more
  vibrato swing with it.
- Humanize adds up to 150 ms from 120 ms of note age, faded out below 10 ms speed, so 0 ms stays hard.
- Amount scales cents. Transpose is added after snapping and included in `targetHz()`.

## Shifter

- TD-PSOLA (Moulines & Charpentier 1990), fractional synthesis marks, 32-tap sinc reads. Formant shift
  resamples the grains (Lent 1989; Bristow-Johnson 1995). Gain is sqrt(formant ratio / pitch ratio).
- Analysis marks follow the waveform by correlation (Verhelst & Roelands 1993). Window centres drift towards
  the pulse energy separately; moving the marks themselves would detune the output.
- Unvoiced sound is the delayed input, bit for bit. A run starts on a grain aligned with the input, so dry and
  wet windows sum to one. At the end the fade is levelled by the measured similarity of the two.
- Grains are planned before the next window opens. Planning late opened windows midway and clicked.

## Known limits

Dry, single voice only. Below 65 Hz (or the range minimum) the voice passes untuned. Very breathy sound, under
about 10 dB harmonic-to-noise ratio, is partly left alone and can drop an octave on open vowels near 300-500 Hz.
Voiced fricatives are either tuned or passed as a whole. Vibrato wider than about +-90 cents in Chromatic can
flip notes at 0 ms speed; choosing the scale fixes it. Notes shorter than about 0.25 s, sung over 30 cents off, can
end before they are corrected. At 0 ms, a note with vibrato near a midpoint can flip, with full steps, until it
settles. A trill within the swing already sung can be taken for vibrato. All tests use synthetic voices: real vocals still need listening.

`tests/test_tuner.cpp` holds the acceptance tests; `tests/PitchMeasure.h` measures independently of the detector.
