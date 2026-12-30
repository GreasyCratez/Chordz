"""panel_geom.py - where everything sits on Chordz's six pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart. It needs only panel.py.

The bake's camera is orthographic and tilted TILT degrees, so a rectangle on the panel stays a rectangle on the screen
and a point of the panel's top lands exactly where it is written here. Things that stand up shift upwards by
height * sin(TILT) * PPU pixels.

The instrument: a see-through lime shell with its circuit board showing, sand-blasted (frosted) where there is print;
graphite knobs with pale caps; dark glass. Lime light always means the chord, tangerine always means the bass.
PLAY adds the face on the left: the screen, the eight chord buttons and two octaves of keys that light up.
Same route as Tinez and Strataz (handbook references/synth-panel.md).
"""
import math
import os

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
PANEL_Z = 0.42                    # top of the shell
CHEEK = 36                        # each side of the shell, in screen pixels
KNOB = (0.32, 0.37)               # skirt radius and height, in units (1 unit = PPU pixels)
DIAL = (0.74, 0.30)               # the big voicing dial
CAP = 0.56                        # the cap's radius, in skirt radii
SWEEP = 270.0                     # a knob's travel in degrees, centred on 12 o'clock

HEADER_Y = 31
COL_TOP, COL_BOT = 64, 620        # a column's frosted field
TAB_H = 26
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42

# ---- the colours every tool shares (RGB) -----------------------------------------------------------------------------
SHELL = (150, 214, 40)            # the plastic, as light through it
FROST = (204, 242, 116)           # the plastic, sand-blasted
INK = (16, 26, 10)                # print
SOFT = (34, 52, 18)               # notes, the page's description
TAB = (22, 34, 14)                # a column's title tab
TAB_TEXT = (226, 246, 190)
LIME = (196, 246, 84)             # the chord, as light
TANGERINE = (255, 158, 66)        # the bass, as light
TANGERINE_INK = (138, 42, 0)      # the bass, as print
ZERO_INK = (150, 24, 10)          # the middle mark of a knob that goes both ways
FOCUS = (232, 92, 24)

BASS_IDS = {"bassdial", "basslevel", "bassfx", "bmode", "bmove", "glide", "midibass", "bassto"} | {p[0] for p in panel.params if p[0].startswith("b") and p[0] != "bend"}


def is_bass(i):
    return panel.params[i][0] in BASS_IDS


def columns_x(page):
    """[(x, width)] of a page's columns."""
    if page == "PLAY":
        return [(574, 192), (774, 227), (1009, 227)]
    return [(44 + 300 * c, 292) for c in range(4)]


def cell_rect(page, c, r):
    x, w = columns_x(page)[c]
    if page == "PLAY" and c == 0:                 # the big dial takes two rows
        if r == 0:
            return (x + 5, ROW0, x + w - 5, ROW0 + PITCH + CELL_H)
        r += 1
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def is_dial(cell):
    return cell[3] - cell[1] > CELL_H + 1


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    w = x1 - x0
    if is_dial(cell):
        cx = (x0 + x1) / 2.0
        return dict(knob=(cx, y0 + 126), name=(cx, y0 + 15), window=(cx - 46, y1 - 46, cx + 46, y1 - 46 + WIN_H - 2))
    k, n, g = (45, 88, 86) if w < 200 else (48, 99, 96) if w < 260 else (50, 104, 100)
    return dict(knob=(x0 + k, y0 + 66), name=(x0 + n, y0 + 36), window=(x0 + g, y0 + 56, x1 - (6 if w < 260 else 9), y0 + 56 + WIN_H))


# ---- PLAY's face ------------------------------------------------------------------------------------------------------
FACE = (44, COL_TOP, 566, COL_BOT)
SCREEN = (60, 74, 550, 222)
SCREEN_LINES = [("sname", 80, 74, 62), ("snotes", 152, 34, 28), ("sinfo", 186, 32, 24)]      # parameter, top, height, text size
BTN_X, BTN_W, BTN_PITCH = 60, 109, 127
BTN_ROWS = [(240, 74), (328, 74)]                 # top and height of a key's touch area
KEYS_BOX = (60, 420, 550, 610)
WHITE_W = 490 / 14.0
BLACK_W, BLACK_H = 23, 108
WHITE_DZ, BLACK_DZ, BTN_DZ = 0.12, 0.34, 0.20     # how far their tops stand over the shell
BTN_LABELS = ["DIM", "MIN", "MAJ", "SUS", "6", "m7", "M7", "9"]


def rise(dz):
    """a wall this high shows this many pixels of its front"""
    return dz * math.sin(math.radians(TILT)) * PPU


