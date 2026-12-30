"""Chordz's shell, rendered in Blender 5.x (Cycles).

    python tools/panel_paint.py
    blender -b -P tools/render_plates.py -- --all [--draft]
    blender -b -P tools/render_plates.py -- --page PLAY [--state rest|lit|bass] [--draft]

Writes tools/chassis/plate_<page>.png (draft_<page>.png with --draft), for PLAY also plate_play_lit.png (every button and
key lit lime) and plate_play_bass.png (every key lit tangerine), and pointer.json: where a knob's cap sits relative to its
place on the panel. The normal MPC build never runs Blender; the plates are checked in.

A see-through lime shell over a real little world: a circuit board with chips, cans, a coin cell, a speaker and screw
posts, all modelled. The shell is sand-blasted where there is print. The plastic is a thin tinted sheet (no refraction),
so it renders clean and the print stays where panel_geom.py puts it. All geometry is original.
"""
import json
import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import panel_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
STATES = [b for a, b in zip(ARGS, ARGS[1:]) if a == "--state"] or ["rest", "lit", "bass"]
PAGES_TO_RENDER = G.PAGES if "--all" in ARGS else [b for a, b in zip(ARGS, ARGS[1:]) if a == "--page"]
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)
ST, CT = math.sin(T), math.cos(T)
Z = G.PANEL_Z
BOARD_Z = -0.34
EXPOSURE = 0.75


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def setup_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 40 if DRAFT else 192
    scene.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
        try:
            prefs.compute_device_type = backend
            prefs.refresh_devices()
            if any(dev.type == backend for dev in prefs.devices):
                for dev in prefs.devices:
                    dev.use = dev.type == backend
                scene.cycles.device = "GPU"
                break
        except (TypeError, RuntimeError):
            continue
    scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = "RGB"
    scene.world = bpy.data.worlds.new("Studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.18, 0.17, 0.19, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = EXPOSURE
    return scene


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.10
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(m, scale, strength):
    nt = m.node_tree
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


def projected(m, picture, x0, y0, w, h, z, top_only=None, emit=0.0):
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    out = tex.outputs["Color"]
    if top_only is not None:
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        top = nt.nodes.new("ShaderNodeMapRange")
        top.inputs["From Min"].default_value, top.inputs["From Max"].default_value = 0.55, 0.90
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs["A"].default_value = (*top_only, 1)
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], top.inputs["Value"])
        nt.links.new(top.outputs["Result"], mix.inputs["Factor"])
        nt.links.new(out, mix.inputs["B"])
        out = mix.outputs["Result"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    if emit:
        nt.links.new(out, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emit
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def slab(name, x0, y0, x1, y1, z1, h, mat, bevel=0.03, segments=4):
    ya, yb = wy(y0, z1), wy(y1, z1)
    return box(name, (wx((x0 + x1) / 2.0), (ya + yb) / 2.0, z1 - h / 2.0),
               ((x1 - x0) / G.PPU, ya - yb, h), mat, bevel, segments)


def lathe(scene, name, x, y, z0, profile, mat, flutes=0, depth=0.0, seg=200):
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o



def image_node(nt, picture, x0, y0, w, h, z, raw=False):
    """a picture laid over the screen at height z; returns the texture node"""
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    if raw:
        tex.image.colorspace_settings.name = "Non-Color"
    tex.extension = "CLIP"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    return tex


def plastic(name, tint, haze_col, clear=0.10, frosted=0.80, page=None, rough=0.10):
    """Thin see-through sheet: tinted light goes through, a little haze stays in it, the surface shines. With a page it is
    frosted where frost_<page>.png is white and carries the ink of print_<page>.png."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out = N("ShaderNodeOutputMaterial")
    see, haze, shine = N("ShaderNodeBsdfTransparent"), N("ShaderNodeBsdfDiffuse"), N("ShaderNodeBsdfGlossy")
    see.inputs["Color"].default_value = (*tint, 1)
    haze.inputs["Color"].default_value = (*haze_col, 1)
    shine.inputs["Roughness"].default_value = rough
    a, b = N("ShaderNodeMixShader"), N("ShaderNodeMixShader")
    a.inputs["Fac"].default_value = clear
    L(see.outputs[0], a.inputs[1]); L(haze.outputs[0], a.inputs[2])
    fres = N("ShaderNodeFresnel")
    fres.inputs["IOR"].default_value = 1.40
    gloss = N("ShaderNodeMath"); gloss.operation = "MULTIPLY"
    L(fres.outputs[0], gloss.inputs[0]); gloss.inputs[1].default_value = 1.0
    L(gloss.outputs[0], b.inputs["Fac"]); L(a.outputs[0], b.inputs[1]); L(shine.outputs[0], b.inputs[2])
    last = b
    if page:
        frost = image_node(nt, G.plate(page, "frost"), 0, 0, G.W, G.H, Z, True)
        mr = N("ShaderNodeMapRange")
        mr.inputs["To Min"].default_value, mr.inputs["To Max"].default_value = clear, frosted
        L(frost.outputs["Color"], mr.inputs["Value"]); L(mr.outputs["Result"], a.inputs["Fac"])
        dull = N("ShaderNodeMapRange")                               # sand-blasted plastic does not shine
        dull.inputs["To Min"].default_value, dull.inputs["To Max"].default_value = 1.0, 0.12
        L(frost.outputs["Color"], dull.inputs["Value"]); L(dull.outputs["Result"], gloss.inputs[1])
        ink = image_node(nt, G.plate(page, "print"), 0, 0, G.W, G.H, Z)
        paint, c = N("ShaderNodeBsdfDiffuse"), N("ShaderNodeMixShader")
        L(ink.outputs["Color"], paint.inputs["Color"]); L(ink.outputs["Alpha"], c.inputs["Fac"])
        L(b.outputs[0], c.inputs[1]); L(paint.outputs[0], c.inputs[2])
        last = c
    L(last.outputs[0], out.inputs["Surface"])
    return m


def under_the_shell(scene):
    """the board and what stands on it; the same on every page"""
    rnd = random.Random(20)
    board = projected(material("Board", (0.02, 0.1, 0.08), 0.0, 0.45, 0.2), "board.png", -60, -66, 1400, 760, BOARD_Z)
    slab("Board", -60, -66, 1340, 694, BOARD_Z, 0.08, board, 0)
    chip = material("Chip", srgb((34, 34, 38)), 0.0, 0.5)
    tin = material("Tin", (0.72, 0.72, 0.70), 1.0, 0.28)
    alu = material("Can", (0.80, 0.80, 0.80), 1.0, 0.22)
    sleeve = material("Sleeve", srgb((40, 60, 150)), 0.0, 0.35)
    white = material("Connector", srgb((236, 232, 214)), 0.0, 0.5)
    copper = material("Ribbon", srgb((226, 140, 60)), 0.2, 0.35)
    cone = material("Cone", srgb((46, 46, 48)), 0.0, 0.8)
    post = material("Post", srgb((150, 200, 60)), 0.0, 0.4)

    def ic(x, y, w, h, z=0.16):
        slab("Chip", x, y, x + w, y + h, BOARD_Z + z, z, chip, 0.012, 2)
        n = int(w // 11)
        for k in range(n):
            px = x + (k + .5) * w / n
            for a, b in ((y - 7, y + 1), (y + h - 1, y + h + 7)):
                slab("Pin", px - 2.4, a, px + 2.4, b, BOARD_Z + 0.05, 0.05, tin, 0)

    def can(x, y, r, h, col):
        X, Y, q = wx(x), wy(y, BOARD_Z), r / G.PPU
        lathe(scene, "Sleeve", X, Y, BOARD_Z, [(0, q, 0), (h * .93, q, 0), (h * .97, .94 * q, 0), (h * .97, .8 * q, 0)], col, seg=48)
        lathe(scene, "Can top", X, Y, BOARD_Z, [(h * .95, .86 * q, 0), (h * .985, .84 * q, 0), (h, .7 * q, 0), (h, .01, 0)], alu, seg=48)

    # the header's clear window: the parts worth looking at
    ic(600, 14, 118, 34)
    can(748, 32, 15, 0.52, sleeve); can(784, 32, 15, 0.52, sleeve)
    X, Y = wx(846), wy(31, BOARD_Z)                                                      # coin cell in its clip
    lathe(scene, "Coin", X, Y, BOARD_Z, [(0, .30, 0), (.14, .30, 0), (.17, .285, 0), (.17, .25, 0), (.155, .24, 0), (.155, .01, 0)], alu, seg=96)
    slab("Clip", 838, 2, 854, 62, BOARD_Z + 0.22, 0.03, tin, 0.006, 2)
    ic(896, 12, 74, 40)
    slab("Crystal", 992, 20, 1026, 34, BOARD_Z + 0.16, 0.14, alu, 0.05, 6)
    can(1050, 34, 11, 0.36, chip)
    # the rest: under the fields only shadows, but they show in every gap
    for x, y, w, h in ((90, 120, 150, 90), (330, 260, 120, 120), (640, 180, 96, 96), (1040, 150, 160, 60), (860, 430, 140, 100), (140, 470, 110, 60), (1120, 500, 90, 90), (520, 520, 70, 70)):
        ic(x, y, w, h)
    for _ in range(26):
        can(rnd.uniform(50, 1230), rnd.uniform(76, 610), rnd.uniform(9, 17), rnd.uniform(.25, .55), rnd.choice([sleeve, chip, sleeve]))
    slab("Shield", 420, 90, 560, 200, BOARD_Z + 0.2, 0.2, tin, 0.03, 3)
    slab("Ribbon", 754, 60, 772, 640, BOARD_Z + 0.36, 0.02, copper, 0)
    slab("Ribbon", 1000, 60, 1011, 640, BOARD_Z + 0.36, 0.02, copper, 0)
    slab("Socket", 744, 330, 782, 352, BOARD_Z + 0.40, 0.3, white, 0.01, 2)
    slab("Socket", 556, 236, 576, 330, BOARD_Z + 0.34, 0.3, white, 0.01, 2)
    X, Y = wx(300), wy(400, BOARD_Z)                                                     # speaker
    lathe(scene, "Speaker", X, Y, BOARD_Z, [(0, 1.5, 0), (.30, 1.5, 0), (.32, 1.45, 0), (.32, 1.32, 0), (.26, 1.22, 0), (.12, .5, 0), (.2, .4, 0), (.24, .2, 0), (.25, .01, 0)], cone)
    for x, y in ((18, 40), (18, 590), (G.W - 18, 40), (G.W - 18, 590), (18, 316), (G.W - 18, 316)):
        X, Y = wx(x), wy(y, BOARD_Z)
        lathe(scene, "Post", X, Y, BOARD_Z, [(0, .13, 0), (.70, .11, 0), (.70, .01, 0)], post, seg=40)


def render_page(page_name, state="rest"):
    scene = setup_scene()
    tint, hazy = srgb((198, 246, 60)), srgb(G.FROST)
    graphite = material("Knob graphite", srgb((30, 33, 30)), 0.0, 0.44, 0.0, 0.30)
    pale = material("Cap", srgb((226, 232, 212)), 0.0, 0.42, 0.0, 0.25)
    warm = material("Cap warm", srgb((240, 112, 26)), 0.0, 0.42, 0.0, 0.25)
    collar = material("Collar", (0.70, 0.71, 0.68), 1.0, 0.30)
    bezel = material("Bezel", (0.014, 0.017, 0.013), 0.0, 0.30, 0.3)
    slot = material("Slot", (0.002, 0.003, 0.002), 0.0, 0.8)
    glass = material("Readout glass", (0.005, 0.008, 0.004), 0.0, 0.45, 0.0, 0.10)

    def knob(px, py, R, KH, top, flutes):
        x, y, h = wx(px), wy(py, Z), KH
        lathe(scene, "Skirt", x, y, Z, [(0, .965 * R, 0), (.03 * h, R, 0), (.09 * h, R, 0), (.13 * h, .95 * R, 0), (.22 * h, .78 * R, 0), (.24 * h, .72 * R, 0)] if R < .5 else
              [(0, .98 * R, 0), (.03 * h, R, 0), (.12 * h, R, 0), (.16 * h, .96 * R, 0), (.2 * h, .9 * R, 0)], graphite)
        g = .735 if R < .5 else .92
        lathe(scene, "Grip", x, y, Z, [(.18 * h, g * R, 0), (.25 * h, g * R, 1), (.86 * h, (g - .03) * R, 1), (.90 * h, (g - .035) * R, 0)], graphite,
              flutes=flutes, depth=.045 if R < .5 else .022, seg=flutes * 9)
        c = g - .035
        lathe(scene, "Collar", x, y, Z, [(.89 * h, c * R, 0), (.95 * h, c * R, 0), (.995 * h, (c - .04) * R, 0), (h, (c - .09) * R, 0)], collar)
        lathe(scene, "Cap", x, y, Z, [(.99 * h, (c - .08) * R, 0), (1.030 * h, (c - .11) * R, 0), (1.028 * h, (c - .15) * R, 0), (1.014 * h, .30 * R, 0), (1.010 * h, .02 * R, 0)], top)

    def window(q, w=4, deep=0.06):
        x0, y0, x1, y1 = q
        slab("Well", x0 - 2, y0 - 2, x1 + 2, y1 + 2, Z + 0.004, 0.02, slot, 0)
        slab("Glass", x0, y0, x1, y1, Z + 0.012, 0.02, glass, 0)
        for a in ((x0 - w, y0 - w, x1 + w, y0), (x0 - w, y1, x1 + w, y1 + w), (x0 - w, y0 - w, x0, y1 + w), (x1, y0 - w, x1 + w, y1 + w)):
            slab("Rim", *a, Z + 0.75 * deep, deep, bezel, 0.014, 3)

    def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
        bpy.ops.object.light_add(type="AREA", location=loc)
        o = bpy.context.object
        o.name = name
        o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
        o.data.energy, o.data.color = power, color
        o.data.shape = "RECTANGLE"
        o.data.size, o.data.size_y = size, height

    under_the_shell(scene)
    bpy.ops.mesh.primitive_plane_add(size=1, location=(0, 0, Z))
    sheet = bpy.context.object
    sheet.dimensions = (13.4, 8.4, 0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    finish(sheet, "Shell", plastic("Lime shell", tint, hazy, 0.13, 0.80, page_name))
    side = plastic("Lime side", srgb((214, 248, 110)), hazy, 0.20)
    for a, b in ((-80, G.CHEEK - 4), (G.W - G.CHEEK + 4, G.W + 80)):
        slab("Side", a, -90, b, G.H + 140, Z + 0.36, 0.55, side, 0.10, 8)
        for k in range(15):                                          # vents, like the back of an old computer
            y = 84 + k * 33
            if abs(y - 316) > 34:
                slab("Vent", a + (88 if a < 0 else 8), y, b - (8 if a < 0 else 84), y + 11, Z + 0.385, 0.05, side, 0.02, 4)

    for i, cell, _ in G.cells(page_name):
        p = G.parts(cell)
        top = warm if G.is_bass(i) else pale
        if G.is_dial(cell):
            knob(*p["knob"], *G.DIAL, top, 72)
        else:
            knob(*p["knob"], *G.KNOB, top, 40)
        window(p["window"])

    if page_name == "MIDI":
        for _, q in G.STATUS:
            window(q)
    if page_name == "PLAY":
        window(G.SCREEN, 7, 0.10)
        glow = {"rest": None, "lit": (srgb((170, 246, 40)), 1.15), "bass": (srgb((255, 120, 20)), 1.25)}[state]

        def cap_mat(name, base, rough):
            m = material(name, srgb(base), 0.0, rough, 0.0, 0.25)
            if glow:
                b = m.node_tree.nodes["Principled BSDF"]
                b.inputs["Base Color"].default_value = (*glow[0], 1)
                b.inputs["Emission Color"].default_value = (*glow[0], 1)
                b.inputs["Emission Strength"].default_value = glow[1] * (0.62 if base[0] < 90 else 0.42)
            return m

        key_white = cap_mat("White key", (232, 238, 222), 0.38)
        key_black = cap_mat("Black key", (34, 38, 34), 0.34)
        button = cap_mat("Button", (226, 232, 212), 0.5)
        nt = button.node_tree                                        # the words are printed on the caps
        bsdf = nt.nodes["Principled BSDF"]
        word = image_node(nt, "caps.png", 0, 0, G.W, G.H, Z + G.BTN_DZ)
        for sock in ("Base Color", "Emission Color"):
            mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"
            mix.inputs["A"].default_value = bsdf.inputs[sock].default_value if glow or sock == "Base Color" else (0, 0, 0, 1)
            mix.inputs["B"].default_value = (*srgb(G.INK), 1)
            nt.links.new(word.outputs["Alpha"], mix.inputs["Factor"]); nt.links.new(mix.outputs["Result"], bsdf.inputs[sock])
        for _, (x0, y0, x1, y1), c, _ in G.buttons():
            slab("Button well", x0 - 2, y0 - 2, x1 + 2, y1 + 2, Z + 0.01, 0.02, slot, 0.008, 2)
            slab("Button", *c, Z + G.BTN_DZ, G.BTN_DZ + 0.02, button, 0.035, 6)
        x0, y0, x1, y1 = G.KEYS_BOX
        slab("Key bed", x0 - 4, y0 - 10, x1 + 4, y1 + 3, Z + 0.01, 0.02, slot, 0.008, 2)
        for black, q in G.keys():
            slab("Key", *q, Z + (G.BLACK_DZ if black else G.WHITE_DZ), 0.30 if black else 0.10, key_black if black else key_white, 0.022 if black else 0.014, 4)
        slab("Key rail", x0 - 6, y0 - 12, x1 + 6, y0 - 1, Z + 0.40, 0.4, bezel, 0.02, 3)

    area("Key softbox", (-8, 6, 15), 760, (1.0, 0.98, 0.94), 9, 6)
    area("Front fill", (2, -12, 9), 300, (1.0, 0.99, 0.97), 14, 4)
    area("Right edge", (12, 2, 7), 230, (0.92, 0.97, 1.0), 4, 8)
    area("Back strip", (0, 10, 7), 220, (1.0, 0.97, 0.92), 13, 1.2)
    for x in (-4.5, 0, 4.5):                                         # light inside the shell, so the board glows through
        area("Inside", (x, 0, Z - 0.03), 26, (0.95, 1.0, 0.85), 4.4, 6.2, aim=(x, 0, -5))
        bpy.context.object.visible_camera = False

    bpy.ops.object.camera_add(location=(0, -ST * 40, CT * 40), rotation=(T, 0, 0))
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = G.W / G.PPU
    cam.data.clip_end = 500
    scene.camera = cam
    scene.cycles.transparent_max_bounces = 16

    def at(R, KH):
        return dict(dy=round(-KH * 1.0 * ST * G.PPU, 2), rx=round(R * G.PPU, 2), ry=round(R * CT * G.PPU, 2))
    (OUT / "pointer.json").write_text(json.dumps(dict(knob=at(G.KNOB[0] * G.CAP, G.KNOB[1]), dial=at(G.DIAL[0] * 0.76, G.DIAL[1])), indent=1) + "\n")
    name = G.plate(page_name, "draft" if DRAFT else "plate")
    if state != "rest":
        name = name.replace(".png", "_%s.png" % state)
    scene.render.filepath = str(OUT / name)
    bpy.ops.render.render(write_still=True)


for pname in PAGES_TO_RENDER:
    for st in STATES if pname == "PLAY" else ["rest"]:
        print("Rendering:", pname, st, flush=True)
        render_page(pname, st)
