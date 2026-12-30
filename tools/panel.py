"""One ordered contract for Chordz: the parameter list (order and ids are permanent once released), the page and Q-Link
column of each parameter, and src/cz_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/cz_params.h and refreshes plugin.json
"""
import json, pathlib

VERSION = "0.2.1"
UID = "Chdz"
DESCRIPTION = ("Chord synth: one key plays a whole chord. Eight chord buttons (dim, min, maj, sus and 6, m7, M7, 9) on the "
               "screen, the pads or the lowest keys; a key lock that picks the right chord for every note; a voicing dial "
               "that rolls the chord through its inversions while it sounds; its own bass voice under the chord; strum, "
               "slop, arpeggio, pattern and harp; eight sound engines (analog, FM, reed, stacked saws, organ, plucked string, mallet, choir); chorus, phaser, tremolo, tape, echo, reverb; "
               "MIDI out to other tracks.")
root = pathlib.Path(__file__).resolve().parents[1]

PERFORM = ["Block", "Strum", "Strum 2", "Slop", "Arp", "Arp 2", "Pattern", "Harp"]
RATES = ["1/2", "1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"]
KEYS = ["Off", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
SCALES = ["Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolyd.", "Harm. Min"]
SPREADS = ["Close", "Drop 2", "Open", "Wide"]
DOUBLES = ["Off", "Low", "High", "Both"]
ORDERS = ["Up", "Down", "Up Down", "Random"]
PATTERNS = ["Stabs", "Offbeat", "Tresillo", "Charge", "Boom Chk", "Roll", "House", "Waltz", "Broken", "Skip", "Gallop", "Slow Jam"]
ZONES = ["Off", "C0 up", "C1 up", "C2 up"]
LAYOUTS = ["Pads", "White Keys"]
WHEELS = ["Voicing", "Vibrato", "Tone", "Tremolo", "Bass Dial", "Off"]
ENGINES = ["Analog", "FM", "Reed", "Saws", "Organ", "Pluck", "Mallet", "Choir"]      # append only: the numbers are in saved projects
BMODES = ["Off", "Chords", "Always", "Solo"]
BMOVES = ["Hold", "1/4", "1/8", "Octaves", "Fifths", "Skip"]
CHORUSES = ["Quad", "Ensemble", "Tri", "Swarm", "Vibrato"]
TREMS = ["Amp", "Pan", "Harmonic"]
TRATES = ["1 Bar", "1/2", "1/4", "1/8 D", "1/8", "1/8 T", "1/16"]
ETIMES = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2", "Slap", "Tape"]
OFFON = ["Off", "On"]
OUTPUTS = ["Internal", "MIDI", "Both"]
SENDS = ["Chord+Bass", "Chord", "Bass"]
CHANNELS = ["Off"] + ["Ch %d" % n for n in range(2, 17)]        # Off where Ch 1 would be: the keys and pads play there, and nothing is sent on their channel

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)
slots = []


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def again(*ids):
    """parameters shown in a second place"""
    for id in ids:
        slots.append(("ref", id))


def both(id, name, val=0):
    add(id, name, val, -100, 100, "")


def choice(id, name, opts, index=0):
    add(id, name, index, 0, len(opts) - 1, "", "choice", opts)


def whole(id, name, val, lo, hi, unit=""):
    add(id, name, val, lo, hi, unit, "int")


# Parameter 0 is the master volume: the MPC nudges parameter 0 on every load.
add("volume", "Volume", -6, -40, 6, "dB", dec=1)

page("PLAY")
col("VOICE")
whole("voicing", "Voicing", 0, -9, 12)               # the big dial: each click moves one note of the chord: the next inversion
whole("bassdial", "Bass Dial", 0, -4, 9)             # the small dial: the bass climbs the chord, one chord note a click
choice("spread", "Spread", SPREADS, 0)
col("PERFORM")
choice("perform", "Perform", PERFORM, 0)
add("feel", "Feel", 35)                              # strum speed, slop, accent: the one knob that matters in each mode
choice("rate", "Rate", RATES, 3)
choice("key", "Key", KEYS, 1)                        # Off: the buttons alone decide
col("SOUND")
both("tone", "Tone")                                 # opens or closes both filters
add("basslevel", "Bass", 70)
add("fx", "FX", 100, 0, 200)                         # scales every effect amount at once
again("volume")

