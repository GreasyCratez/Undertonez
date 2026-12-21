# Undertonez: design notes

An original subharmonic synthesizer for the MPC. It is not a copy of any one instrument: it takes one idea each from
the family below and puts them in one voice. No names of those instruments or their makers appear in the plugin, its
skin or its programs.

## What was read (2026-12-21)

| Instrument | What we took |
|---|---|
| The German string-manual instruments of 1930 and after | A sawtooth master with dividers slaved to it, each set to a whole number 1-24; several dividers mixed into one "mixture"; formant filters switchable low-pass / band-pass with frequency, resonance and level, whose level clips for a brassy edge; a noise source; pitch that glides; pressure that sets loudness |
| The 2020 desktop subharmonic synth | Two oscillator groups; four tempo dividers (1-16) that each step one sequence, both or neither; two four-step sequences that move pitch or the dividers; attack / decay style envelopes for loudness and filter |
| The Eurorack subharmonic divider module | Dividers 1-24, sawtooth out |
| The 1931 rhythm machine | Each harmonic n sounds n times in the period: pitch ratio = pulse ratio |

Not confirmed, so not claimed anywhere: the original formant filters' frequency ranges; the exact waveform of the old
dividers; that the 2020 synth has OR / XOR logic or which quantize scales it names. Our choices there are our own.

## Our readings and decisions

- **Dividers are phase-locked, not detuned oscillators.** Each manual has one master phase `p`. A divider `n` keeps a
  cycle counter `k` (0 .. n-1, stepped when the master wraps) and its phase is `(k + p) / n`. It cannot drift. The
  probe measures A5 / n to within 0.001 Hz for n = 2, 3, 5, 7, 16, 24.
- **Edges**: every sawtooth jump is replaced by the step response of a cubic B-spline over four samples (a four-point
  polyBLEP) at the divider's own rate. Measured off-harmonic power: -47 dB at C4, -42 dB at C6, -36 dB for a master
  at C7 (2.1 kHz); dividers are cleaner because they are lower. A two-point version measured 10 dB worse.
  A divider changed while it sounds jumps without rounding (it clicks a little, like a switch): accepted.
- **Shape** subtracts a second sawtooth half a cycle late: 100 % is a square wave. One knob per manual.
- **Three dividers + the master per manual, two manuals** = eight oscillators a voice. The old instruments had four
  dividers per mixture and switched between three mixtures with a pedal; we have no mixture switch (the sequences do
  that job, and programs hold the rest).
- **Undertone harmony** is the overtone series upside down, so / 4 / 5 / 6 is a just minor triad (10 : 12 : 15), and
  Octave lifts the masters so the undertones land in a useful range.
- **Formants**: two state-variable filters fed side by side, each Off / Low / Band with its own level; the sum clips
  softly, so Level above about 70 % gives the edge the old filters had. Both Off = the bare oscillators.
- **Rhythm clock**: counted in quarter notes. With the MPC playing it is the song position (a jump restarts the
  sequences); stopped it runs at the MPC's tempo. Clock Run = Keys restarts it on the first key of a phrase.
  A rhythm fires when `floor(position / divider)` goes up; a sequence steps once per tick however many of its rhythms
  fired (so two rhythms on one sequence give the uneven patterns the idea is known for).
- **Sequences** add a whole number -12 .. +12 to a manual's pitch (semitones) or to its three dividers (clamped 1-24).
  A sequence no rhythm is routed to adds nothing.
- **Pulse** is ours: each oscillator's level follows a decaying pulse whose period is the Pulse Rate times its divider
  (Under) or divided by it (Over). The masters count as 1.
- **Display**: Lamp 1-8 and Step 1-2 are display parameters. 12 updates a second, four at most per update, none for
  two seconds after a load (the limit that kept other plugins from flooding the MPC).
- **Mono and Legato play 6 dB louder** than a voice of a chord, so one-voice programs sit level with chords.

## Not implemented

MPE, a desktop (GUI.json) layout, mixture switching, a frequency shifter, a BENT page, MIDI CC map for hardware
controllers, user scales / quantize for the sequences.
