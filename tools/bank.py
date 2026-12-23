"""Chordz factory programs: the source of truth. Writes src/cz_bank.h.

    python tools/bank.py            write the header (uses tools/bank_levels.json when it is there)
    python tools/bank.py --level    read build/levels*.txt (written by the probe) and store a Volume for every program
                                    so they all play at about the same loudness, then write the header

A program is a name plus the parameters that differ from the defaults (ids from tools/panel.py; a choice may be given
by its name). Names are moods and places, never brands or artists.
"""
import json, sys, pathlib
import panel

root = pathlib.Path(__file__).resolve().parents[1]
TARGET_DB = -18.5       # RMS of the probe's three chords, bass included
PEAK_MAX = 0.62         # ... but never a peak above this


def prog(name, **kw):
    v = {}
    for k, x in kw.items():
        assert k in panel.ID, (name, k)
        p = panel.params[panel.ID[k]]
        if isinstance(x, str):
            assert p[6] == "choice" and x in p[7], (name, k, x)
            x = p[7].index(x)
        v[k] = x
    return name, v


PROGRAMS = [
    # ---- keys: struck, warm, for writing songs ----
    prog("First Bloom", engine="Reed", shape=30, color=38, sub=12, detune=14, cutoff=66, decay=66, sustain=35, release=38, chorus=45, reverb=30, bcutoff=40),
    prog("Reed Room", engine="Reed", shape=92, color=48, sub=8, detune=8, cutoff=62, decay=60, sustain=28, release=30, tremolo=38, ttype="Amp", trate="1/8", reverb=22, bengine="Reed", bcolor=45, bshape=20),
    prog("Glass Lid", engine="FM", shape=100, color=26, sub=10, detune=20, cutoff=84, decay=62, sustain=22, release=45, chorus=55, reverb=36, touch=60, bengine="FM", bshape=15, bcolor=30),
    prog("Late Bus", engine="Reed", shape=12, color=26, sub=20, detune=16, cutoff=48, decay=70, sustain=40, release=40, tape=42, tremolo=30, trate="1/4", reverb=32, perform="Slop", feel=28, m7=1),
    prog("Upright Memory", engine="FM", shape=12, color=34, sub=25, detune=22, cutoff=56, decay=55, sustain=15, release=34, tape=35, reverb=26, perform="Slop", feel=18),
    prog("Toy Drawer", engine="FM", shape=62, color=30, sub=0, detune=10, cutoff=80, decay=40, sustain=0, release=40, reverb=30, echo=25, oct=1, bengine="FM", bshape=12, bcolor=20),
    # ---- analog: pads and polys ----
    prog("Lime Shell", engine="Analog", shape=34, color=20, sub=20, detune=42, cutoff=46, env=30, attack=28, decay=60, sustain=70, release=52, chorus=55, reverb=42, phaser=20),
    prog("Slow Sunday", engine="Analog", shape=20, color=30, sub=25, detune=38, cutoff=42, attack=48, decay=60, sustain=80, release=62, chorus=60, ctype="Ensemble", reverb=52, spread="Open"),
    prog("Brass Monday", engine="Analog", shape=34, color=5, sub=10, detune=24, cutoff=34, reso=18, env=62, attack=16, decay=48, sustain=62, release=26, chorus=20, reverb=22, drive=18),
    prog("Current", engine="Analog", shape=60, color=60, sub=15, detune=30, cutoff=52, reso=22, env=20, attack=18, sustain=75, release=46, phaser=62, prate=0.18, reverb=36),
    prog("Wide Awake", engine="Analog", shape=34, color=8, sub=25, detune=66, wide=100, cutoff=62, env=15, attack=8, sustain=80, release=40, chorus=40, ctype="Swarm", reverb=38, double="Low", squeeze=35),
    prog("Hollow Log", engine="Analog", shape=66, color=10, sub=30, detune=12, cutoff=40, reso=10, attack=6, decay=50, sustain=55, release=34, chorus=45, reverb=30, spread="Drop 2"),
    prog("Air Choir", engine="Analog", shape=8, color=72, sub=10, detune=46, cutoff=52, reso=30, attack=42, sustain=85, release=60, chorus=70, ctype="Ensemble", reverb=58, rsize=78, spread="Open", env=10),
    prog("Tape Garden", engine="Analog", shape=28, color=25, sub=30, detune=34, cutoff=44, attack=24, sustain=70, release=50, tape=70, chorus=30, reverb=40, vibrato=12, vrate=3.2),
    # ---- organs and bells ----
    prog("Pew Seven", engine="FM", shape=24, color=30, sub=60, detune=16, cutoff=72, touch=0, attack=5, sustain=100, decay=30, release=14, chorus=60, ctype="Ensemble", crate=5.2, cdepth=25, reverb=34, bengine="FM", bcolor=20, bsub=70),
    prog("Bell Fern", engine="FM", shape=80, color=36, sub=0, detune=18, cutoff=90, decay=70, sustain=0, release=66, echo=35, reverb=50, spread="Wide", touch=65),
    prog("Ice Tray", engine="FM", shape=46, color=44, sub=5, detune=26, cutoff=82, decay=46, sustain=8, release=50, perform="Strum", feel=30, chorus=50, reverb=46, order="Up Down"),
    prog("Vending Machine", engine="FM", shape=0, color=55, sub=20, detune=12, cutoff=64, decay=45, sustain=40, release=20, squeeze=40, drive=15, reverb=14),
    # ---- strum and slop ----
    prog("Porch Strum", engine="Reed", shape=55, color=42, sub=0, detune=24, cutoff=70, decay=58, sustain=10, release=44, perform="Strum", feel=32, order="Up Down", reverb=28, chorus=35, double="Low"),
    prog("Two Octave Sweep", engine="FM", shape=26, color=32, detune=20, cutoff=78, decay=64, sustain=12, release=60, perform="Strum 2", feel=45, reverb=48, echo=22, chorus=40),
    prog("Loose Hands", engine="Reed", shape=22, color=45, detune=18, cutoff=64, decay=62, sustain=30, release=36, perform="Slop", feel=52, tremolo=25, reverb=26, squeeze=30),
    prog("Rolled Analog", engine="Analog", shape=40, color=12, detune=30, cutoff=42, env=50, decay=52, sustain=45, release=46, perform="Strum", feel=60, chorus=45, reverb=40, spread="Open", nine=1),
    # ---- harp ----
    prog("Window Harp", engine="FM", shape=36, color=24, sub=0, detune=16, cutoff=88, decay=62, sustain=0, release=70, perform="Harp", feel=42, order="Up Down", reverb=55, rsize=75, echo=25, basslevel=60),
    prog("Greenhouse", engine="Reed", shape=8, color=22, sub=0, detune=20, cutoff=80, decay=66, sustain=0, release=72, perform="Harp", feel=58, reverb=60, rsize=80, air=60, chorus=40, nine=1),
    prog("Falling Glass", engine="FM", shape=74, color=30, sub=0, cutoff=92, decay=56, sustain=0, release=66, perform="Harp", feel=30, order="Down", echo=40, etime="1/8 D", reverb=52, bmode="Off"),
    # ---- arpeggios ----
    prog("Patch Bay Walk", engine="Analog", shape=66, color=20, sub=15, detune=14, cutoff=46, reso=30, env=45, decay=36, sustain=20, release=24, perform="Arp", rate="1/16", gate=55, feel=40, echo=38, reverb=26),
    prog("Night Escalator", engine="Analog", shape=34, color=0, sub=25, detune=28, cutoff=40, reso=35, env=55, decay=34, sustain=10, release=28, perform="Arp 2", rate="1/16", order="Up Down", gate=60, echo=45, reverb=34, bmove="1/8", bcutoff=34),
    prog("Pixel Rain", engine="FM", shape=50, color=38, sub=0, cutoff=85, decay=30, sustain=0, release=36, perform="Arp 2", rate="1/16", order="Random", gate=40, feel=55, echo=50, etime="1/8 D", erep=48, reverb=44),
    prog("Slow Carousel", engine="Reed", shape=35, color=30, detune=22, cutoff=70, decay=60, sustain=10, release=58, perform="Arp", rate="1/8", order="Up Down", gate=120, feel=25, reverb=48, tape=30, chorus=40),
    prog("Triplet Creek", engine="FM", shape=26, color=30, cutoff=80, decay=44, sustain=5, release=46, perform="Arp 2", rate="1/8 T", gate=80, reverb=42, echo=30, etime="1/4", spread="Open"),
    prog("Motor Lime", engine="Analog", shape=34, detune=20, cutoff=36, reso=42, env=58, decay=28, sustain=0, release=18, perform="Arp", rate="1/16", gate=45, drive=30, bmove="Octaves", bcutoff=40, bdrive=35, reverb=16, echo=25),
    # ---- patterns ----
    prog("House Party", engine="Analog", shape=40, color=5, sub=20, detune=30, cutoff=50, env=35, decay=36, sustain=30, release=22, perform="Pattern", pattern="House", rate="1/16", gate=70, feel=25, squeeze=40, reverb=26, chorus=25, m7=1, scale="Minor", bmove="Skip", bcutoff=36),
    prog("Offbeat Yard", engine="Reed", shape=80, color=52, sub=10, cutoff=60, decay=40, sustain=20, release=14, perform="Pattern", pattern="Offbeat", rate="1/16", gate=65, echo=34, etime="1/8 D", etone=30, reverb=20, bmove="1/4", bcutoff=26, bsub=80, tape=20),
    prog("Three Three Two", engine="FM", shape=24, color=42, sub=15, cutoff=72, decay=42, sustain=15, release=24, perform="Pattern", pattern="Tresillo", rate="1/16", gate=90, feel=45, squeeze=30, reverb=22, bmove="Fifths"),
    prog("Boom Chick", engine="Reed", shape=50, color=40, sub=0, cutoff=68, decay=48, sustain=12, release=22, perform="Pattern", pattern="Boom Chk", rate="1/8", gate=60, feel=40, reverb=18, bmove="Fifths", bengine="Reed", bcolor=30),
    prog("Rolling Hills", engine="FM", shape=30, color=26, cutoff=76, decay=50, sustain=10, release=40, perform="Pattern", pattern="Roll", rate="1/16", gate=100, feel=60, chorus=45, reverb=40, spread="Drop 2"),
    prog("Slow Jam", engine="Reed", shape=18, color=34, sub=18, cutoff=54, decay=66, sustain=45, release=36, perform="Pattern", pattern="Slow Jam", rate="1/8", gate=95, feel=35, m7=1, nine=1, tremolo=35, trate="1/8", reverb=32, tape=25, spread="Drop 2"),
    prog("Paper Waltz", engine="FM", shape=14, color=26, cutoff=60, decay=48, sustain=5, release=36, perform="Pattern", pattern="Waltz", rate="1/8", gate=80, feel=40, tape=45, reverb=34, scale="Harm. Min"),
    prog("Gallop Green", engine="Analog", shape=70, color=10, cutoff=44, reso=25, env=45, decay=26, sustain=5, release=16, perform="Pattern", pattern="Gallop", rate="1/16", gate=50, feel=55, drive=25, squeeze=40, echo=18, bmove="1/8", bdrive=40, scale="Minor"),
    prog("Broken Lamp", engine="Reed", shape=68, color=36, cutoff=62, decay=50, sustain=10, release=40, perform="Pattern", pattern="Broken", rate="1/16", gate=85, feel=50, swing=45, tape=38, reverb=30, echo=20, scale="Dorian", m7=1),
    # ---- moods: the key lock does the work ----
    prog("Minor Weather", engine="Analog", shape=24, color=35, sub=25, detune=36, cutoff=40, attack=34, sustain=75, release=58, key="A", scale="Minor", nine=1, chorus=50, reverb=50, spread="Open"),
    prog("Dorian Drive", engine="Analog", shape=34, detune=26, cutoff=44, env=40, decay=44, sustain=50, release=30, key="D", scale="Dorian", m7=1, phaser=45, reverb=26, squeeze=30, bmove="Skip"),
    prog("Lydian Sky", engine="FM", shape=26, color=22, sub=15, detune=34, cutoff=74, attack=30, sustain=70, release=64, key="F", scale="Lydian", maj7=1, chorus=55, reverb=58, rsize=80, air=60, spread="Wide"),
    prog("Phrygian Door", engine="Analog", shape=80, color=30, sub=35, detune=30, cutoff=36, reso=30, attack=14, sustain=65, release=48, key="E", scale="Phrygian", tape=30, reverb=46, drive=22),
    prog("Seventh Heaven", engine="Reed", shape=40, color=32, detune=20, cutoff=64, decay=68, sustain=38, release=44, maj7=1, nine=1, tremolo=28, chorus=40, reverb=38, spread="Drop 2"),
    prog("Suspended", engine="Analog", shape=30, color=25, detune=44, cutoff=50, attack=40, sustain=80, release=64, sus=1, nine=1, key="Off", chorus=60, reverb=56, phaser=25),
    # ---- the bass in front ----
    prog("Two Hands Low", engine="Reed", shape=24, color=30, cutoff=60, decay=60, sustain=30, basslevel=92, bshape=34, bcutoff=44, benv=45, bdrive=38, glide=22, reverb=22),
    prog("Eight Oh Greenhouse", engine="FM", shape=80, color=30, cutoff=80, decay=50, sustain=0, release=50, basslevel=95, bshape=0, bcolor=0, bsub=100, bcutoff=30, bdecay=78, bsustain=20, brelease=48, bdrive=48, glide=28, reverb=36, scale="Minor"),
    prog("Rubber Fifths", engine="Analog", shape=34, cutoff=50, env=30, decay=40, sustain=30, basslevel=88, bmove="Fifths", bshape=66, bcutoff=34, breso=35, benv=55, bdecay=34, bsustain=15, reverb=20, chorus=40),
    prog("Bass Player Only", bmode="Solo", basslevel=95, bshape=34, bcutoff=42, breso=25, benv=50, bdrive=35, bdecay=44, bsustain=45, glide=15, reverb=0),
    # ---- single notes: key lock off, hold a button for a chord ----
    prog("Free Hands", engine="Reed", shape=20, color=36, detune=12, cutoff=66, decay=64, sustain=30, release=36, key="Off", bmode="Chords", chorus=35, reverb=28),
    prog("Lead and Shadow", engine="Analog", shape=40, color=10, sub=20, detune=24, cutoff=54, reso=25, env=35, sustain=65, release=30, key="Off", bmode="Always", vibrato=10, echo=34, reverb=28, wheel="Vibrato"),
    prog("Major Stamp", engine="Analog", shape=34, detune=34, cutoff=52, env=35, decay=44, sustain=40, release=28, key="Off", maj=1, squeeze=40, reverb=22, chorus=30, double="Low"),
    prog("Minor Nine Stamp", engine="Analog", shape=46, color=20, detune=30, cutoff=48, env=40, decay=46, sustain=35, release=36, key="Off", min=1, m7=1, nine=1, echo=30, etime="1/8 D", reverb=30, squeeze=35, bmode="Off"),
    # ---- odd ----
    prog("Broken Antenna", engine="FM", shape=90, color=70, detune=40, cutoff=60, reso=30, decay=50, sustain=40, release=40, tape=85, vibrato=25, vrate=6.5, drive=30, reverb=30, scale="Dorian"),
    prog("Submarine", engine="FM", shape=0, color=35, sub=55, detune=30, cutoff=30, reso=45, attack=30, sustain=80, release=62, phaser=70, prate=0.12, echo=45, etime="1/4 D", etone=20, reverb=60, spread="Open", scale="Minor"),
    prog("Neon Fern", engine="Analog", shape=90, color=50, detune=52, cutoff=58, reso=35, env=30, attack=6, sustain=70, release=42, tremolo=85, tshape=85, trate="1/16", chorus=40, reverb=40, scale="Minor"),
    prog("Everything Floats", engine="Reed", shape=60, color=20, sub=15, detune=48, cutoff=58, attack=52, decay=70, sustain=70, release=74, chorus=80, ctype="Swarm", echo=40, reverb=72, rsize=92, air=70, spread="Wide", nine=1),
    # ---- 0.2.0: the five new engines. Appended, so the numbers of the programs above stay ----
    # saws: big, wide, bright
    prog("Stadium Lime", engine="Saws", shape=58, color=30, sub=22, detune=30, wide=100, cutoff=60, env=28, attack=4, decay=52, sustain=72, release=42, touch=55, chorus=25, reverb=40, squeeze=35, double="Low"),
    prog("Sunrise Stack", engine="Saws", shape=72, color=55, sub=15, detune=36, wide=100, cutoff=48, env=34, attack=46, decay=62, sustain=82, release=64, touch=50, reverb=58, rsize=78, air=55, spread="Open"),
    prog("Paper Strings", engine="Saws", shape=30, color=62, sub=0, detune=24, cutoff=56, env=8, attack=30, sustain=85, release=48, touch=40, chorus=70, ctype="Ensemble", reverb=46, spread="Drop 2"),
    prog("Pump Station", engine="Saws", shape=50, color=18, sub=20, detune=28, cutoff=46, reso=20, env=48, decay=38, sustain=30, release=22, touch=60, perform="Pattern", pattern="House", rate="1/16", gate=75, feel=45, squeeze=55, reverb=24, m7=1, scale="Minor", bengine="Saws", bshape=20, bcutoff=36, benv=48, bmove="Skip"),
    prog("Trance Porch", engine="Saws", shape=62, color=40, sub=0, detune=26, wide=100, cutoff=50, reso=24, env=42, decay=30, sustain=8, release=30, touch=50, perform="Arp 2", rate="1/16", order="Up Down", gate=55, feel=50, echo=46, etime="1/8 D", reverb=40, scale="Minor", bmove="1/8"),
    # organ: from flute stops to everything out
    prog("Corner Chapel", engine="Organ", shape=75, color=4, sub=0, detune=10, cutoff=82, touch=8, env=0, attack=12, sustain=100, release=30, reverb=62, rsize=86, spread="Open", bengine="Organ", bshape=0, bcutoff=60, benv=0, bsustain=100),
    prog("Green Room Organ", engine="Organ", shape=26, color=55, sub=0, detune=12, cutoff=78, touch=30, env=0, attack=0, sustain=100, release=10, chorus=55, ctype="Vibrato", crate=6.2, cdepth=28, drive=22, reverb=22, bengine="Organ", bshape=8, bcolor=20, bsub=40, bcutoff=56),
    prog("Sunday Shout", engine="Organ", shape=50, color=40, sub=0, detune=16, cutoff=88, touch=45, env=0, attack=0, sustain=100, release=10, drive=38, tremolo=34, ttype="Harmonic", trate="1/16", squeeze=30, reverb=28, m7=1, bengine="Organ", bshape=20, bcolor=30, bcutoff=60),
    prog("Pipe Dream House", engine="Organ", shape=12, color=88, sub=20, detune=8, cutoff=70, touch=40, env=0, decay=34, sustain=45, release=14, perform="Pattern", pattern="Skip", rate="1/16", gate=60, feel=45, squeeze=40, reverb=20, m7=1, scale="Minor", bengine="Organ", bshape=0, bcolor=60, bsub=60, bcutoff=52, bmove="Skip"),
    # pluck: real strings
    prog("Nylon Afternoon", engine="Pluck", shape=8, color=28, sub=0, detune=6, cutoff=76, touch=70, env=0, decay=80, sustain=75, release=40, perform="Strum", feel=30, order="Up Down", reverb=26, double="Low", bengine="Pluck", bshape=15, bcolor=20, bsub=15, bcutoff=62),
    prog("Twelve Wires", engine="Pluck", shape=66, color=52, sub=0, detune=34, wide=90, cutoff=86, touch=65, env=0, decay=80, sustain=80, release=46, perform="Strum", feel=36, order="Up Down", chorus=40, reverb=34, double="Both"),
    prog("Harp In The Fern", engine="Pluck", shape=30, color=12, sub=0, detune=10, cutoff=84, touch=60, env=0, decay=85, sustain=70, release=72, perform="Harp", feel=40, reverb=56, rsize=78, echo=18, maj7=1),
    prog("Clav Cabinet", engine="Pluck", shape=84, color=92, sub=0, detune=4, cutoff=62, reso=38, env=34, touch=85, decay=34, sustain=20, release=8, perform="Pattern", pattern="Skip", rate="1/16", gate=50, feel=70, squeeze=50, drive=20, phaser=35, reverb=12, m7=1, scale="Dorian", bengine="Pluck", bshape=50, bcolor=40, bcutoff=52, bmove="Skip"),
    prog("Koto Rain", engine="Pluck", shape=48, color=76, sub=0, detune=8, cutoff=86, touch=70, env=0, decay=70, sustain=40, release=56, perform="Arp 2", rate="1/16", order="Random", gate=110, feel=65, echo=36, etime="1/8 D", reverb=44, scale="Minor"),
    # mallet: struck bars, from wood to bell
    prog("Rosewood Steps", engine="Mallet", shape=0, color=36, sub=0, detune=6, cutoff=86, touch=75, env=0, decay=80, sustain=80, release=52, perform="Pattern", pattern="Broken", rate="1/16", gate=90, feel=65, reverb=32, bengine="Mallet", bshape=0, bcolor=30, bsub=40, bcutoff=60),
    prog("Vibes At Closing", engine="Mallet", shape=33, color=22, sub=0, detune=10, cutoff=80, touch=70, env=0, decay=85, sustain=85, release=62, tremolo=46, ttype="Amp", trate="1/8", tshape=0, reverb=38, maj7=1, nine=1, spread="Drop 2", bengine="Pluck", bshape=12, bcolor=10, bsub=30, bcutoff=52),
    prog("Glass Orchard", engine="Mallet", shape=66, color=40, sub=0, detune=14, cutoff=92, touch=65, env=0, decay=85, sustain=80, release=74, perform="Strum 2", feel=42, echo=30, reverb=58, rsize=80, spread="Open"),
    prog("Clock Tower", engine="Mallet", shape=100, color=58, sub=12, detune=12, cutoff=84, touch=60, env=0, decay=90, sustain=85, release=78, reverb=64, rsize=90, scale="Harm. Min", spread="Wide", bengine="Mallet", bshape=90, bcolor=30, bcutoff=58, bdecay=80, brelease=60),
    # choir: a mouth that opens when the key is played harder
    prog("Moss Choir", engine="Choir", shape=48, color=52, sub=6, detune=20, wide=90, cutoff=84, touch=60, env=0, attack=34, sustain=90, release=58, chorus=35, ctype="Ensemble", reverb=62, rsize=84, spread="Open"),
    prog("Oohs On The Bus", engine="Choir", shape=6, color=34, sub=10, detune=12, cutoff=78, touch=65, env=0, attack=18, sustain=85, release=36, reverb=34, tape=32, m7=1, spread="Drop 2", bengine="Pluck", bshape=10, bcolor=15, bcutoff=50),
    prog("Robot Vespers", engine="Choir", shape=74, color=6, sub=18, detune=8, cutoff=80, reso=22, touch=70, env=20, attack=4, decay=46, sustain=60, release=24, perform="Arp", rate="1/8", gate=95, feel=60, phaser=48, prate=0.2, echo=30, reverb=40, scale="Phrygian", key="E"),
    prog("Chop Choir", engine="Choir", shape=52, color=20, sub=0, detune=16, cutoff=86, touch=80, env=0, attack=0, decay=36, sustain=35, release=10, perform="Pattern", pattern="Tresillo", rate="1/16", gate=80, feel=70, squeeze=45, reverb=26, echo=20, scale="Minor", bengine="Saws", bshape=12, bcutoff=34, bmove="Octaves"),
]


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        import math
        for line in "\n".join(f.read_text() for f in sorted((root / "build").glob("levels?.txt"))).splitlines():
            parts = line.split("\t")
            if len(parts) < 4 or parts[0] != "LEVEL":
                continue
            name, rms, peak = parts[1], float(parts[2]), float(parts[3])
            now = levels.get(name, panel.params[0][2])
            step = min(TARGET_DB - rms, 20 * math.log10(PEAK_MAX / max(peak, 1e-6)))
            levels[name] = round(max(-30.0, min(3.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "cz_params.h"', "namespace cz {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[48]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            _, _, _, lo, hi, _, _, _, _ = panel.params[panel.ID[k]]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 48 and len(name) <= 24, name
        items = ", ".join("{k%s, %gf}" % (k, x) if isinstance(x, float) and x != int(x) else "{k%s, %d}" % (k, x)
                          for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/cz_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()