def buttons():
    """[(parameter id, touch rectangle x0 y0 x1 y1, cap top rectangle, word)]"""
    out = []
    for n, pid in enumerate(panel.BUTTONS):
        x = BTN_X + BTN_PITCH * (n % 4)
        y, h = BTN_ROWS[n // 4]
        out.append((pid, (x, y, x + BTN_W, y + h), (x + 3, y + 2, x + BTN_W - 3, y + h - 8), BTN_LABELS[n]))
    return out


def keys():
    """24 keys: (is black, top rectangle on the screen). C to B twice."""
    x0, y0, _, y1 = KEYS_BOX
    out = []
    w = 0
    for n in range(24):
        if n % 12 in (1, 3, 6, 8, 10):
            lean = {1: -3, 3: 3, 6: -4, 8: 0, 10: 4}[n % 12]
            cx = x0 + w * WHITE_W + lean
            out.append((True, (cx - BLACK_W / 2.0, y0 - 4, cx + BLACK_W / 2.0, y0 - 4 + BLACK_H)))
        else:
            out.append((False, (x0 + w * WHITE_W + 0.8, y0, x0 + (w + 1) * WHITE_W - 0.8, y1 - 5)))
            w += 1
    return out


# ---- what is on each page -------------------------------------------------------------------------------------------
PAGES = [t[0] for t in panel.TABS]
SUBTITLE = {
    "PLAY": "one key, one chord",
    "CHORD": "key lock, patterns, buttons and tuning",
    "SOUND": "the voice of the chord",
    "BASS": "the note underneath",
    "MOTION": "chorus, phaser, tremolo and color",
    "SPACE": "echo, reverb and output",
    "MIDI": "chords for other tracks",
}
# Notes: (column, title, paragraphs). They fill the columns a page does not use; panel_paint breaks the lines.
NOTES = {
    "SPACE": [(3, "HOW TO PLAY", [
        "Pads 1 to 8, or the lowest octave of keys, are the eight buttons. Hold one, then play a key above.",
        "Pads 9 to 12: voicing down, voicing up, hold, bass.",
        "Two types at once make more: min + maj is a fifth, maj + sus is sus2, dim + maj is augmented.",
        "The mod wheel turns the voicing dial.",
    ])],
    "MIDI": [(1, "PLAY OTHER TRACKS", [
        "1. Set OUTPUT to MIDI, or to Both to hear Chordz's internal sound as well.",
        "2. On the track to play, pick Chordz MIDI Out as MIDI input and set MONITOR to In or Merge.",
        "Not in the list? In the MPC's Preferences, MIDI page, turn on Track for Chordz MIDI Out.",
    ]), (2, "SPLIT CHORD + BASS", [
        "1. Give CHORD CH. and BASS CH. two different channels.",
        "2. Chord's track: set its MIDI input channel to CHORD CH.",
        "3. Bass's track: set it to BASS CH.",
        "To keep them together, set BASS CH. to As chord.",
    ]), (3, "CHANNELS", [
        "Ch 1 is left out: your keys and pads play Chordz on it.",
        "Off: that part is not sent.",
        "With several Chordz, give each its own channels.",
        "Below: what goes out right now, and where.",
    ])],
}
# MIDI: two more read-outs at the foot of the last column: where the chord and the bass go right now
STATUS = [("chordto", (956, 498, 1224, 540)), ("bassto", (956, 558, 1224, 600))]
NOTE_SIZE, NOTE_PITCH, NOTE_GAP = 23, 30, 17

PREFIX = ("Bass ", "Vibrato ", "Chorus ", "Phaser ", "Tremolo ", "Echo ", "Reverb ")
NAMES = {"voicing": "VOICING", "bassdial": "BASS", "basslevel": "BASS VOL", "bassfx": "BASS IN FX", "vrate": "VIB. RATE", "follow": "FOLLOW OCT.", "zone": "CHORD KEYS",
         "bsub": "SUB", "send": "SEND", "chordch": "CHORD CH.", "midibass": "BASS CH."}
OWN = {"Chorus": "AMOUNT", "Phaser": "AMOUNT", "Tremolo": "AMOUNT", "Echo": "AMOUNT", "Reverb": "AMOUNT"}


def short(i, caption=""):
    pid, name = panel.params[i][:2]
    if pid == "basslevel" and caption == "BASS":
        return "LEVEL"
    if pid in NAMES:
        return NAMES[pid]
    if name.upper() == caption and name in OWN:
        return OWN[name]
    for pre in PREFIX:
        if name.startswith(pre) and len(name) > len(pre):
            name = name[len(pre):]
            break
    return name.upper()


def columns(page):
    """[(caption, field rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x, w = columns_x(page)[c]
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle, printed name)."""
    return [(i, q, short(i, caption)) for caption, _, col in columns(page) for i, q in col]


def notes(page):
    out = []
    for c, title, paragraphs in NOTES.get(page, []):
        assert c >= len(panel.pages[page]), "notes go in a spare column"
        x, w = columns_x(page)[c]
        out.append(((x, COL_TOP, x + w, COL_BOT), title, x + 18, COL_TOP + 58, w - 34, paragraphs))
    return out


def plate(page, kind="plate"):
    return "%s_%s.png" % (kind, page.lower())


CHASSIS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "chassis")
