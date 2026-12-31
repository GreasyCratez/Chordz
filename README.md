# GreasyCratez Chordz 0.2.1

![Chordz](docs/screenshots/chordz.png)

Standalone instrument • own skin • standard MIDI

A chord synth for Akai MPC standalones. One key plays a whole chord, eight buttons decide which chord, one big dial rolls it
through its voicings while it sounds, and a bass voice of its own plays underneath. All of it in a see-through lime shell
with the circuit board showing.

Inspired by today's one-finger chord instruments. It is our own design and our own code: not made by, endorsed by or
connected to any maker of those, and no sounds, presets, code or artwork of theirs are in it. The chord combinations, the voicing
rules and the patterns are our own choices and will not match another instrument key for key.

## Status (honest)

- **MIDI out (not released yet)**: tried on a first-generation MPC Live, where another track plays Chordz's notes. Not tried on other models, nor with the 64-bit build.
- **0.2.1 was tested on an MPC Key 61 (MPC OS 3.11.0.12)** (`tested.json`). Not tested on other MPC models.
- **Built and tested on the PC** (2026-12-22): engine probe (chord names, keys and scales; every click of the voicing dial moves
  exactly one note; in tune within 3 cents; buttons, pads, hold, pedal and every way of playing; every knob changes the sound; every engine in tune, heard over the whole keyboard, louder and
  brighter when played harder, without folding, runaway or stuck notes; every
  program finite, bounded, balanced and silent after release; a random stress run at 44.1 / 48 / 96 kHz), SDK validator 0 errors / 0
  warnings, host simulator 19 passed / 0 warnings / 0 failures, preset report PASS, logo check PASS, native + arm32 + arm64 + Windows desktop
  builds, all six pages looked at in previews and in the plugin's own window drawn off-screen).
- The 80 programs were written from how the engine works and **levelled by measurement** (most at -18.5 dB RMS, the plucked ones a little lower, peaks at most 0.71).
  Demo renders: `python tools/build_all.py --wav` writes one WAV per program to `build/demo/`.
- CPU on the PC: 0.15 % of one core with nothing played, about 1 % for the first program with a chord and its bass, 3 to 7 % for
  the heaviest settings tried (20 voices of any engine and every effect). The MPC's processor is several times slower; no hardware figure is claimed.

## How to play it

1. It starts with the key lock on **C major**: every white key already plays the right chord of the key. Play one finger.
2. **Hold a button and play a key** to choose the chord yourself. Top row: DIM, MIN, MAJ, SUS. Bottom row adds notes: 6, m7, M7, 9. Any
   mix is allowed. The buttons are on the screen (tap = stays on), on **pads 1 to 8** of a bank that starts at C1, or on the
   lowest octave of keys (**Chord Keys** and **Layout** on CHORD). They light up wherever you press them.
3. Turn **VOICING**. Each click moves exactly one note of the chord to the next place, also while the chord is ringing. The mod
   wheel can do the same.
4. **BASS** moves the bass note up and down the chord, for slash chords and walking lines.
5. **PERFORM** decides how the chord is played: Block, Strum, Strum 2, Slop (loose hands), Arp, Arp 2, Pattern, Harp. **FEEL** is the one
   knob that matters for each of them, **RATE** is their speed.

| Held together | Chord |
|---|---|
| MIN + MAJ | fifth (no third) |
| MAJ + SUS | sus2 |
| DIM + MAJ | augmented |
| MIN + SUS | minor with the fourth (m11) |
| DIM + SUS | stacked fourths |
| DIM + MIN | sus flat 2 |
| any other pair or three | just the octave |

With **Key** on Off and no button held, a key plays a single note. The pads after the eight buttons do more: pad 9 voicing down, 10
voicing up, 11 hold, 12 bass on or off.

## Pages

| Key | Page | What is on it |
|---|---|---|
| 1 | **PLAY** | The screen (chord, its notes, key), the eight buttons, two octaves of keys that light up: lime is the chord, tangerine the bass. VOICE: Voicing, Bass, Spread. PERFORM: Perform, Feel, Rate, Key. SOUND: Tone, Bass Vol, FX, Volume |
| 2 | **CHORD** | KEY: Key, Scale (7), Double, Follow Octave. PATTERN: Order, Pattern (12), Gate, Swing. BUTTONS: Chord Keys, Layout, Hold, Mod Wheel. TUNE: Octave, Transpose, Fine Tune, Bend |
| 3 | **SOUND** | SOURCE: Engine (eight, see below), Shape, Color, Sub. LAYER: Detune, Stereo, Vibrato, Rate. FILTER: Cutoff, Resonance, Env, Touch. SHAPE: Attack, Decay, Sustain, Release |
| 3 again | **MIDI** | Output (Internal, MIDI, Both), Send, Chord Ch., Bass Ch., where both go right now, and how to set it up |
| 4 | **BASS** | BASS: Mode (Off, Chords, Always, Solo), Move, Glide, Level. Its own SOURCE, FILTER and SHAPE |
| 5 | **MOTION** | Chorus (five types), Phaser, Tremolo (amp, pan, harmonic; in time), Drive, Squeeze, Tape, Bass In FX |
| 6 | **SPACE** | Echo (in time), Reverb, Volume, Width, FX, and a short how-to-play |

### The engines

The chord and the bass each pick their own. **Touch** sets how much each one answers to how hard you play.

