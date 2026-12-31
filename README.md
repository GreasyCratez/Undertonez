# GreasyCratez Undertonez 0.1.0

![Undertonez](docs/screenshots/undertonez.png)

Standalone instrument • own skin • standard MIDI • 21 December 2026

A subharmonic synthesizer for Akai MPC standalones. Ordinary synths stack overtones above the note; this one plays
**undertones** below it. Each of its two **manuals** has a sawtooth master at the pitch of the key and three
**dividers**, each set to a whole number from 1 to 24: `/ 2` is an octave below the key, `/ 3` an octave and a fifth,
`/ 4` two octaves, `/ 5` a major third below that. The dividers are locked to their master cycle for cycle, like the
dividers of the 1930s string-manual instruments, so the chord a key plays never beats or drifts. Set a manual to
`/ 4 / 5 / 6` and one key plays a pure minor chord.

Then it moves: four **rhythm** clocks divide the MPC's tempo and step two four-step **sequences** through pitches or
through the undertones themselves, and **Pulse** makes every undertone beat at its own division of the tempo, so a
held chord becomes a polyrhythm.

## Status (honest)

- **Tested on an MPC Key 61 (MPC OS 3.11)**: version 0.1.0 runs there, see `tested.json`. It has not been run on other
  MPC models.
- **Built and tested on the PC** (2026-12-21): engine probe (the master plays A4 at 440.000 Hz; dividers / 2, 3, 5, 7,
  16 and 24 play exactly pitch / n; off-harmonic power -47 dB at C4, -42 dB at C6, -36 dB for a master at C7; the
  rhythm clock free-running and following the song position; Pulse; every program finite, under full scale,
  balanced left / right and silent after release; display limits; a random stress run at 44.1 / 48 / 96 kHz), SDK
  validator 0 errors / 0 warnings, host simulator 19 passed / 0 warnings / 0 failures, preset report PASS, logo check
  PASS, native + arm32 + arm64 builds, desktop editor snapshot of all eight tabs, previews of all eight pages looked at.
- The 28 programs were levelled by measurement (-19 dB RMS for a held chord; plucked, sequenced and pulsed ones are
  held to the same peak instead). Demo renders: `python tools/build_all.py
  --wav` writes one WAV per program to `build/demo/`.
- Worth watching on an MPC: the string window (eight pictures and two rows of step lights that the plugin moves about
  12 times a second, at most four a time), and the clock following the MPC's song position (the PC checks used a
  simulated transport).
- CPU on the PC: four voices of the first program use about 1.5 % of one core; the heaviest setting (six voices, all
  eight oscillators as squares, noise, both formants, pulse) 2.2 %. The MPC's processor is several times slower; no
  hardware figure is claimed. If the CPU meter climbs: lower **Voices** (PLAY).

## Pages

| Key | Page | What is on it |
|---|---|---|
| 1 | **MIXTUR** | The string window (one string per oscillator: its brass bridge stands at the divider, since an undertone / n is a string n times as long, and the string glows as loud as it sounds; the sequences' step lights); MANUAL A and MANUAL B: Sub 1-3 (the dividers) and Level; PITCH: B Interval, Detune, Glide, Octave |
| 2 | **MIXER** | A MIX and B MIX: Master and Mix 1-3; WAVE: A Shape, B Shape (sawtooth to square), Noise, Color; BODY: Spread, Drift, Tube Drive |
| 3 | **FORMANT** | Two formant filters side by side: Freq, Reso, Level, Type (Off / Low / Band); MOVE: Envelope, Key Track, Velocity, Pressure |
| 4 | **ENV** | Loudness envelope, formant envelope, LFO (Rate, Shape, Sync, Fade), DEPTH (Vibrato, Formant, Tremolo, Wheel Vib) |
| 5 | **RHYTHM** / **PULSE** | RHYTHM: four clocks (every 1-16 steps), which sequence each one steps, the two sequences' four steps. PULSE: what each sequence moves, Trigger, Pulse (amount, Rate, Under / Over, Length), Clock Rate and Run |
| 6 | **FX** / **PLAY** | Chorus, delay (in time with the MPC), reverb, Drive, Low, High, Volume. PLAY: Voices (Mono, Legato, 2, 4, 6), Bend, Fine Tune, Velocity, Pressure |

Every page is laid out in vertical columns of four for the Q-Links.

## Playing it

- **Octave** (MIXTUR) lifts the masters, so the undertones land where you want them. For chords of undertones turn
  the Masters down (MIXER) and Octave up.
- **Mono or Legato with Glide** slides between notes like a wire pressed on a rail; **Pressure** (PLAY) lets you swell
  a note by leaning into the pad or key.
- **Rhythm**: route a clock to a sequence (RHYTHM, ROUTE column), give the sequence some steps, and say what it moves
  (PULSE page: a manual's pitch in semitones, or its three dividers). Two clocks on one sequence make uneven patterns.
  Trigger = Retrigger restarts the envelopes on every step. With the MPC stopped the clock runs at the MPC's tempo and
  restarts with the first key you press (Clock Run = Keys); while the MPC plays it follows the song position.
- **Pulse**: every undertone beats by itself. Under: `/ 3` once every three Pulse periods. Over: three times a period.

## Not in this version

No MPE, no desktop (MPC software) layout (the desktop shows the touch pages side by side), no switching between
stored mixtures, no scale quantize for the sequences, no frequency shifter, no BENT page, no hardware-controller CC
map. Changing a divider while its note sounds makes a small click, like a switch.

## Install

Copy the folder `GreasyCratez - VST - Undertonez` into a `VST2 Plugins` folder on a drive of your MPC. The MPC needs
MPC OS 3.10.1 or later, and External plugins switched on: Preferences → Enhancements (Beta) → Enable Enhancements and
External Plugin Support. It is an instrument, so it does not run on the MPC Sample.

## Building

`python tools/build_all.py` from this folder (inside the MPC Plugin SDK at `plugins/Undertonez`): parameter contract,
factory bank, engine probe, native build, skin, logo check, tile, arm32 + arm64, host simulator, preset report,
previews, zip. The panel plates in `tools/chassis/` are baked art: `python tools/panel_paint.py`, then
`blender -b -P tools/render_plates.py -- --page <PAGE>` for each page (Blender 5.x); the normal build never runs Blender.

How it works and what was read: [docs/DESIGN.md](docs/DESIGN.md). All DSP is our own; no code or samples from anyone
else.

## Contact

Greasy.wtf: https://greasy.wtf/cratez

## Licence

MIT, Copyright (c) 2026 GreasyCratez. Fonts: Barlow Semi Condensed and Titillium Web (SIL Open Font License, see
`tools/fonts/`).

More plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).