page("CHORD")
col("KEY")
again("key")
choice("scale", "Scale", SCALES, 0)
choice("double", "Double", DOUBLES, 0)               # the lowest note an octave down, the highest... up
choice("follow", "Follow Octave", OFFON, 0)          # Off: every octave of the keyboard plays the same register
col("PATTERN")
choice("order", "Order", ORDERS, 0)
choice("pattern", "Pattern", PATTERNS, 0)
add("gate", "Gate", 60, 5, 150)
add("swing", "Swing", 0)
col("BUTTONS")
choice("zone", "Chord Keys", ZONES, 2)               # which octave of notes works as the eight buttons
choice("layout", "Layout", LAYOUTS, 0)
choice("hold", "Hold", OFFON, 0)                     # the chord rings on until the next one
choice("wheel", "Mod Wheel", WHEELS, 0)
col("TUNE")
whole("oct", "Octave", 0, -2, 2)
whole("trans", "Transpose", 0, -12, 12, "st")
add("tune", "Fine Tune", 0, -100, 100, "ct")
whole("bend", "Bend", 2, 0, 12, "st")

page("SOUND")
col("SOURCE")
choice("engine", "Engine", ENGINES, 0)
add("shape", "Shape", 34)                            # Analog: triangle, saw, square, pulse. FM: ratio. Reed: tine to reed. The rest: src/cz_more.h
add("color", "Color", 15)                            # Analog: motion and air. FM: depth. Reed: bark
add("sub", "Sub", 15)
col("LAYER")
add("detune", "Detune", 18)
add("wide", "Stereo", 60)
add("vibrato", "Vibrato", 0)
add("vrate", "Vibrato Rate", 5.2, 0.1, 10, "Hz", "log", dec=1)
col("FILTER")
add("cutoff", "Cutoff", 58)
add("reso", "Resonance", 12)
both("env", "Filter Env", 25)
add("touch", "Touch", 45)                            # velocity: loudness and brightness
col("SHAPE")
add("attack", "Attack", 2)
add("decay", "Decay", 45)
add("sustain", "Sustain", 70)
add("release", "Release", 35)

page("BASS")
col("BASS")
choice("bmode", "Bass Mode", BMODES, 1)
choice("bmove", "Bass Move", BMOVES, 0)
add("glide", "Glide", 0)
again("basslevel")
col("SOURCE")
choice("bengine", "Bass Engine", ENGINES, 0)
add("bshape", "Bass Shape", 34)
add("bcolor", "Bass Color", 0)
add("bsub", "Bass Sub", 55)
col("FILTER")
add("bcutoff", "Bass Cutoff", 38)
add("breso", "Bass Resonance", 15)
both("benv", "Bass Env", 30)
add("bdrive", "Bass Drive", 15)
col("SHAPE")
add("battack", "Bass Attack", 1)
add("bdecay", "Bass Decay", 50)
add("bsustain", "Bass Sustain", 70)
add("brelease", "Bass Release", 22)

page("MOTION")
col("CHORUS")
add("chorus", "Chorus", 35)
choice("ctype", "Chorus Type", CHORUSES, 0)
add("crate", "Chorus Rate", 0.5, 0.05, 8, "Hz", "log", dec=2)
add("cdepth", "Chorus Depth", 50)
col("PHASER")
add("phaser", "Phaser", 0)
add("prate", "Phaser Rate", 0.3, 0.03, 8, "Hz", "log", dec=2)
add("pdepth", "Phaser Depth", 65)
add("pfb", "Phaser Peak", 35)
col("TREMOLO")
add("tremolo", "Tremolo", 0)
choice("ttype", "Tremolo Type", TREMS, 1)
choice("trate", "Tremolo Rate", TRATES, 4)
add("tshape", "Tremolo Shape", 15)
col("COLOR")
add("drive", "Drive", 0)
add("squeeze", "Squeeze", 15)
add("tape", "Tape", 0)                               # warble, hiss and a dull top
choice("bassfx", "Bass In FX", OFFON, 0)