| Engine | Shape | Color | Played harder |
|---|---|---|---|
| **Analog** | triangle, saw, square, thin pulse | motion and air | brighter |
| **FM** | the ratio of the two operators | depth | more bite |
| **Reed** | tine to reed | bark | more bark |
| **Saws** | how far the saws spread (eight a note) | the pair an octave up | brighter |
| **Organ** | Flute, Jazz, Gospel, Chapel, Full | key knock and click | more pipes, more knock |
| **Pluck** | Nylon, Steel, Wire | plucked in the middle to right at the bridge | a harder pick |
| **Mallet** | Wood, Vibes, Glass, Bell | soft to hard mallet | a harder mallet |
| **Choir** | Oo, Oh, Ah, Eh, Ee | size of the crowd, breath | the mouth opens |

Pluck and Mallet die away by themselves like the real thing, also with Sustain at 100.

Every page is laid out in vertical columns of four for the Q-Links. The voicing dial takes the place of two knobs on the screen but is
one Q-Link, the top one of its column.

## MIDI out: play other tracks

MPC OS ignores the MIDI a plugin sends the usual way, so Chordz opens a MIDI port of its own, **Chordz MIDI Out**.

1. Put Chordz on a track. Press the SOUND key again to reach the MIDI page and set **OUTPUT**: Internal (Chordz's own sound), MIDI (only the other
   track) or Both. **SEND** picks Chord+Bass, Chord or Bass.
2. On the track with the instrument you want to hear, choose that port as the MIDI input and set **MONITOR** to In or Merge. On Auto
   the track only listens while it is armed, so it stays silent when you play Chordz's track.

The MPC normally turns a new port on by itself. If Chordz MIDI Out is not in the list of MIDI inputs, open Preferences → MIDI and enable **Track** for it.

**Chord on one track, bass on another:** leave SEND on Chord+Bass and give CHORD CH. and BASS CH. two different channels. On each track, set the MIDI
input channel to the one of the part it plays. A track that listens to all channels plays both.

What goes out is what Chordz plays: strum, slop, arp, patterns, harp, the voicing dial under a held chord and the bass moves, with their
velocities. **CHORD CH.** is the chord's (Ch 2 at first), **BASS CH.** the bass's (Ch 3 at first; As chord = together); Off sends nothing. Pitch bend and pressure go along, and the mod
wheel when it does not turn a dial. Sustain is not sent: Chordz holds the notes itself. Notes go out once an audio block, so within about 3 ms.
Bass Mode Solo sends no chord, because none sounds.

The MPC can feed the port back into Chordz's own track. To make a feedback loop impossible, Chordz ignores what comes in on a channel
it sends on, and never sends on the channel your keys use: that is mostly Ch 1, so the lists go from Off to Ch 2. If your
keys use another one, the read-out says so (`Ch 5 is your keys'`): pick another channel. If it says `no MIDI port`, the MPC gave
none, and Chordz keeps its own sound. All Chordz in a project share one port: give each its own channel. Picking a program keeps these four settings.

## Not in this version

No MPE, no looper or drum machine (the MPC is better at both), no user samples (nothing here is
sampled), no layout of its own for the MPC
desktop software (it shows the touch pages), no hardware-controller CC map.

## Install

Copy the folder `GreasyCratez - VST - Chordz` into a `VST2 Plugins` folder on a drive of your MPC. The MPC needs MPC OS
3.10.1 or later, and External plugins switched on: Preferences → Enhancements (Beta) → Enable Enhancements and External
Plugin Support. It is an instrument, so it does not run on the MPC Sample.

## Building

`python tools/build_all.py` from this folder (inside the MPC Plugin SDK at `plugins/Chordz`): parameter contract, factory
bank, engine probe, native build, skin, logo check, tile, arm32 + arm64, host simulator, preset report, previews, zip.
The plates in `tools/chassis/` are baked art (Blender 5.x): `python tools/panel_paint.py`, then
`blender -b -P tools/render_plates.py -- --all`. The normal build never runs Blender.

All DSP is our own; no code, tables or samples from anyone else in it. The MIDI port (`src/cz_midiout.h`) is after
[Chordsmith](https://github.com/jacob-sabella/mpc-vst-chordsmith) by Jacob Sabella (MIT). The design is explained in `docs/DESIGN.md`.

## Changes

- **Not released yet**: MIDI out to other tracks, off at first, on a page of its own behind the SOUND key. The other pages, the sound, the programs and saved projects are unchanged.
- **0.2.1** (2026-12-23): the first note after a load no longer fades in; it now starts at its full level. Nothing else in the sound or the knobs changed. Tested on the MPC Key 61.
- **0.2.0** (2026-12-22): five new engines for the chord and the bass (Saws, Organ, Pluck, Mallet, Choir) and 22 programs that use them,
  after the 58 old ones. The names on Shape and Feel follow when the engine or the way of playing changes. The Engine lists grew from 3 to 8:
  recorded automation of an Engine knob from 0.1.0 would now pick another engine; saved projects keep theirs. First public release.
- **0.1.0** (2026-12-22): first build, never published.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. MIDI port after Chordsmith, Copyright (c) 2026 Jacob Sabella, MIT. Fonts: Barlow, Barlow Semi Condensed and Titillium Web (SIL Open Font License, see
`tools/fonts/`).
