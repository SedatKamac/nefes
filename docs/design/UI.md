# Nefes: interface design

**Purpose.** Get a recorded or live vocal from raw to finished without leaving one window: say what you want,
set the song's key, adjust by ear.
**Audience.** A home producer working in Turkish, on one screen, next to a DAW. Knows what a reverb is, does not
want to learn a new vocabulary.
**Tone.** Calm, plain, exact. The plugin says what it did and what to do next. No slogans.

**One idea: you see your voice being moved.** Coral is always the raw voice and whatever is taken from it.
Turquoise is always the corrected result. In the pitch display the gap between the two lines is filled, so the
amount of autotune is a visible area, not a number. The same coral marks gain reduction everywhere else.

## Colour (contrast measured on `ground`)

| Token | Hex | Meaning |
|---|---|---|
| ground / plane / raised | 12191F / 1A242C / 25323C | window, working areas, selected module and fields |
| line / track | 3A4A55 / 465965 | hairlines, knob tracks (never text) |
| text / soft | F3F0E6 / AEBBC2 | 15.6:1 / 9:1 |
| paper / ink | EAE4D3 / 172027 | the prompt field, the only light surface: 13:1 |
| saffron | F2BC4B | your choice or your next step: key, style, submit |
| coral | FF8B6A | raw voice, gain reduction |
| turquoise | 4FD1C1 | corrected voice, shaping knobs |
| cobalt | 86ADFF | space: doubler, delay, reverb |
| alarm | FF6464 | clipping only |

Colour never carries meaning alone: the edited style says "düzenlendi", switches change shape, states have text.

## Type

Liberation Sans, bundled. System fonts freeze the window under Wine. 23 bold wordmark, 17 prompt, 15 bold section, 13 body and names,
12 labels and values, 11 axis marks. Nothing below 11 at 100%. Sentence case.

## Two views

Everybody starts in **Basit** (simple). **Gelişmiş** (advanced) has every control and is one click away, in the
same corner of both views. The question for each element of the simple view: does somebody who has never mixed
need it to get a good vocal?

| Simple view | Parameter | Why it is there |
|---|---|---|
| Text request, styles, Sesimi dinle | | the three ways to a good sound without knowing any term |
| Autotune, key, scale | tuneOn, tuneKey, tuneScale | a wrong key is the most common way to a bad result |
| Doğal - Robotik | tuneSpeed, drawn backwards | the one autotune decision people hear; the ends explain it |
| Nota ekranı | | shows that the plugin hears you and what it does |
| Parlaklık | eqAirGain | bright or dark is the first thing people ask for |
| Kompresör | compMix | 0 is none, 100 is the whole setting of the style, and the loudness stays |
| Doygunluk, Delay, Reverb | satDrive, delayMix, reverbMix | the effects people know by name |
| Söylerken reverb kısılsın | reverbDuck, on above 0 | automatic; only wanted or not wanted |
| Giriş, Çıkış | inputGain, outputGain | too quiet and too loud are beginner problems |

Left out, because the style sets them well: gate, de-esser, doubler, limiter, all frequencies and times, humanize,
transpose, formant, voice range, latency.

Rules of the simple view:

- **One dial is one real parameter.** Automation, undo and the advanced view always tell the same story.
- **Threshold is not used for Kompresör:** more of it also makes the voice quieter, which sounds like a mistake.
- **A dial of a module that is off is grey and says "Kapalı".** Turning it switches the module on, because
  whoever turns Reverb wants reverb. Only the user's own gesture does that, never automation or a style.
- **Parlaklık has no switch.** It would turn off the whole EQ with its low cut, and 0 dB is already "off".
- Click targets are 40 px high (switches under the dials 34 by 60), dials about 80 px across.

The choice of view belongs to the project: it is saved with it, is no parameter, and undo and A/B do not touch it.

## Layout, one scale transform from 70% to 200%

    Simple, 840 x 610
    0-52     wordmark | Geri al | A B | Sesimi dinle | Basit Gelişmiş
    60-140   prompt (paper) + Uygula, reply line under it
    140-598  styles (178, rows of 40) | autotune, below it the five dials | in/out (82)

    Advanced, 1088 x 660
    0-88     wordmark | prompt + Uygula | Geri al | A B | Sesimi dinle | Basit Gelişmiş, reply line under it
    88-400   styles (168) | autotune: key row and scale, pitch display, knobs | in/out (82)
    406-552  the chain in signal order; the on/off nodes sit on one signal line
    552-660  detail strip of the selected module: remaining knobs and a graph

Areas are separated by space and hairlines, not boxes. The selected module and the detail strip share one
surface, so it reads as an open tab. Knobs you reach for often are in the chain, Reverb Duck among them; the strip
has the rest.

**Window.** Changing the view changes the window and keeps the user's scale, unless the bigger view would leave the
screen. If the host keeps its window as it is, the view is scaled into it with the ground colour around it, and the
user's scale comes back with the other view.

## States

- **Reply line** (one line, or two smaller ones, never squeezed)**:** hint when empty, last reply, "anlamadım" with an example, listening, done, too quiet.
- **Styles:** none, current (saffron bar and bold), current and edited (tag "düzenlendi").
- **Autotune:** off (raw line only), on without a scale (a saffron row asks for the key and
  offers Majör, Minör or "Kromatik kalsın"; the pitch display gets shorter and is never covered),
  in the simple view it asks in plain words without buttons),
  on with a scale (scale lanes, target lane lit; legend and note name have their own row, the plot shows only the voice), no voice yet (one sentence saying what will appear).
- **Key offer:** when the key heard in the singing is certain and is not the chosen one, a row in both views says
  "Tonun A minör gibi duruyor." with Kullan and a cross. It only shows while autotune is on. The relative major or
  minor counts as the same key. Using it is one undo step. Using it, closing it, or choosing a key while it is
  open settles the matter for this project: it does not come back, also not after undo or reopening.
- **Modules:** on (filled node), off (hollow node, knobs turn grey but still work).
- **Undo:** disabled when there is nothing to undo. It takes back requests, styles, key offers, Sesimi dinle and every change
  made by hand. One drag is one step; wheel notches, arrow keys and clicks on the same control less than 0.7 s apart are one
  step together. A dial that also switches its module on is one step. Automation makes none. The view is not part of it.
  Controls report nothing: `HandEdits` watches the parameter gestures that only the window opens.
- **Delay:** synced shows a note value, free shows milliseconds; the unused one is disabled.

## Interaction

Knob: drag up and down, Shift for fine, double-click for default, wheel, click the value (or Enter) to type, arrow
keys, Page Up/Down, Home/End, Delete resets. Choices: click, wheel or arrows. All controls take Tab focus and
then draw a paper-coloured ring (never after a mouse click), have an accessible title and value, and one Turkish sentence as tooltip.
Tooltips wait one second and open above or below the control, beside it in the style list.

One 30 Hz timer reads the meters. Each component repaints only when its value moved, and only that part; the pitch
display stops when there is nothing to draw. No drawing work ever happens on the audio thread.
