"""panel_paint.py - what is printed on Chordz's see-through shell, and the circuit board under it (3 x screen pixels).

    python tools/panel_paint.py     writes tools/chassis/print_<page>.png (ink, clear where there is none),
                                    frost_<page>.png (white = sand-blasted plastic) and board.png

Dark ink on frosted lime: the Greasy.wtf mark (gc_mark.stamp, never the name in a font), the CHORDZ wordmark, a title tab
on every Q-Link column (tangerine when the column is about the bass), a ring of scale marks round every knob, names, notes.
The board is our own drawing: it is not a copy of any product's.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
OUT = G.CHASSIS


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf", "italic": "Barlow-BlackItalic.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def width(s, size, track=0.0, kind="semi"):
    f = font(size, kind)
    return sum(f.getlength(c) for c in s) / S + track * (len(s) - 1) if track else f.getlength(s) / S


def text(d, x, y, s, size, fill=G.INK, anchor="lm", track=0.0, kind="semi"):
    """Text at screen pixel x, y. Returns its width in screen pixels."""
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    w = width(s, size, track, kind)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def wrap(s, size, room, track, kind):
    lines, line = [], ""
    for word in s.split():
        t = (line + " " + word).strip()
        if line and width(t, size, track, kind) > room:
            lines.append(line)
            line = word
        else:
            line = t
    return lines + [line]


def field(d, f, box, title, tint=G.TAB):
    """A frosted field with a thin line round it and its title in a dark tab at the top left."""
    x0, y0, x1, y1 = box
    f.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=10 * S, fill=255)
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=10 * S, outline=G.SOFT, width=int(1.4 * S))
    if not title:
        return
    w = width(title, 19, 1.8)
    assert x0 + w + 30 < x1, "tab too wide: " + title
    d.rounded_rectangle([x0 * S, y0 * S, (x0 + w + 30) * S, (y0 + G.TAB_H) * S], radius=10 * S, fill=tint)
    d.rectangle([x0 * S, (y0 + 13) * S, (x0 + 12) * S, (y0 + G.TAB_H) * S], fill=tint)
    d.rectangle([(x0 + w + 17) * S, y0 * S, (x0 + w + 30) * S, (y0 + 12) * S], fill=tint)
    text(d, x0 + 15, y0 + G.TAB_H / 2.0 - 0.5, title, 19, G.TAB_TEXT, "lm", 1.8)


def scale(d, x, y, r, bipolar, steps=0, ink=G.INK):
    """Scale marks round a knob: eleven, or one per choice of a short list. The middle of a two-way knob is red."""
    n = steps if 2 <= steps <= 24 else 11
    for i in range(n):
        a = math.radians(-G.SWEEP / 2.0 + G.SWEEP * i / (n - 1))
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or 2 <= steps <= 12
        centre = bipolar is not None and i == bipolar
        p = [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r + 5, r + (13.5 if centre else 12 if major else 9.5))]
        d.line([(p[0][0] * S, p[0][1] * S), (p[1][0] * S, p[1][1] * S)], fill=G.ZERO_INK if centre else ink if major else G.SOFT,
               width=int((3.4 if centre else 2.2 if major else 1.6) * S))


def header(im, d, f, page):
    y = G.HEADER_Y
    x = 60
    ends = []
    # measured first, so the frosted pill fits its words; the middle stays clear and shows the board
    x1 = x + 92 + 20
    w1 = width("CHORDZ", 34, 5.5, "italic")
    x2 = x1 + w1 + 20
    w2 = width(G.SUBTITLE[page], 22, 0.4, "medium")
    ends.append((44, x2 + 18 + w2 + 22))
    wr = width(page, 23, 3.4)
    ends.append((1236 - wr - 44, 1236))
    assert ends[0][1] < ends[1][0] - 60, "header text collides on " + page
    for a, b in ends:
        f.rounded_rectangle([a * S, 8 * S, b * S, 55 * S], radius=23 * S, fill=255)
        d.rounded_rectangle([a * S, 8 * S, b * S, 55 * S], radius=23 * S, outline=G.SOFT, width=int(1.4 * S))
    gc_mark.stamp(im, x * S, int((y - 92 / gc_mark.ASPECT / 2) * S), 92 * S, G.INK)
    text(d, x1, y - 0.5, "CHORDZ", 34, G.INK, "lm", 5.5, "italic")
    d.line([x2 * S, (y - 13) * S, x2 * S, (y + 13) * S], fill=G.SOFT, width=int(1.4 * S))
    text(d, x2 + 18, y + 0.5, G.SUBTITLE[page], 22, G.SOFT, "lm", 0.4, "medium")
    text(d, 1236 - 22, y, page, 23, G.INK, "rm", 3.4)


def paint(page):
    im = Image.new("RGBA", (G.W * S, G.H * S), G.INK + (0,))
    frost = Image.new("L", im.size, 0)
    d, f = ImageDraw.Draw(im), ImageDraw.Draw(frost)
    header(im, d, f, page)
    for caption, box, _ in G.columns(page):
        field(d, f, box, caption, G.TANGERINE_INK if caption == "BASS" or page == "BASS" else G.TAB)
    for i, cell, name in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        steps = len(par[7]) if par[6] == "choice" else par[4] - par[3] + 1 if par[6] == "int" else 0      # one mark per choice or whole step
        zero = -par[3] if par[6] == "int" and par[3] < 0 else 5 if par[3] == -par[4] else None
        ink = G.TANGERINE_INK if G.is_bass(i) else G.INK
        big = G.is_dial(cell)
        scale(d, p["knob"][0], p["knob"][1], (G.DIAL if big else G.KNOB)[0] * G.PPU, zero, steps, ink)
        size = 24 if big else 22
        track = 2.4 if big else 1.4
        room = cell[2] - 2 - p["name"][0]
        while not big and width(name, size, track) > room and size > 19:
            size, track = size - 0.5, max(0.3, track - 0.3)
        w = text(d, p["name"][0], p["name"][1], name, size, ink, "mm" if big else "lm", track)
        assert big or w <= room, "name too wide: " + name
    for box, title, x, y, room, paragraphs in G.notes(page):
        field(d, f, box, title)
        for n, para in enumerate(paragraphs):
            y += G.NOTE_GAP if n else 0
            for line in wrap(para, G.NOTE_SIZE, room, 0.2, "medium"):
                text(d, x, y, line, G.NOTE_SIZE, G.SOFT, "lm", 0.2, "medium")
                y += G.NOTE_PITCH
        assert y - G.NOTE_PITCH + 12 < G.COL_BOT, "notes too long on " + page
    im.save(os.path.join(OUT, G.plate(page, "print")))
    frost.filter(ImageFilter.GaussianBlur(1.5 * S)).resize((G.W, G.H), Image.LANCZOS).save(os.path.join(OUT, G.plate(page, "frost")))


def caps():
    """The words on the button caps: one picture over the whole page, clear elsewhere (used by the bake)."""
    im = Image.new("RGBA", (G.W * S, G.H * S), G.INK + (0,))
    d = ImageDraw.Draw(im)
    for _, _, (x0, y0, x1, y1), word in G.buttons():
        text(d, (x0 + x1) / 2.0, (y0 + y1) / 2.0, word, 30, G.INK, "mm", 1.0 if len(word) > 2 else 0.4)
    im.save(os.path.join(OUT, "caps.png"))


# ---- the circuit board, 1400 x 760 screen pixels at 2 x: it shows a little past the panel's edges -----------------------
BW, BH, BS = 1400, 760, 2


def board():
    rng = np.random.default_rng(303)
    im = Image.new("RGB", (BW * BS, BH * BS), (14, 74, 66))
    d = ImageDraw.Draw(im)
    trace, pour, gold, silk = (52, 142, 112), (20, 92, 80), (236, 196, 96), (226, 238, 222)
    for _ in range(16):                                            # copper pours
        x, y = rng.integers(0, BW), rng.integers(0, BH)
        w, h = rng.integers(80, 300), rng.integers(50, 180)
        d.rounded_rectangle([x * BS, y * BS, (x + w) * BS, (y + h) * BS], radius=10 * BS, fill=pour)
    grid = 10
    for _ in range(150):                                           # buses: parallel tracks with 45 degree bends
        n = int(rng.integers(1, 7))
        x, y = int(rng.integers(0, BW // grid)) * grid, int(rng.integers(0, BH // grid)) * grid
        a, k, b = int(rng.integers(3, 26)) * grid, int(rng.integers(1, 9)) * grid, int(rng.integers(3, 26)) * grid
        sx, sy = rng.choice([-1, 1], 2)
        for j in range(n):
            o = j * 5
            pts = [(x, y + o), (x + sx * a, y + o), (x + sx * (a + k), y + sy * k + o), (x + sx * (a + k + b), y + sy * k + o)]
            if rng.random() < 0.35 and n < 3:
                pts = [(q, p) for p, q in pts]
            d.line([(p * BS, q * BS) for p, q in pts], fill=trace, width=int(2.0 * BS), joint="curve")
            for p, q in (pts[0], pts[-1]):
                d.ellipse([(p - 3.4) * BS, (q - 3.4) * BS, (p + 3.4) * BS, (q + 3.4) * BS], fill=gold)
                d.ellipse([(p - 1.4) * BS, (q - 1.4) * BS, (p + 1.4) * BS, (q + 1.4) * BS], fill=(20, 26, 20))
    f = ImageFont.truetype(os.path.join(HERE, "fonts/BarlowSemiCondensed-SemiBold.ttf"), 13 * BS)
    for k in range(190):                                           # small parts with their names
        x, y = int(rng.integers(10, BW - 30)), int(rng.integers(10, BH - 20))
        up = rng.random() < 0.5
        w, h = (9, 18) if up else (18, 9)
        kind = rng.random()
        body = (30, 30, 34) if kind < .5 else (196, 160, 110) if kind < .85 else (230, 90, 40)
        d.rectangle([(x - 1) * BS, (y - 1) * BS, (x + w + 1) * BS, (y + h + 1) * BS], fill=(214, 216, 212))
        d.rectangle([(x + (0 if up else 4)) * BS, (y + (4 if up else 0)) * BS, (x + w - (0 if up else 4)) * BS, (y + h - (4 if up else 0)) * BS], fill=body)
        if k % 3 == 0:
            d.text(((x + w + 4) * BS, (y - 3) * BS), ("R%d" if kind < .5 else "C%d") % (k + 1), font=f, fill=silk)
    im.save(os.path.join(OUT, "board.png"))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for page in G.PAGES:
        paint(page)
    caps()
    board()
    print("print: %d pages" % len(G.PAGES))