page("SPACE")
col("ECHO")
add("echo", "Echo", 0)
choice("etime", "Echo Time", ETIMES, 3)
add("erep", "Echo Repeat", 35, 0, 95)
add("etone", "Echo Tone", 45)
col("REVERB")
add("reverb", "Reverb", 28)
add("rsize", "Reverb Size", 55)
add("rdamp", "Reverb Damp", 45)
add("air", "Reverb Air", 35)
col("OUT")
again("volume")
add("width", "Width", 100, 0, 200)
again("fx", "bassfx")

# The eight chord buttons on PLAY's face: touch keys, not Q-Links (a knob is a poor button). Any combination is allowed.
page("FACE")
col("TYPE")
for _id, _name in (("dim", "Dim"), ("min", "Min"), ("maj", "Maj"), ("sus", "Sus")):
    choice(_id, _name, OFFON, 0)
col("EXTENSION")
for _id, _name in (("six", "6"), ("m7", "m7"), ("maj7", "M7"), ("nine", "9")):
    choice(_id, _name, OFFON, 0)

# Display parameters, appended after the sound. Not on a Q-Link, not automatable. The engine sets them.
GROUPS = 8                                           # 24 keys in groups of three, three states each: 27 pictures
page("LIVE")
col("LIVE")
whole("ltype", "Lit Types", 0, 0, 15)
whole("lext", "Lit Extensions", 0, 0, 15)
for _g in range(GROUPS):
    whole("lkey%d" % _g, "Lit Keys %d" % (_g + 1), 0, 0, 26)
for _id, _name in (("sname", "Chord Name"), ("snotes", "Chord Notes"), ("sinfo", "Chord Info")):
    whole(_id, _name, 0, 0, 65535)
whole("chordto", "Chord Goes To", 0, 0, 63)          # MIDI page: where the chord and the bass go right now, in words
whole("bassto", "Bass Goes To", 0, 0, 63)

# MIDI out: after the display parameters, because the ids are permanent and automation goes by number.
# The factory programs stop before these, so picking a program keeps the routing.
page("MIDI")
col("MIDI OUT")
choice("output", "Output", OUTPUTS, 0)               # what is heard: Chordz itself, the other tracks, or both
choice("send", "MIDI Send", SENDS, 0)
# Lists, not whole numbers: only a list moves one step a click of the MPC's wheel.
choice("chordch", "MIDI Chord Ch", CHANNELS, 1)
choice("midibass", "MIDI Bass Ch", ["Off", "As chord"] + CHANNELS[1:], 3)

ID = {p[0]: i for i, p in enumerate(params)}
for _cols in pages.values():
    for _, s in _cols:
        s[:] = [ID[x[1]] if isinstance(x, tuple) else x for x in s]
SOUND = ID["ltype"]
LIVE = ID["output"] - SOUND                         # the display parameters
TABS = [("PLAY", 0, 0), ("CHORD", 1, 0), ("SOUND", 2, 0), ("BASS", 3, 0), ("MOTION", 4, 0), ("SPACE", 5, 0),
        ("MIDI", 2, 1)]                              # the MPC has six keys: press the SOUND key again
BUTTONS = ["dim", "min", "maj", "sus", "six", "m7", "maj7", "nine"]


def generate():
    p = {"name": "Chordz", "manufacturer": "GreasyCratez", "author": "GreasyCratez", "version": VERSION, "sdk-version": "1.2", "format": "vst2",
         "kind": "instrument", "uid": UID, "numInputs": 0, "numOutputs": 2, "category": "Synth",
         "file32": "VST/chordz-arm32.so", "file64": "VST/chordz-arm64.so", "description": DESCRIPTION,
         "url": "https://greasy.wtf/cratez", "license": "MIT"}
    (root / "plugin.json").write_text(json.dumps(p, indent=2) + "\n")
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace cz {", "enum Param { " + ", ".join("k" + a[0] for a in params) + ", Count };",
           "constexpr int kSound = k%s, kLive = %d, kGroups = %d;" % (params[SOUND][0], LIVE, GROUPS),
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (id, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,""' % (lo, hi, v)              # the unit is part of the value's text, so no host shows it twice
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, id, name, a))
    (root / "src/cz_params.h").write_text("\n".join(src + ["    default: return {};", "    }", "}",
        "constexpr const char* unitOf[] = {" + ",".join('"%s"' % p[5] for p in params) + "};", "}"]) + "\n")
    print("panel: %d parameters (%d sound), %d pages" % (len(params), SOUND, len(TABS)))


if __name__ == "__main__":
    generate()
