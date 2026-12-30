# Chordz: the plan

A one-finger chord instrument in the family's synth style: eight chord buttons (dim, min, maj, sus; 6, m7, M7, 9), a voicing
dial, a bass with its own dial, a key lock, performance modes, several kinds of synthesis and effects, in a see-through
lime shell.

Which chord each button pair makes, how voicings are laid out, the pattern list, the pad layout, every sound and every
number are our own choices. Nothing was measured from or compared with another instrument.

## How a key becomes a chord (src/cz_chord.h)

key + buttons (+ key lock) -> a recipe (semitones over the root) -> a ladder of all its notes up the keyboard -> the dial picks where on
the ladder the chord stands -> spread, double -> at most 8 notes. The bass dial picks one more, low down.

- Voicing 0 stands on the first chord note from G3 up, so neighbouring chords share a place and move by small steps.
- Every click of the dial moves exactly one note (3.8 million clicks checked). It works on a ringing chord: the other notes do not restart.
- Key lock stacks thirds inside the key; a note outside it gets a borrowed chord (dim on the raised fourth, else major).

## Sound (src/cz_voice.h, cz_engine.h, cz_fx.h)

20 voices, eight engines. The first three (Analog: triangle to saw to square to pulse; FM: two operators, nine ratios; Reed: tine to reed), then the five of 0.2.0 below. Each has a sub, stereo filter, one
envelope for each note. The bass is a voice of its own with its own engine, filter and envelope and stays out of the effects unless asked in.
Effects: drive, squeeze, tape, phaser, chorus, tremolo, echo, reverb. FX scales all their amounts at once.

### The five engines of 0.2.0 (src/cz_more.h, cz_waves.h)

Added for more dynamics: read as more kinds of sound and more answer to touch, so
velocity changes the character of each, not just the level. Shape and Color stay the only two knobs, so no parameter was added.

- **Saws**: eight saws a note, anti-aliased by differencing a parabola (no branches, four at a time).
- **Organ**, **Choir**: drawn waves built once in the constructor (0.5 MB, shared by all instances). Organ: one set an octave, partials over 6 kHz fold down an
  octave. Choir: one set each half octave, so the vowel stays in place while the key moves; each side wavers by itself.
- **Pluck**: two delay-line strings a voice (4096 samples each, 0.7 MB in all). The pluck is fed in over one period, so eight notes at once cost nothing extra, and a
  string that is plucked again is damped by the finger first.
- **Mallet**: four partials with their own decay, ratios of wood, vibraphone, glass and bell.
- Formants, bar ratios, registrations and decay times are textbook-style figures set by us, not measured from any instrument.

## MIDI out (src/cz_midiout.h)

After every tick the held voices are compared with what was sent last, and the difference goes out: no second sequencer that could disagree
with the sound. The four parameters come after the display ones (ids are permanent) and outside the programs. Echoes are kept out by
channel, not by matching notes, so a note the MPC changed on its way back cannot start a chord either.

## Look

Route: handbook `references/synth-panel.md`. What is new here:

- **The shell is really see-through.** A tinted sheet over a modelled circuit board (chips, cans, coin cell, speaker, screw posts). It is
  sand-blasted wherever there is print (a frost mask per page), which is how a clear shell can carry small text at good contrast.
- **Colour has a job.** Lime light is the chord, tangerine the bass: knob caps, read-outs, keys, title tabs.
- **The keys and buttons light up** from what is really played. They are cut out of three bakes (rest, all lime, all tangerine) with a mask
  per key: three keys to a film strip of 27 pictures, four buttons to one of 16.
- The parts and the board are our own drawing. No other company's logo, lettering or layout is copied.

## By ear or by choice (nothing measured behind it)

Strum times, slop, pattern accents, the borrowed chords, every program, every effect.
