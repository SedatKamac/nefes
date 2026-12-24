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

System sans through JUCE, no bundled fonts. 23 bold wordmark, 17 prompt, 15 bold section, 13 body and names,
12 labels and values, 11 axis marks. Nothing below 11 at 100%. Sentence case.

## Layout, 1040 x 660, one scale transform from 70% to 200%

    0-88     wordmark | prompt (540 wide, paper) + Uygula | Geri al | A B | Sesimi dinle
             reply line under the prompt
    88-400   styles (168) | autotune: key row and scale, pitch display, knobs (754) | in/out (82)
    406-552  the chain in signal order; the on/off nodes sit on one signal line
    552-660  detail strip of the selected module: remaining knobs and a graph

Areas are separated by space and hairlines, not boxes. The selected module and the detail strip share one
surface, so it reads as an open tab. Knobs you reach for often are in the chain; the strip has the rest.

## States

- **Reply line** (one line, or two smaller ones, never squeezed)**:** hint when empty, last reply, "anlamadım" with an example, listening, done, too quiet.
- **Styles:** none, current (saffron bar and bold), current and edited (tag "düzenlendi").
- **Autotune:** off (raw line only), on without a scale (a saffron row asks for the key and
  offers Majör, Minör or "Kromatik kalsın"; the pitch display gets shorter and is never covered),
  on with a scale (scale lanes, target lane lit), no voice yet (one sentence saying what will appear).
- **Modules:** on (filled node), off (hollow node, knobs turn grey but still work).
- **Undo:** disabled when there is nothing to undo.
- **Delay:** synced shows a note value, free shows milliseconds; the unused one is disabled.

## Interaction

Knob: drag up and down, Shift for fine, double-click for default, wheel, click the value (or Enter) to type, arrow
keys, Page Up/Down, Home/End, Delete resets. Choices: click, wheel or arrows. All controls take Tab focus and
then draw a paper-coloured ring (never after a mouse click), have an accessible title and value, and one Turkish sentence as tooltip.
Tooltips wait one second and open above or below the control, beside it in the style list.

One 30 Hz timer reads the meters. Each component repaints only when its value moved, and only that part; the pitch
display stops when there is nothing to draw. No drawing work ever happens on the audio thread.
