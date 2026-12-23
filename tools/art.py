"""Chordz artwork that is not part of the rendered shell: the fonts and the Sounds mode tile's background."""
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageFont

import panel_geom as G

HERE = Path(__file__).resolve().parent


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def tile_art(plates, masks, w=1080, h=440):
    """The tile's background: the lit keys of a chord with its bass, under the see-through edge of the shell."""
    rest, lit, bass = plates
    im = rest.copy()
    im.paste(bass, (0, 0), masks[2])
    for n in (5, 9, 12, 16):
        im.paste(lit, (0, 0), masks[n])
    x0, _, x1, y1 = G.KEYS_BOX
    return im.crop((x0, y1 - 199, x1, y1 + 1)).convert("RGB").resize((w, h), Image.LANCZOS)
