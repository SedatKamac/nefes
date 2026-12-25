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
The latency is set by the lowest pitch, so for a higher one part of it is spare: about 20 ms at 200 Hz in Studio
and 6 ms in Live. When the corrector changes its mind it rewrites up to 12 past frames; those not sung out yet follow.

## Detector

- 50 Hz high-pass, 3.3 kHz linear-phase low-pass, search at about 12 kHz, one frame every 2 ms.
- Candidates from the YIN cumulative mean normalised difference (de Cheveigne & Kawahara 2002), refined with
  the normalised difference (McLeod & Wyvill 2005) at full lag resolution and a parabola.
- Two views of the signal, plain and with the low end tilted down (1 kHz corner); each candidate keeps the
  cleaner one. Breath hides the bright view. A first formant below the pitch hides the plain view and used
  to cause sub-octave errors on high notes.
- Fixed-lag Viterbi tracking: 3 frames in Studio, none in Live. Octave cost 0.06 per octave: 0.03 lets
  sub-octaves through, 0.09 starts to cause upward errors. That holds for clear frames only, see the next points.
- Unclear candidates (over 0.10 aperiodicity) are measured again over the whole window. In breath the short figure
  scatters so much that a steady voice kept dropping out; whispered resonances lose their rhythm and fail it.
- Noise shaped by the first formant repeats better over two or three periods than over one. The noisier the frame's
  best candidate, the higher the octave cost (0.9 per unit of aperiodicity over 0.03) and the cost of leaving the
  range of the voice (0.6 octave around a 1 s average of clear frames). Scaling the cost by each candidate's own
  noise made it worse: the wrong period looks cleaner and pays less. Whitening did not help either.
- Voicing: enter on two frames below 0.25 over the whole window, or below 0.15 short and 0.30 whole; leave on two
  frames above 0.30 short and 0.50 whole, plus level and high-band ratio. A fall faster than 1 dB/ms blocks entry: in vocal fry the formant rings after each pulse
  and looks like a 700 Hz note. A leap of more than 0.6 octave between frames ends the voiced run.

## Corrector

- Smooths the correction, not the pitch, so vibrato faster than the retune time survives. 0 ms is exact.
- Opening: after every gap over 20 ms the note is chosen afresh and may be revised for 60 ms, up to 120 ms while the
  pitch still moves. It is judged where a scoop will land: pitch + 35 ms x slope, for slopes over 4 semitones/s after
  taking off 1.5 standard errors (without that, rough voices looked like scoops).
- Later a new note needs 20 cents past the midpoint for 15 ms (hard; 45 ms if under 35 cents past) to 60 ms (20 ms
  speed and slower), or 20 ms at rest within 35 cents of it, or a vibrato-averaged pitch past it, or a decisive move.
  A crest of vibrato is flat for only 10 to 15 ms. Shorter waits (50 and 15 ms) followed slides better still, but
  let wide vibrato flip held notes at 25 ms speed.
- Held notes are judged again on their centre, because that hysteresis alone let a scoop choose the wrong note
  for good. The first verdict needs 3 cents past the midpoint: after 100 ms if the pitch is steady, else on the
  mean of a 200 ms vibrato cycle. Later ones need 8 cents plus a share of the swing, so the note cannot alternate.
- Last word: after 0.32 s, a 0.1 s average over 6 cents past the midpoint for 0.1 s wins, so no note stays wrong for good.
- Movement within the swing a note already had is vibrato and never switches it. The newest 80 ms do not count
  towards that swing: this must stay longer than the 60 ms wait, or a new note excuses itself.
- A correction of an earlier choice glides (40 ms time constant); a sung step of 60 cents or more jumps.
- A history spanning over 3 semitones holds octave errors, so it gives no verdict.
- Stated settling time: 0.55 s from onset, for notes 30-40 cents off (with random pitch jitter, 5 to 9 of 13,500 takes need longer, all under 1.2 s; none stays wrong. In 0.1 it was 0 to 5, but some never settled).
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

The shifter was not changed for 0.2: in the benchmark it adds no measurable noise or clicks, so nothing was left to gain there.

## Key finder

`KeyFinder` hears every detector frame, whether the tuner is on or not, and never affects the sound.

- Notes: pitch smoothed over 40 ms that stays within 60 cents, 120 ms or longer, its first 60 ms ignored. Weight is the
  square root of the length. The last note before 0.35 s of silence also counts as a phrase end.
- Every note adds a log likelihood to 24 keys x 9 tunings (-40 to +40 cents from the reference): a mixture of normal
  curves, 25 cents wide, around the degrees. The degree weights are ours, in the spirit of Krumhansl & Kessler (1982)
  and Temperley (2007), with notes outside the scale made rare.
