"""Chordz's skin: the live parts on top of the rendered shell.

    build/probe show                                                       (writes build/show.json and build/names.txt)
    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The pages are 3D plates baked once with Blender (tools/panel_paint.py, then tools/render_plates.py -> tools/chassis/,
checked in). This script needs only Pillow + NumPy and writes skins/ (TUI.json, Q-Links.json, PNGs):

  knobs      the plate holds the knob; a film strip holds its engraved pointer (handbook shared/knob_indent_line.py);
             the big voicing dial has its own strip, one picture for each click
  read-outs  the plate holds the dark glass; the live value is a Label on it, lime, tangerine where it is about the bass
  the screen three Labels on display parameters: the chord's name, its notes, key and way of playing
  buttons    two film strips of 16 pictures (all combinations of four buttons), cut out of the resting and the lit plate,
             on display parameters, so they also light for the pads and the keys; invisible touch buttons lie on top
  keys       film strips of 27 pictures: three keys, each off, lime or tangerine, cut out of the three plates

Six function keys, every page in vertical Q-Link columns (top knob = top control); the page lists and the parameter
order come from tools/panel.py, every position from tools/panel_geom.py.
"""
import argparse
import json
import os
import sys
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import (  # noqa: E402
    HIT_IMAGE, Obj, obj, entry, component_definition as comp, action, hit_button,
    knob_filmstrip_data, overlay_component, knob_overlay_data, dump_json,
)
import art, gc_mark, panel  # noqa: E401,E402,F401  # gc_mark prints the Greasy.wtf mark via panel_paint.py
import panel_geom as G  # noqa: E402
from knob_indent_line import indent_line_strip  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path)
ap.add_argument("out", type=Path)
ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)

P = json.loads(args.params.read_text(encoding="utf-8"))["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), \
    "tools/panel.py and %s disagree" % args.params
# The previews show what the engine itself reports with a chord held: {id: [value, text]}.
SHOW = json.loads((args.params.parent / "show.json").read_text(encoding="utf-8"))

ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text(encoding="utf-8"))
KNOB_BOX, DIAL_BOX = 72, 156      # the pointer strips' frames: the whole knob is the drag area
FRAMES = 101
CLICKS = int(panel.params[ID["voicing"]][4] - panel.params[ID["voicing"]][3]) + 1
VALUE_SIZE = 28
TEXT = 0.72                       # a label's height on the MPC, as a Pillow font size


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def value(pid): return int(SHOW[pid][0])


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff12180c")}
tabs, links, touch = [], [], []
ACTS = [
    action("Mouse Down", "Q-Link", "Data", ""),
    action("Double Click", "Show Overlay", "Data", "knob overlay"),
    action("Enter Pressed", "Show Overlay", "Data", "knob overlay"),
]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame(name, frames, n):
    im = assets[name]
    h = im.height // frames
    return im.crop((0, n * h, im.width, (n + 1) * h))


def value_label(col, size, just="left"):
    return obj(
        ("version", 1),
        ("textStyle", obj(
            ("version", 1),
            ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
            ("colour", argb(col)),
            ("justification", just + " verticallyCentred"),
            ("case", "Original"),
        )),
        ("type", "Value"),
        ("handleName", "Data"),
    )


def focus(w, h):
    return entry(
        "focus", "Focus",
        obj(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", argb(G.FOCUS)),
            ("backgroundInset", 1.0), ("outlineThickness", 2.0)),
        rect(0, 0, w, h), "No", "Show", "WhenFocussed",
    )