- A major key and its relative minor share their notes, so certainty is about the pair; the tonic is chosen by the
  degree weights and phrase ends. Tuning is right with either.
- `ready` needs 97 % for the pair, 8 notes, and a clear gain over "any pitch is as likely", which speech and atonal
  lines do not reach. Tunings nearly halfway between two keys are refused.
- Memory fades over 80 notes, with a second one over 16. If the short one is sure of another key it takes over; if it
  merely doubts the current answer, the answer is withdrawn.
- One packed atomic word carries the answer. `reset()` and `prepare()` keep what was learnt, because hosts call them at
  every start of playback.
- Limits: melodies of five notes or fewer fit several keys and mostly stay undecided. Only major and minor are
  answered; Dorian and Phrygian songs give the major or minor key with the same notes. A song tuned off the reference
  gets the right key, but `Reference` still has to be set by hand.

Held-out melodies (800 takes of 40 s, voices and seeds not used for tuning): right 75 %, relative key 6 %, wrong 0.25 %,
not ready 18 %; ready after 20 s (median), 32 s (90 %). Speech, rap and chant with free pitches (1600 takes of 80 s):
never ready. After a change of song the old key stays on offer for about 7 s, the new one is ready after 27 s.
Twelve traditional tunes in all keys: 92 % right, none wrong, the rest not ready.

## Benchmark

`tests/SungTake.h` sings melodies in a key with known intended notes (off-pitch, scoops, slides, vibrato, trills,
consonants, breath, fry, room noise, echo); `tests/TuneBench.h` scores the output audio at 0 ms speed.
`NEFES_BENCH=10 nefes_tests --gtest_filter=TuneQuality.fullTable` prints it. Studio, 0.1 -> 0.2:

| | Development, scale set | Held-out, scale set | Held-out, Chromatic |
|---|---|---|---|
| Right note (15 cents) after 100 ms, % | 90.7 -> 94.5 | 90.5 -> 94.6 | 84.9 -> 90.3 |
| after 200 ms, % | 91.3 -> 94.2 | 91.7 -> 96.0 | 89.3 -> 94.0 |
| after 300 ms, % | 91.9 -> 94.1 | 92.4 -> 95.2 | 90.6 -> 93.4 |
| Time on a wrong note, % | 3.2 -> 2.4 | 3.9 -> 2.7 | 6.2 -> 4.5 |
| Time over 15 cents off, % | 10.0 -> 7.5 | 8.6 -> 5.6 | 11.8 -> 8.1 |
| Unwanted note changes per note | 0.31 -> 0.15 | 0.21 -> 0.09 | 0.42 -> 0.21 |
| Voiced frames missed, % | 11.7 -> 8.7 | 7.8 -> 4.7 | same |
| Unvoiced frames called voiced, % | 0.01 -> 0.12 | 2.3 -> 3.6 | same |
| Noise added, median dB | -0.46 -> -0.54 | -0.40 -> -0.46 | -0.41 -> -0.46 |
| Clicks per second | 0 -> 0 | 0 -> 0 | 0 -> 0 |

How held-out it is: these four voices were scored once before the last changes (octave costs, vibrato hold, rest time).
Wide vibrato did badly there, which prompted a development voice like it and a longer hold. The table is a later run
on new seeds of the same voices, so read it as unseen melodies rather than fully unseen voices.

The held-out unvoiced figure comes from the echo voice; about 80 % of those frames have the pitch of the note still ringing. For low voices the 40 ms
ruler itself reports about 7 % wrong notes on a perfect take, so their rows are pessimistic in both versions.
Breathy voices (13 dB harmonic-to-noise), detector alone, 24 unused seeds: missed 19.6 -> 12.1 %, octave errors
2.9 -> 0.3 %, dropouts 5.8 -> 1.0 per second.

## Known limits

Dry, single voice only. Below 65 Hz (or the range minimum) the voice passes untuned. Very breathy sound, about
7 dB harmonic-to-noise ratio, is still left alone for a third of the time.
Voiced fricatives are either tuned or passed as a whole. Vibrato wider than about +-90 cents in Chromatic can
flip notes at 0 ms speed; choosing the scale fixes it. At 10 ms speed and slower, wide vibrato in
Chromatic flips long notes slightly more often than in 0.1 (0.3 % of the time, was 0.1 %). Short notes, sung over 30 cents
off in Chromatic, can end before they are corrected. At 0 ms, a note with vibrato near a midpoint can flip, with full steps, until it
settles. A trill within the swing already sung can be taken for vibrato. All tests use synthetic voices: real vocals still need listening.

`tests/test_tuner.cpp` holds the acceptance tests; `tests/PitchMeasure.h` measures independently of the detector.