def picture(name, file, frames, i, x, y, now):
    """A film strip that shows a display parameter (no touch); `now` is the preview's frame."""
    im = assets[file]
    h = im.height // frames
    data = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data"))
    kids.append(entry(name, "Image", data, rect(x, y, im.width, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame(file, frames, now), (int(x), int(y)))


def pointer_strip(kind):
    box, frames, at = (DIAL_BOX, CLICKS, PTR["dial"]) if kind == "dial" else (KNOB_BOX, FRAMES, PTR["knob"])
    c = box / 2.0
    paint = (250, 250, 240) if kind == "warm" else (26, 34, 22)
    return indent_line_strip(box, frames, (c, c + at["dy"]), (at["rx"], 0), (0, -at["ry"]), sweep=G.SWEEP,
                             rho=(0.42, 0.93) if kind == "dial" else (0.10, 0.95), width=0.10 if kind == "dial" else 0.22,
                             depth=1.4 if kind == "dial" else 1.0, paint=paint)


def live_text(x, y, w, h, s, size, col, anchor="lm"):
    """Preview only: roughly what the MPC's own value label will show."""
    f = art.font(int(round(size * TEXT)), "bold")
    assert f.getlength(s) <= w, "text too wide: %s" % s
    ImageDraw.Draw(fg).text((x if anchor == "lm" else x + w / 2.0, y + h / 2.0), s, font=f, fill=col, anchor=anchor)


def cell(i, q):
    """One knob with its live value: the whole cell selects its Q-Link column, the knob's own box turns it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    kind = "dial" if G.is_dial(q) else "warm" if G.is_bass(i) else "pale"
    file = asset("pointer_%s.png" % kind, lambda: pointer_strip(kind))
    box, frames = (DIAL_BOX, CLICKS) if kind == "dial" else (KNOB_BOX, FRAMES)
    ink, pad = G.TANGERINE if kind == "warm" else G.LIME, 2 if kind == "dial" else 9
    text_w = wx1 - wx0 - (4 if kind == "dial" else 12)
    key = "cell %s %d" % (kind, w)
    if key not in defs:
        defs[key] = comp(
            ACTS,
            [
                focus(w, h),
                entry("knob", "Knob", knob_filmstrip_data(file, frames), rect(kx - x0 - box / 2, ky - y0 - box / 2, box, box), "No", "Show", "Always"),
                entry("value", "Label", value_label(ink, VALUE_SIZE, "horizontallyCentred" if kind == "dial" else "left"),
                      rect(wx0 - x0 + pad, wy0 - y0, text_w, wy1 - wy0), "No", "Show", "Always"),
            ],
            "00000000",
        )
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")),
                      rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    live_text(wx0 + pad, wy0, text_w, wy1 - wy0, P[i]["display"], VALUE_SIZE, ink, "mm" if kind == "dial" else "lm")
    fg.alpha_composite(frame(file, frames, int(round(P[i]["default"] * (frames - 1)))), (int(kx - box / 2), int(ky - box / 2)))


# ---- PLAY's face ------------------------------------------------------------------------------------------------------
@lru_cache(None)
def bakes():
    return [Image.open(CHASSIS / ("plate_play%s.png" % t)).convert("RGBA") for t in ("", "_lit", "_bass")]


def button_strip(row):
    """16 pictures of four buttons: clear where a button rests (the page shows through), the lit bake where it is on."""
    lit = bakes()[1]
    four = G.buttons()[4 * row:4 * row + 4]
    x0, y0, x1, y1 = four[0][1][0] - 4, four[0][1][1] - 4, four[3][1][2] + 4, four[0][1][3] + 4
    im = Image.new("RGBA", (x1 - x0, (y1 - y0) * 16))
    for n in range(16):
        for b in range(4):
            if n >> b & 1:
                bx0, by0, bx1, by1 = four[b][1]
                q = (bx0 - 3, by0 - 3, bx1 + 3, by1 + 3)
                im.paste(lit.crop(q), (q[0] - x0, q[1] - y0 + n * (y1 - y0)))
    return im


@lru_cache(None)
def key_masks():
    """one mask a key, on the whole screen: black keys with their fronts, white keys without what the black ones cover"""
    s, size = 4, (G.W, G.H)
    keys = G.keys()

    def draw(q, below):
        x0, y0, x1, y1 = q
        im = Image.new("L", (size[0] * s, size[1] * s))
        ImageDraw.Draw(im).rectangle((x0 * s, y0 * s, x1 * s, (y1 + below) * s), fill=255)
        return im.resize(size, Image.BOX)

    black = {n: draw(q, G.rise(G.BLACK_DZ - G.WHITE_DZ)) for n, (b, q) in enumerate(keys) if b}
    cover = Image.new("L", size)
    for m in black.values():
        cover = ImageChops.lighter(cover, m)
    clear = ImageChops.invert(cover)
    return [black[n] if b else ImageChops.multiply(draw(q, G.rise(0.10)), clear) for n, (b, q) in enumerate(keys)]


KEY_TOP, KEY_BOTTOM = G.KEYS_BOX[1], G.KEYS_BOX[3]


def group_box(masks, g):
    boxes = [masks[3 * g + k].getbbox() for k in range(3)]
    return min(b[0] for b in boxes), KEY_TOP, max(b[2] for b in boxes), KEY_BOTTOM


def key_strip(masks, plates, g):
    q = group_box(masks, g)
    w, h = q[2] - q[0], q[3] - q[1]
    im = Image.new("RGBA", (w, h * 27))
    for n in range(27):
        cellim = Image.new("RGBA", (w, h))
        for k in range(3):
            state = n // 3 ** k % 3
            if state:
                part = plates[state].crop(q)
                part.putalpha(masks[3 * g + k].crop(q))
                cellim.alpha_composite(part)
        im.paste(cellim, (0, n * h))
    return im


def status():
    """MIDI: where the chord and the bass go, in words"""
    for pid, (x0, y0, x1, y1) in G.STATUS:
        ink = G.TANGERINE if G.is_bass(ID[pid]) else G.LIME
        kids.append(entry(pid, "Label", value_label(ink, 25), rect(x0 + 10, y0, x1 - x0 - 16, y1 - y0), "No", "Show", "Always", remap=[("Data", handle(ID[pid]))]))
        live_text(x0 + 10, y0, x1 - x0 - 16, y1 - y0, SHOW[pid][1], 25, ink)


def the_face():
    x0, _, x1, _ = G.SCREEN
    for pid, top, high, size in G.SCREEN_LINES:
        x, w = x0 + 14, x1 - x0 - 28
        ink = G.LIME if pid == "sname" else (150, 190, 84)
        if pid == "sname":
            f = art.font(int(round(size * TEXT)), "bold")
            wide = [n for n in (args.params.parent / "names.txt").read_text().splitlines() if f.getlength(n) > w]
            assert not wide, "chord names too wide for the screen: %s" % wide[:5]
        kids.append(entry(pid, "Label", value_label(ink, size), rect(x, top, w, high), "No", "Show", "Always", remap=[("Data", handle(ID[pid]))]))
        live_text(x, top, w, high, SHOW[pid][1], size, ink)
    four = G.buttons()
    for row, pid in enumerate(("ltype", "lext")):
        picture(pid, asset("buttons_%d.png" % row, lambda: button_strip(row)), 16, ID[pid], four[4 * row][1][0] - 4, four[4 * row][1][1] - 4, value(pid))
    asset(HIT_IMAGE, lambda: Image.new("RGBA", (80, 62)))
    for pid, (bx0, by0, bx1, by1), _, _ in four:
        q = (bx0 - 4, by0 - 3, bx1 - bx0 + 8, by1 - by0 + 6)
        kids.append(hit_button("touch " + pid, 1, 1, rect(*q), [("Data", handle(ID[pid]))]))
        touch.append((len(tabs), P[ID[pid]]["name"]) + q)
    masks, plates = key_masks(), bakes()
    for g in range(panel.GROUPS):
        q = group_box(masks, g)
        file = asset("keys_%d.png" % g, lambda: key_strip(masks, plates, g))
        picture("keys %d" % (g + 1), file, 27, ID["lkey%d" % g], q[0], q[1], value("lkey%d" % g))


# ---- page plumbing -------------------------------------------------------------------------------------------
def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    label, key, sub = panel.TABS[num]
    assert label == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(
        ("version", 1),
        ("tabName", name),
        ("fnKeyIndex", key),
        ("fnKeySubIndex", sub),
        ("componentDefinition", comp([], kids, argb(G.SHELL), bg_image=file)),
        ("qlinkBoundsData", boxes),
    ))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy()
    im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%d-%s.png" % (num + 1, name)))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(220, 60, 30), width=2)
    im.convert("RGB").save(args.preview / ("%d-%s (Q-Link frames).png" % (num + 1, name)))


for name in G.PAGES:
    bg = Image.open(CHASSIS / G.plate(name)).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg, kids = Image.new("RGBA", bg.size), []
    if name == "PLAY":
        the_face()
    if name == "MIDI":
        status()
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), column in G.columns(name):
        for i, q in column:
            cell(i, q)
        groups.append([i for i, _ in column])
        boxes.append(rect(fx0 + 3, G.ROW0 - 3, fx1 - fx0 - 6, column[-1][1][3] - G.ROW0 + 6))
    finish(name, groups, boxes)
art.tile_art(bakes(), key_masks()).save(args.params.parent / "tile_art.png")

# The 16 knobs in the MPC's Program mode: the voice, the way of playing, the sound, and what is reached for next.
PROGRAM_MODE = [["voicing", "bassdial", "spread", "tone"], ["perform", "feel", "rate", "key"], ["cutoff", "shape", "attack", "release"],
                ["chorus", "echo", "reverb", "volume"]]

# ---- checks ---------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]
        tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {n for _, n, *_ in touch}
missing = [p[1] for p in panel.params[:panel.SOUND] + panel.params[panel.SOUND + panel.LIVE:] if p[1] not in placed]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    assert im.height <= 8192, "%s is too tall for the MPC" % name
    if not name.startswith("page_"):
        total += im.width * im.height * 4
        print("  %-18s %4d x %-6d %5.2f MB" % (name, im.width, im.height, im.width * im.height * 4 / 1e6))
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * G.W * G.H * 4 / 1e6))

order = sorted(range(len(tabs)), key=lambda n: panel.TABS[n][1:])          # a sub-page goes right after its key's first page
tabs, links = [tabs[n] for n in order], [links[n] for n in order]
for p in P:      # what the plugin says while the skin is built ends up on the MPC for good
    q = panel.params[p["index"]]
    assert q[6] != "choice" or p["choices"] == q[7], "%s: the plugin names its choices %s" % (q[1], p["choices"])
strings = [obj(("key", handle(p["index"])), ("value", p["choices"]))
           for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(
    ("version", 1),
    ("componentDefinitions", obj(
        ("version", 2),
        ("importFiles", []),
        ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]),
    )),
    ("replacementStrings", strings),
    ("info", info),
    ("tabs", tabs),
)
q = obj(
    ("version", 4),
    ("info", info),
    ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
    ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])),
)
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf-8")
