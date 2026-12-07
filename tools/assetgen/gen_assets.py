#!/usr/bin/env python3
"""Procedural pixel-art asset generator for Helicopter3D Remaster.

Deterministic (fixed seed), palette-locked (32 colors), no third-party art.
Usage: python3 tools/gen_assets.py [output_dir]   (default: assets)
Requires: Pillow, numpy.
"""
import json
import math
import os
import sys
import unicodedata

import numpy as np
from PIL import Image, ImageDraw

ROOT = sys.argv[1] if len(sys.argv) > 1 else "assets"
rng = np.random.default_rng(1337)

# --------------------------------------------------------------------------
# Palette (32 colors). Everything below draws ONLY with these names.
# --------------------------------------------------------------------------
PAL = {
    "black": "#0f1220", "night": "#1f2233", "slate": "#353a4d", "steel": "#55596e",
    "ash": "#8a8ea3", "mist": "#c9ccd8", "white": "#f4f4f0",
    "g0": "#17331f", "g1": "#25512b", "g2": "#3b7a35", "g3": "#66a83f", "g4": "#a3d15a",
    "b0": "#2b1a14", "b1": "#4e2f20", "b2": "#7a4b2c", "b3": "#a8743f", "b4": "#d1a35e",
    "sand": "#e6cf8a", "cream": "#f2e6b8",
    "r0": "#7a1f1f", "r1": "#b32e2e", "r2": "#e65a2e", "r3": "#f59a3a",
    "yellow": "#ffd84a",
    "w0": "#14305c", "w1": "#1f5a9e", "w2": "#3f8fd1", "w3": "#8fd0f0",
    "teal": "#2e8f7a", "purple": "#5b3f7a", "salmon": "#ffb4a0", "olive": "#6b6b2e",
}


def _hex(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


RGB = {k: _hex(v) for k, v in PAL.items()}


def C(name, a=255):
    return RGB[name] + (a,)


def mk(w, h):
    return Image.new("RGBA", (w, h), (0, 0, 0, 0))


def save(img, rel):
    p = os.path.join(ROOT, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    img.save(p)


def jsave(obj, rel):
    p = os.path.join(ROOT, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=2, ensure_ascii=False)


def outline_inplace(im, color="black"):
    a = np.array(im)
    op = a[..., 3] > 0
    n = np.zeros_like(op)
    n[1:, :] |= op[:-1, :]
    n[:-1, :] |= op[1:, :]
    n[:, 1:] |= op[:, :-1]
    n[:, :-1] |= op[:, 1:]
    m = n & ~op
    a[m] = C(color)
    return Image.fromarray(a, "RGBA").copy()


# --------------------------------------------------------------------------
# Tileable noise + dithering
# --------------------------------------------------------------------------
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0


def pnoise(size, cell, octaves=2):
    ys, xs = np.mgrid[0:size, 0:size].astype(float)
    out = np.zeros((size, size))
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        c = max(1, cell >> o)
        n = size // c
        g = rng.random((n, n))
        fy, fx = ys / c, xs / c
        y0 = np.floor(fy).astype(int) % n
        x0 = np.floor(fx).astype(int) % n
        y1, x1 = (y0 + 1) % n, (x0 + 1) % n
        ty, tx = fy - np.floor(fy), fx - np.floor(fx)
        ty, tx = ty * ty * (3 - 2 * ty), tx * tx * (3 - 2 * tx)
        v = (g[y0, x0] * (1 - tx) + g[y0, x1] * tx) * (1 - ty) + (g[y1, x0] * (1 - tx) + g[y1, x1] * tx) * ty
        out += v * amp
        tot += amp
        amp *= 0.5
    out /= tot
    return (out - out.min()) / (out.max() - out.min() + 1e-9)


def ramp_img(v, ramp, dither=True):
    h, w = v.shape
    n = len(ramp)
    t = np.clip(v, 0, 1) * (n - 1)
    base = np.floor(t)
    frac = t - base
    thr = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w] if dither else 0.5
    idx = np.clip(base + (frac > thr), 0, n - 1).astype(int)
    cols = np.array([RGB[r] for r in ramp], dtype=np.uint8)
    arr = np.zeros((h, w, 4), np.uint8)
    arr[..., :3] = cols[idx]
    arr[..., 3] = 255
    return Image.fromarray(arr, "RGBA").copy()


def contrast(v, k):
    return np.clip((v - 0.5) * k + 0.5, 0, 1)


def speckle(img, color, count, vertical=False, horizontal=False):
    w, h = img.size
    px = img.load()
    for _ in range(count):
        x, y = int(rng.integers(0, w)), int(rng.integers(0, h))
        px[x, y] = C(color)
        if vertical:
            px[x, (y - 1) % h] = C(color)
        if horizontal:
            px[(x + 1) % w, y] = C(color)


def cracks(img, color, n, length):
    w, h = img.size
    px = img.load()
    for _ in range(n):
        x, y = int(rng.integers(0, w)), int(rng.integers(0, h))
        dx, dy = int(rng.choice([-1, 0, 1])), int(rng.choice([-1, 0, 1]))
        for _ in range(length):
            px[x % w, y % h] = C(color)
            if rng.random() < 0.3:
                dx, dy = int(rng.choice([-1, 0, 1])), int(rng.choice([-1, 0, 1]))
            if dx == 0 and dy == 0:
                dx = 1
            x += dx
            y += dy


def terrain(ramp, cell=8, octaves=2, k=1.0, dither=True):
    return ramp_img(contrast(pnoise(32, cell, octaves), k), ramp, dither)


# --------------------------------------------------------------------------
# WORLD ATLAS (32x32 tiles, 8 columns x 4 rows = 256x128)
# --------------------------------------------------------------------------
def t_grass_a():
    t = terrain(["g1", "g2", "g3"], 8, 2, 1.1)
    speckle(t, "g4", 14, vertical=True)
    speckle(t, "g0", 10)
    return t


def t_grass_b():
    t = terrain(["g2", "olive", "b4"], 8, 2, 1.0)
    speckle(t, "sand", 10, vertical=True)
    speckle(t, "g1", 8)
    return t


def t_forest_floor():
    t = terrain(["g0", "g1", "b1"], 8, 3, 1.2)
    speckle(t, "b2", 8)
    speckle(t, "g2", 8)
    return t


def t_dirt():
    t = terrain(["b1", "b2", "b3"], 8, 3, 1.1)
    speckle(t, "b4", 10)
    speckle(t, "b0", 10)
    return t


def t_sand():
    t = terrain(["b4", "sand", "cream"], 8, 2, 0.9)
    speckle(t, "b3", 12)
    return t


def t_dunes():
    n = pnoise(32, 8, 2)
    ys, xs = np.mgrid[0:32, 0:32]
    r = (np.sin(2 * np.pi * (xs / 32.0 * 4 + n * 0.8)) + 1) / 2
    t = ramp_img(0.65 * r + 0.35 * n, ["b3", "b4", "sand", "cream"])
    return t


def t_rock():
    t = terrain(["slate", "steel", "ash"], 8, 3, 1.2)
    cracks(t, "night", 3, 9)
    speckle(t, "mist", 6)
    return t


def t_rock_dark():
    t = terrain(["black", "night", "slate"], 8, 3, 1.2)
    cracks(t, "black", 3, 8)
    return t


def t_snow():
    t = terrain(["mist", "white", "white"], 8, 2, 0.8)
    speckle(t, "w3", 8)
    return t


def t_ice():
    t = terrain(["w3", "mist", "white"], 8, 2, 1.0)
    cracks(t, "w2", 3, 8)
    return t


def _water(ramp, hi):
    n = pnoise(32, 8, 2)
    ys, xs = np.mgrid[0:32, 0:32]
    r = (np.sin(2 * np.pi * (ys / 32.0 * 4 + n * 0.7)) + 1) / 2
    t = ramp_img(0.55 * r + 0.45 * n, ramp)
    speckle(t, hi, 10, horizontal=True)
    return t


def t_water():
    return _water(["w1", "w2", "w3"], "white")


def t_water_deep():
    return _water(["w0", "w1", "w2"], "w3")


def t_mud():
    t = terrain(["b0", "b1", "b2"], 8, 3, 1.1)
    speckle(t, "b3", 6)
    return t


def t_charred():
    t = terrain(["black", "night", "b0"], 8, 3, 1.2)
    speckle(t, "r0", 5)
    return t


def t_concrete():
    t = terrain(["steel", "ash", "mist"], 4, 2, 0.6)
    speckle(t, "slate", 14)
    px = t.load()
    for i in range(32):
        px[i, 0] = C("slate")
        px[0, i] = C("slate")
    return t


def t_asphalt():
    t = terrain(["black", "night", "slate"], 4, 2, 0.7)
    speckle(t, "steel", 14)
    return t


def t_road_line():
    t = t_asphalt()
    px = t.load()
    for y in range(32):
        if (y // 8) % 2 == 0:
            for x in (15, 16):
                px[x, y] = C("yellow")
    return t


def t_helipad():
    t = t_asphalt()
    d = ImageDraw.Draw(t)
    d.ellipse((2, 2, 29, 29), outline=C("white"), width=2)
    d.rectangle((10, 9, 12, 22), fill=C("white"))
    d.rectangle((19, 9, 21, 22), fill=C("white"))
    d.rectangle((10, 14, 21, 16), fill=C("white"))
    for x, y in ((0, 0), (31, 0), (0, 31), (31, 31)):
        d.rectangle((x - 2, y - 2, x + 2, y + 2), fill=C("yellow"))
    return t


def t_hazard():
    t = mk(32, 32)
    px = t.load()
    for y in range(32):
        for x in range(32):
            px[x, y] = C("yellow") if ((x + y) // 4) % 2 == 0 else C("black")
    return t


def t_brick():
    t = mk(32, 32)
    px = t.load()
    cols = ["r1", "b2", "r0", "b3"]
    for row in range(4):
        off = 0 if row % 2 == 0 else 8
        for bx in range(-1, 3):
            c = cols[int(rng.integers(0, 4))]
            x0 = bx * 16 + off
            for y in range(row * 8 + 1, row * 8 + 8):
                for x in range(x0 + 1, x0 + 16):
                    px[x % 32, y] = C(c)
            for x in range(x0 + 1, x0 + 16):
                px[x % 32, row * 8 + 1] = C("r2" if c in ("r1", "r0") else "b4")
        for x in range(32):
            px[x, row * 8] = C("ash")
        for bx in range(-1, 3):
            xx = (bx * 16 + off) % 32
            for y in range(row * 8, row * 8 + 8):
                px[xx, y] = C("ash")
    return t


def t_wood():
    t = mk(32, 32)
    px = t.load()
    for p in range(4):
        base = ["b2", "b3", "b2", "b1"][p]
        for y in range(32):
            for x in range(p * 8, p * 8 + 8):
                px[x, y] = C(base)
        for _ in range(5):
            gx = p * 8 + int(rng.integers(1, 7))
            gy = int(rng.integers(0, 32))
            for k in range(int(rng.integers(3, 8))):
                px[gx, (gy + k) % 32] = C("b1" if base != "b1" else "b0")
        for y in range(32):
            px[p * 8, y] = C("b0")
    return t


def t_metal_plate():
    t = terrain(["slate", "steel", "ash"], 4, 2, 0.6)
    d = ImageDraw.Draw(t)
    d.rectangle((0, 0, 31, 31), outline=C("night"))
    d.rectangle((1, 1, 30, 30), outline=C("ash"))
    for x, y in ((3, 3), (28, 3), (3, 28), (28, 28)):
        d.point((x, y), fill=C("night"))
        d.point((x - 1, y - 1), fill=C("mist"))
    return t


def t_metal_rust():
    t = terrain(["b1", "b2", "r2"], 8, 3, 1.5)
    speckle(t, "steel", 8)
    speckle(t, "b0", 10)
    return t


def t_roof():
    t = mk(32, 32)
    px = t.load()
    for row in range(4):
        for y in range(8):
            for x in range(32):
                c = "r1" if y < 6 else "r0"
                if y == 0:
                    c = "r2"
                if ((x + (row % 2) * 4) % 8) == 0:
                    c = "r0"
                px[x, row * 8 + y] = C(c)
    return t


def t_leaves():
    t = terrain(["g0", "g1", "g2", "g3"], 4, 2, 1.2)
    speckle(t, "g4", 12)
    return t


def t_bark():
    col = rng.random(8)
    xs = np.arange(32)
    n1 = np.array([col[(x // 4) % 8] * (1 - (x % 4) / 4) + col[((x // 4) + 1) % 8] * ((x % 4) / 4) for x in xs])
    n2 = pnoise(32, 8, 2)
    v = np.tile(n1, (32, 1)) * 0.7 + n2 * 0.3
    v = (v - v.min()) / (v.max() - v.min() + 1e-9)
    return ramp_img(v, ["b0", "b1", "b2"])


def t_crate():
    t = t_wood()
    d = ImageDraw.Draw(t)
    d.rectangle((0, 0, 31, 31), outline=C("b0"), width=2)
    d.line((0, 0, 31, 31), fill=C("b1"), width=2)
    d.line((0, 31, 31, 0), fill=C("b1"), width=2)
    return t


def t_flowers():
    t = t_grass_a()
    for c in ("white", "yellow", "salmon", "r1"):
        speckle(t, c, 3)
    return t


WORLD_TILES = [
    ("grass_a", t_grass_a), ("grass_b", t_grass_b), ("forest_floor", t_forest_floor), ("dirt", t_dirt),
    ("sand", t_sand), ("dunes", t_dunes), ("rock", t_rock), ("rock_dark", t_rock_dark),
    ("snow", t_snow), ("ice", t_ice), ("water", t_water), ("water_deep", t_water_deep),
    ("mud", t_mud), ("charred", t_charred), ("concrete", t_concrete), ("asphalt", t_asphalt),
    ("road_line", t_road_line), ("grass_flowers", t_flowers), ("helipad", t_helipad), ("hazard", t_hazard),
    ("brick", t_brick), ("wood", t_wood), ("metal_plate", t_metal_plate), ("metal_rust", t_metal_rust),
    ("roof", t_roof), ("leaves", t_leaves), ("bark", t_bark), ("crate", t_crate),
]

TERRAIN_MATERIALS = [
    "grass_a", "grass_b", "forest_floor", "dirt", "sand", "dunes", "rock", "rock_dark", "snow",
    "ice", "water", "water_deep", "mud", "charred", "concrete", "asphalt", "road_line", "grass_flowers",
]
NON_TILEABLE = {"helipad", "crate", "hazard"}


def build_atlas(tiles, cols, tile=32):
    rows = (len(tiles) + cols - 1) // cols
    im = mk(cols * tile, rows * tile)
    meta = {}
    for i, (name, t) in enumerate(tiles):
        c, r = i % cols, i // cols
        im.paste(t, (c * tile, r * tile))
        meta[name] = {"col": c, "row": r, "x": c * tile, "y": r * tile, "w": tile, "h": tile}
    return im, meta


def gen_world():
    tiles = [(n, f()) for n, f in WORLD_TILES]
    im, meta = build_atlas(tiles, 8)
    for n in meta:
        meta[n]["tileable"] = n not in NON_TILEABLE
    save(im, "textures/world_atlas.png")
    jsave({"tile_size": 32, "columns": 8, "size": list(im.size), "tiles": meta,
           "terrain_materials": {str(i): n for i, n in enumerate(TERRAIN_MATERIALS)}},
          "textures/world_atlas.json")
    return im


# --------------------------------------------------------------------------
# VEHICLE ATLAS (4x4 tiles of 32 = 128x128): helicopter skins + parts + enemies
# --------------------------------------------------------------------------
def camo(ramp, cell=8, spk=None):
    t = ramp_img(contrast(pnoise(32, cell, 2), 1.3), ramp, dither=False)
    if spk:
        speckle(t, spk, 8)
    return t


def v_rescue():
    t = ramp_img(pnoise(32, 8, 2) * 0.6, ["white", "mist"], dither=True)
    d = ImageDraw.Draw(t)
    d.rectangle((0, 11, 31, 20), fill=C("r1"))
    d.line((0, 11, 31, 11), fill=C("r2"))
    d.line((0, 20, 31, 20), fill=C("r0"))
    return t


def v_glass():
    ys = np.tile(np.linspace(0, 1, 32)[:, None], (1, 32))
    t = ramp_img(ys, ["w3", "w2", "w1", "w0"])
    px = t.load()
    for y in range(32):
        for x in range(32):
            if 8 <= (x + y) % 32 <= 10 and y < 24:
                px[x, y] = C("white")
            elif 13 <= (x + y) % 32 <= 14 and y < 24:
                px[x, y] = C("w3")
    return t


def v_rotor():
    t = ramp_img(pnoise(32, 8, 2) * 0.5, ["night", "slate"])
    d = ImageDraw.Draw(t)
    d.rectangle((0, 0, 3, 31), fill=C("steel"))
    d.rectangle((26, 0, 31, 31), fill=C("yellow"))
    d.line((26, 0, 26, 31), fill=C("black"))
    return t


def _radial(inner, ramp, size=32):
    ys, xs = np.mgrid[0:size, 0:size]
    d = np.hypot(xs - (size - 1) / 2, ys - (size - 1) / 2) / (size / 2)
    return ramp_img(1 - np.clip(d, 0, 1), ramp)


VEHICLE_TILES = [
    ("skin_green", lambda: camo(["g1", "g2", "g0", "olive"], 8, "g3")),
    ("skin_desert", lambda: camo(["b3", "b4", "sand", "b2"], 8, "cream")),
    ("skin_urban", lambda: camo(["steel", "slate", "ash", "night"], 8, "mist")),
    ("skin_rescue", v_rescue),
    ("skin_blackops", lambda: ramp_img(pnoise(32, 8, 2) * 0.7, ["black", "night", "slate"])),
    ("glass", v_glass),
    ("metal_dark", lambda: terrain(["night", "slate", "steel"], 4, 2, 0.7)),
    ("metal_light", lambda: terrain(["steel", "ash", "mist"], 4, 2, 0.7)),
    ("rotor_blade", v_rotor),
    ("rubber", lambda: ramp_img(pnoise(32, 4, 2), ["black", "night"])),
    ("light_red", lambda: _radial(0, ["r0", "r1", "r2", "r3", "yellow"])),
    ("light_green", lambda: _radial(0, ["g1", "g2", "g3", "g4", "white"])),
    ("light_white", lambda: _radial(0, ["ash", "mist", "white", "white"])),
    ("enemy_olive", lambda: camo(["olive", "g1", "g0", "g2"], 8, "g3")),
    ("enemy_sand", lambda: camo(["b3", "b2", "b4", "olive"], 8, "sand")),
    ("enemy_dark", lambda: terrain(["black", "night", "r0"], 8, 2, 1.2)),
]


def gen_vehicle():
    tiles = [(n, f()) for n, f in VEHICLE_TILES]
    im, meta = build_atlas(tiles, 4)
    save(im, "textures/vehicle_atlas.png")
    jsave({"tile_size": 32, "columns": 4, "size": list(im.size), "tiles": meta,
           "heli_skins": ["skin_green", "skin_desert", "skin_urban", "skin_rescue", "skin_blackops"],
           "note": "Map each primitive group of the helicopter model to one tile (box-mapped UVs). "
                   "Skins swap only the body tile."},
          "textures/vehicle_atlas.json")
    return im


# --------------------------------------------------------------------------
# Sprite sheet packer
# --------------------------------------------------------------------------
class Sheet:
    def __init__(self, width):
        self.w = width
        self.items = []
        self.anims = {}

    def add(self, name, img):
        assert img.width + 2 <= self.w, f"{name} ({img.width}px) does not fit sheet width {self.w}"
        self.items.append((name, img))

    def add_anim(self, name, frames):
        names = []
        for i, f in enumerate(frames):
            n = f"{name}_{i}"
            self.add(n, f)
            names.append(n)
        self.anims[name] = names

    def pack(self, pad=1):
        x = y = pad
        rowh = 0
        meta, place = {}, []
        for name, img in self.items:
            w, h = img.size
            if x + w + pad > self.w:
                x = pad
                y += rowh + pad
                rowh = 0
            place.append((img, x, y))
            meta[name] = {"x": x, "y": y, "w": w, "h": h}
            x += w + pad
            rowh = max(rowh, h)
        sheet = mk(self.w, y + rowh + pad)
        for img, px_, py_ in place:
            sheet.paste(img, (px_, py_))
        anims = {k: [meta[n] for n in v] for k, v in self.anims.items()}
        return sheet, meta, anims


# --------------------------------------------------------------------------
# Bitmap font: 5x7 glyphs in 6x10 cells. ASCII 32-127 then Latin-1 160-255.
# Lowercase maps to uppercase (retro all-caps look). Accents drawn above.
# --------------------------------------------------------------------------
FONT_SRC = """
A 0E 11 11 1F 11 11 11
B 1E 11 11 1E 11 11 1E
C 0E 11 10 10 10 11 0E
D 1E 11 11 11 11 11 1E
E 1F 10 10 1E 10 10 1F
F 1F 10 10 1E 10 10 10
G 0E 11 10 17 11 11 0F
H 11 11 11 1F 11 11 11
I 0E 04 04 04 04 04 0E
J 07 02 02 02 02 12 0C
K 11 12 14 18 14 12 11
L 10 10 10 10 10 10 1F
M 11 1B 15 15 11 11 11
N 11 11 19 15 13 11 11
O 0E 11 11 11 11 11 0E
P 1E 11 11 1E 10 10 10
Q 0E 11 11 11 15 12 0D
R 1E 11 11 1E 14 12 11
S 0F 10 10 0E 01 01 1E
T 1F 04 04 04 04 04 04
U 11 11 11 11 11 11 0E
V 11 11 11 11 11 0A 04
W 11 11 11 15 15 15 0A
X 11 11 0A 04 0A 11 11
Y 11 11 0A 04 04 04 04
Z 1F 01 02 04 08 10 1F
0 0E 11 13 15 19 11 0E
1 04 0C 04 04 04 04 0E
2 0E 11 01 02 04 08 1F
3 1F 02 04 02 01 11 0E
4 02 06 0A 12 1F 02 02
5 1F 10 1E 01 01 11 0E
6 06 08 10 1E 11 11 0E
7 1F 01 02 04 08 08 08
8 0E 11 11 0E 11 11 0E
9 0E 11 11 0F 01 02 0C
! 04 04 04 04 04 00 04
" 0A 0A 0A 00 00 00 00
# 0A 0A 1F 0A 1F 0A 0A
% 18 19 02 04 08 13 03
' 04 04 08 00 00 00 00
( 02 04 08 08 08 04 02
) 08 04 02 02 02 04 08
* 00 04 15 0E 15 04 00
+ 00 04 04 1F 04 04 00
, 00 00 00 00 0C 04 08
- 00 00 00 1F 00 00 00
. 00 00 00 00 00 0C 0C
/ 01 01 02 04 08 10 10
: 00 0C 0C 00 0C 0C 00
; 00 0C 0C 00 0C 04 08
< 02 04 08 10 08 04 02
= 00 00 1F 00 1F 00 00
> 08 04 02 01 02 04 08
? 0E 11 01 02 04 00 04
[ 0E 08 08 08 08 08 0E
] 0E 02 02 02 02 02 0E
_ 00 00 00 00 00 00 1F
"""
GLYPHS = {}
for _ln in FONT_SRC.strip().splitlines():
    GLYPHS[_ln[0]] = [int(v, 16) for v in _ln[2:].split()]

ACCENTS = {
    "\u0300": [(1, 0), (2, 1)],
    "\u0301": [(3, 0), (2, 1)],
    "\u0302": [(2, 0), (1, 1), (3, 1)],
    "\u0303": [(1, 0), (3, 0), (0, 1), (2, 1), (4, 1)],
    "\u0308": [(1, 0), (3, 0)],
    "\u0327": [(2, 9)],
}
CELL_W, CELL_H, FONT_COLS = 6, 10, 16


def glyph_cell(ch, color="white"):
    im = mk(CELL_W, CELL_H)
    px = im.load()
    base, marks = ch, []
    if ord(ch) >= 0xA0:
        d = unicodedata.normalize("NFD", ch)
        base, marks = d[0], list(d[1:])
    rows = GLYPHS.get(base.upper())
    if rows is None:
        return im
    for ry, bits in enumerate(rows):
        for rx in range(5):
            if bits & (0x10 >> rx):
                px[rx, 2 + ry] = C(color)
    for m in marks:
        for (ax, ay) in ACCENTS.get(m, []):
            px[ax, ay] = C(color)
    return im


def gen_font():
    im = mk(CELL_W * FONT_COLS, CELL_H * 12)
    for cp in range(32, 128):
        i = cp - 32
        im.paste(glyph_cell(chr(cp)), ((i % FONT_COLS) * CELL_W, (i // FONT_COLS) * CELL_H))
    for cp in range(160, 256):
        i = (cp - 160) + 96
        im.paste(glyph_cell(chr(cp)), ((i % FONT_COLS) * CELL_W, (i // FONT_COLS) * CELL_H))
    save(im, "fonts/font.png")
    jsave({"cell_w": CELL_W, "cell_h": CELL_H, "columns": FONT_COLS, "rows": 12, "advance": 6,
           "line_height": 10, "baseline": 8,
           "index": "ascii 32..127 -> cell = cp-32; latin1 160..255 -> cell = (cp-160)+96",
           "note": "White glyphs on transparent: tint in shader. Lowercase renders as uppercase."},
          "fonts/font.json")
    return im


def text_pixels(text):
    out = []
    for i, ch in enumerate(text):
        rows = GLYPHS.get(ch.upper())
        if not rows:
            continue
        for ry, bits in enumerate(rows):
            for rx in range(5):
                if bits & (0x10 >> rx):
                    out.append((i * 6 + rx, ry))
    return out


# --------------------------------------------------------------------------
# HUD
# --------------------------------------------------------------------------
def crosshair(color, size=17, gap=3):
    im = mk(size, size)
    d = ImageDraw.Draw(im)
    c = size // 2
    for seg in [(2, c, c - gap - 1, c), (c + gap + 1, c, size - 3, c), (c, 2, c, c - gap - 1), (c, c + gap + 1, c, size - 3)]:
        d.line(seg, fill=C(color))
    d.point((c, c), fill=C(color))
    return outline_inplace(im)


def reticle(color, size, inset, arm):
    im = mk(size, size)
    d = ImageDraw.Draw(im)
    a, b = inset, size - 1 - inset
    for (x, y, sx, sy) in [(a, a, 1, 1), (b, a, -1, 1), (a, b, 1, -1), (b, b, -1, -1)]:
        d.line((x, y, x + sx * arm, y), fill=C(color))
        d.line((x, y, x, y + sy * arm), fill=C(color))
    return outline_inplace(im)


def lock_locked(size=32):
    im = reticle("r2", size, 6, 5)
    d = ImageDraw.Draw(im)
    c = size // 2
    d.polygon([(c, c - 3), (c + 3, c), (c, c + 3), (c - 3, c)], outline=C("r2"))
    return im


def bar_frame(w=66, h=10):
    im = mk(w, h)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), fill=C("black"))
    d.rectangle((1, 1, w - 2, h - 2), fill=C("night"))
    d.line((1, 1, w - 2, 1), fill=C("slate"))
    return im


def bar_fill(rows, w=64):
    im = mk(w, len(rows))
    d = ImageDraw.Draw(im)
    for y, c in enumerate(rows):
        d.line((0, y, w - 1, y), fill=C(c))
    return im


def icon_fuel():
    im = mk(12, 14)
    d = ImageDraw.Draw(im)
    d.polygon([(6, 1), (2, 7), (10, 7)], fill=C("yellow"))
    d.ellipse((1, 5, 10, 12), fill=C("yellow"))
    d.ellipse((2, 6, 5, 9), fill=C("cream"))
    d.line((8, 8, 8, 10), fill=C("r3"))
    return outline_inplace(im)


def icon_ammo():
    im = mk(12, 14)
    d = ImageDraw.Draw(im)
    for x in (1, 5, 9):
        d.rectangle((x, 5, x + 1, 12), fill=C("b4"))
        d.rectangle((x, 2, x + 1, 4), fill=C("yellow"))
        d.point((x, 6), fill=C("cream"))
    return outline_inplace(im)


def icon_missile():
    im = mk(18, 11)
    d = ImageDraw.Draw(im)
    d.rectangle((4, 4, 12, 6), fill=C("mist"))
    d.line((4, 6, 12, 6), fill=C("ash"))
    d.polygon([(13, 3), (16, 5), (13, 7)], fill=C("r1"))
    d.polygon([(4, 1), (7, 4), (4, 4)], fill=C("ash"))
    d.polygon([(4, 9), (7, 6), (4, 6)], fill=C("ash"))
    d.rectangle((1, 4, 3, 6), fill=C("r3"))
    return outline_inplace(im)


def icon_heart():
    rows = [".XX...XX.", "XXXX.XXXX", "XXXXXXXXX", "XXXXXXXXX", ".XXXXXXX.", "..XXXXX..", "...XXX...", "....X...."]
    im = mk(11, 10)
    px = im.load()
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch == "X":
                px[x + 1, y + 1] = C("r1" if (x + y) % 5 else "r2")
    px[2, 2] = C("salmon")
    return outline_inplace(im)


def icon_star():
    im = mk(13, 13)
    d = ImageDraw.Draw(im)
    pts = []
    for i in range(10):
        r = 5.5 if i % 2 == 0 else 2.4
        a = -math.pi / 2 + i * math.pi / 5
        pts.append((6 + r * math.cos(a), 6.5 + r * math.sin(a)))
    d.polygon(pts, fill=C("yellow"))
    d.point((5, 4), fill=C("cream"))
    return outline_inplace(im)


def icon_medal(main, light, dark):
    im = mk(16, 18)
    d = ImageDraw.Draw(im)
    d.polygon([(4, 1), (8, 7), (6, 8), (2, 1)], fill=C("r1"))
    d.polygon([(11, 1), (7, 7), (9, 8), (13, 1)], fill=C("w1"))
    d.ellipse((2, 6, 13, 17), fill=C(dark))
    d.ellipse((2, 6, 13, 16), fill=C(main))
    d.ellipse((5, 9, 10, 13), outline=C(light))
    d.point((4, 8), fill=C(light))
    return outline_inplace(im)


def icon_target():
    im = mk(14, 14)
    d = ImageDraw.Draw(im)
    d.ellipse((1, 1, 12, 12), fill=C("white"))
    d.ellipse((2, 2, 11, 11), fill=C("r1"))
    d.ellipse((4, 4, 9, 9), fill=C("white"))
    d.ellipse((5, 5, 8, 8), fill=C("r1"))
    return outline_inplace(im)


def icon_pad():
    im = mk(14, 14)
    d = ImageDraw.Draw(im)
    d.rectangle((1, 1, 12, 12), fill=C("w1"))
    d.rectangle((1, 1, 12, 2), fill=C("w2"))
    d.rectangle((4, 3, 5, 10), fill=C("white"))
    d.rectangle((8, 3, 9, 10), fill=C("white"))
    d.rectangle((4, 6, 9, 7), fill=C("white"))
    return outline_inplace(im)


def icon_enemy():
    im = mk(14, 14)
    d = ImageDraw.Draw(im)
    d.polygon([(7, 1), (12, 7), (7, 12), (2, 7)], fill=C("r1"))
    d.polygon([(7, 1), (12, 7), (7, 7)], fill=C("r2"))
    d.rectangle((6, 4, 7, 8), fill=C("white"))
    d.point((6, 10), fill=C("white"))
    return outline_inplace(im)


def objective_arrow(color="yellow"):
    im = mk(18, 18)
    d = ImageDraw.Draw(im)
    d.polygon([(9, 2), (15, 14), (9, 11), (3, 14)], fill=C(color))
    d.polygon([(9, 2), (9, 11), (3, 14)], fill=C("cream" if color == "yellow" else "salmon"))
    return outline_inplace(im)


def radar_frame(size=64):
    im = mk(size, size)
    d = ImageDraw.Draw(im)
    d.ellipse((0, 0, size - 1, size - 1), fill=C("night", 150))
    d.ellipse((size // 4, size // 4, size - 1 - size // 4, size - 1 - size // 4), outline=C("steel", 200))
    d.line((size // 2, 2, size // 2, size - 3), fill=C("steel", 160))
    d.line((2, size // 2, size - 3, size // 2), fill=C("steel", 160))
    d.ellipse((0, 0, size - 1, size - 1), outline=C("ash"), width=2)
    d.rectangle((size // 2 - 1, 0, size // 2, 1), fill=C("r3"))
    return im


def blip(color, n=3):
    im = mk(n, n)
    ImageDraw.Draw(im).rectangle((0, 0, n - 1, n - 1), fill=C(color))
    return im


def blip_player():
    im = mk(7, 7)
    d = ImageDraw.Draw(im)
    d.polygon([(3, 0), (6, 6), (3, 4), (0, 6)], fill=C("white"))
    return im


def compass_strip():
    w, h = 360, 14
    im = mk(w, h)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), fill=C("night", 150))
    px = im.load()
    for deg in range(0, 360, 5):
        ln = 6 if deg % 45 == 0 else 4 if deg % 15 == 0 else 2
        for y in range(h - ln, h):
            px[deg, y] = C("mist")
    for deg, lab, col in ((0, "N", "r3"), (90, "E", "white"), (180, "S", "white"), (270, "W", "white")):
        pts = text_pixels(lab)
        for (tx, ty) in pts:
            px[(deg - 2 + tx) % w, 1 + ty] = C(col)
    for deg, lab in ((45, "NE"), (135, "SE"), (225, "SW"), (315, "NW")):
        pts = text_pixels(lab)
        for (tx, ty) in pts:
            px[(deg - 5 + tx) % w, 1 + ty] = C("ash")
    return im


def panel_9slice(size=24):
    im = mk(size, size)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, size - 1, size - 1), fill=C("black"))
    d.rectangle((1, 1, size - 2, size - 2), fill=C("night"))
    d.rectangle((2, 2, size - 3, size - 3), outline=C("slate"))
    for p in ((0, 0), (size - 1, 0), (0, size - 1), (size - 1, size - 1)):
        im.putpixel(p, (0, 0, 0, 0))
    return im


def button(face, hi, lo, w=24, h=16):
    im = mk(w, h)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), fill=C("black"))
    d.rectangle((1, 1, w - 2, h - 2), fill=C(face))
    d.line((1, 1, w - 2, 1), fill=C(hi))
    d.line((1, h - 2, w - 2, h - 2), fill=C(lo))
    for p in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        im.putpixel(p, (0, 0, 0, 0))
    return im


def gen_hud():
    s = Sheet(256)
    s.add("crosshair", crosshair("white"))
    s.add("crosshair_hit", crosshair("r2"))
    s.add("lock_searching", reticle("yellow", 34, 2, 7))
    s.add("lock_locked", lock_locked(34))
    s.add("bar_frame", bar_frame())
    s.add("bar_fill_fuel", bar_fill(["cream", "yellow", "yellow", "r3", "r3", "b3"]))
    s.add("bar_fill_health", bar_fill(["g4", "g3", "g3", "g2", "g2", "g1"]))
    s.add("bar_fill_danger", bar_fill(["r3", "r2", "r2", "r1", "r1", "r0"]))
    s.add("bar_fill_ammo", bar_fill(["white", "mist", "mist", "ash", "ash", "steel"]))
    for n, f in (("icon_fuel", icon_fuel), ("icon_ammo", icon_ammo), ("icon_missile", icon_missile),
                 ("icon_health", icon_heart), ("icon_star", icon_star), ("icon_target", icon_target),
                 ("icon_pad", icon_pad), ("icon_enemy", icon_enemy)):
        s.add(n, f())
    s.add("medal_bronze", icon_medal("b3", "b4", "b1"))
    s.add("medal_silver", icon_medal("ash", "white", "steel"))
    s.add("medal_gold", icon_medal("yellow", "cream", "r3"))
    s.add("objective_arrow", objective_arrow("yellow"))
    s.add("objective_arrow_danger", objective_arrow("r2"))
    s.add("blip_enemy", blip("r2"))
    s.add("blip_objective", blip("yellow"))
    s.add("blip_pad", blip("w3"))
    s.add("blip_player", blip_player())
    s.add("radar_frame", radar_frame())
    s.add("panel_9slice", panel_9slice())
    s.add("button_normal", button("slate", "steel", "night"))
    s.add("button_hover", button("steel", "ash", "slate"))
    s.add("button_pressed", button("night", "slate", "black"))
    sheet, meta, _ = s.pack()
    meta["panel_9slice"]["nine_slice"] = 6
    meta["button_normal"]["nine_slice"] = 5
    meta["button_hover"]["nine_slice"] = 5
    meta["button_pressed"]["nine_slice"] = 5
    meta["radar_frame"]["note"] = "Semi-transparent background (alpha)"
    for k in ("bar_fill_fuel", "bar_fill_health", "bar_fill_danger", "bar_fill_ammo"):
        meta[k]["note"] = "Crop horizontally by value (0..64px); draw inside bar_frame at +1,+2"
    save(sheet, "ui/hud/hud.png")
    jsave({"size": list(sheet.size), "sprites": meta}, "ui/hud/hud.json")

    # compass: own texture (needs horizontal REPEAT wrap)
    save(compass_strip(), "ui/hud/compass.png")
    jsave({"w": 360, "h": 14, "deg_per_px": 1, "north_x": 0,
           "note": "Standalone texture, wrap=REPEAT on S. Show a 120px window centered on heading."},
          "ui/hud/compass.json")

    # damage vignette (full-screen overlay at internal res 320x180)
    w, h = 320, 180
    ys, xs = np.mgrid[0:h, 0:w]
    dd = np.maximum(np.abs(xs - w / 2) / (w / 2), np.abs(ys - h / 2) / (h / 2))
    a = np.clip((dd - 0.72) / 0.28, 0, 1)
    thr = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w]
    arr = np.zeros((h, w, 4), np.uint8)
    m = a > thr
    arr[m] = C("r1", 170)
    arr[a > 0.85] = C("r0", 200)
    save(Image.fromarray(arr, "RGBA").copy(), "ui/hud/damage_vignette.png")

    # touch controls
    t = Sheet(160)
    base = mk(48, 48)
    d = ImageDraw.Draw(base)
    d.ellipse((0, 0, 47, 47), fill=C("night", 110), outline=C("mist", 190), width=2)
    t.add("joystick_base", base)
    knob = mk(22, 22)
    d = ImageDraw.Draw(knob)
    d.ellipse((0, 0, 21, 21), fill=C("mist", 220), outline=C("black"), width=1)
    d.ellipse((3, 3, 12, 10), fill=C("white", 230))
    t.add("joystick_knob", knob)
    for n, fc in (("btn_round", "slate"), ("btn_round_pressed", "night")):
        b = mk(30, 30)
        d = ImageDraw.Draw(b)
        d.ellipse((0, 0, 29, 29), fill=C("black"))
        d.ellipse((1, 1, 28, 28), fill=C(fc, 230))
        d.arc((3, 3, 26, 26), 200, 290, fill=C("ash"))
        t.add(n, b)
    sh, mt, _ = t.pack()
    save(sh, "ui/hud/touch.png")
    jsave({"size": list(sh.size), "sprites": mt, "note": "Tint buttons in shader; draw labels with fonts/font"}, "ui/hud/touch.json")


# --------------------------------------------------------------------------
# Props (billboards) 
# --------------------------------------------------------------------------
def p_pine():
    im = mk(24, 32)
    d = ImageDraw.Draw(im)
    d.rectangle((10, 26, 13, 30), fill=C("b2"))
    d.rectangle((12, 26, 13, 30), fill=C("b1"))

    def tier(top, bottom, half):
        d.polygon([(12, top), (12 - half, bottom), (12 + half, bottom)], fill=C("g1"))
        d.polygon([(12, top), (12 - half, bottom), (12, bottom)], fill=C("g2"))
        d.line((12, top + 1, 12 - half + 2, bottom - 1), fill=C("g3"))
        d.line((12 - half, bottom, 12 + half, bottom), fill=C("g0"))
    tier(13, 27, 11)
    tier(7, 20, 9)
    tier(1, 13, 7)
    im.putpixel((12, 1), C("g4"))
    return outline_inplace(im)


def p_round_tree():
    im = mk(24, 28)
    d = ImageDraw.Draw(im)
    d.rectangle((10, 18, 13, 26), fill=C("b2"))
    d.rectangle((12, 18, 13, 26), fill=C("b1"))
    d.ellipse((2, 2, 21, 20), fill=C("g1"))
    d.ellipse((2, 2, 17, 16), fill=C("g2"))
    d.ellipse((4, 3, 12, 10), fill=C("g3"))
    for p in ((6, 5), (8, 4), (14, 9), (9, 13), (5, 11)):
        im.putpixel(p, C("g4"))
    return outline_inplace(im)


def p_palm():
    im = mk(32, 40)
    d = ImageDraw.Draw(im)
    tx, ty = 20, 8
    for i in range(31):
        t = i / 30
        x = 13 + int(7 * t * t)
        y = 38 - int(30 * t)
        d.rectangle((x, y, x + 2, y + 1), fill=C("b3"))
        d.point((x + 2, y), fill=C("b2"))
        d.point((x + 1, y + 1), fill=C("b2"))
    for dx in (-1.0, -0.6, 0.0, 0.6, 1.0):
        pts = [(tx, ty), (tx + 8 * dx, ty - 4 + abs(dx)), (tx + 14 * dx, ty + 4 + 2 * abs(dx))]
        d.line(pts, fill=C("g2"), width=2)
        d.line([(x, y - 1) for x, y in pts], fill=C("g3"))
    d.ellipse((tx - 3, ty + 1, tx - 1, ty + 3), fill=C("b1"))
    d.ellipse((tx + 1, ty + 2, tx + 3, ty + 4), fill=C("b1"))
    return outline_inplace(im)


def p_bush():
    im = mk(16, 12)
    d = ImageDraw.Draw(im)
    d.ellipse((1, 3, 10, 10), fill=C("g1"))
    d.ellipse((5, 1, 14, 10), fill=C("g2"))
    d.ellipse((3, 2, 8, 6), fill=C("g3"))
    im.putpixel((5, 3), C("g4"))
    im.putpixel((10, 4), C("g3"))
    return outline_inplace(im)


def p_rock():
    im = mk(16, 12)
    d = ImageDraw.Draw(im)
    d.polygon([(1, 10), (3, 4), (8, 1), (13, 4), (15, 10)], fill=C("steel"))
    d.polygon([(1, 10), (3, 4), (8, 1), (8, 10)], fill=C("ash"))
    d.line((2, 10, 14, 10), fill=C("slate"))
    im.putpixel((5, 3), C("mist"))
    im.putpixel((6, 2), C("mist"))
    return outline_inplace(im)


def p_cactus():
    im = mk(14, 26)
    d = ImageDraw.Draw(im)
    d.rectangle((5, 3, 8, 23), fill=C("g2"))
    d.rectangle((5, 3, 6, 23), fill=C("g3"))
    d.rectangle((6, 2, 7, 2), fill=C("g3"))
    d.rectangle((1, 11, 5, 12), fill=C("g2"))
    d.rectangle((1, 6, 2, 12), fill=C("g2"))
    d.rectangle((8, 15, 12, 16), fill=C("g2"))
    d.rectangle((11, 9, 12, 16), fill=C("g2"))
    for p in ((7, 6), (6, 12), (7, 18), (1, 7), (12, 10)):
        im.putpixel(p, C("g4"))
    return outline_inplace(im)


def p_crate():
    im = mk(14, 14)
    d = ImageDraw.Draw(im)
    d.rectangle((1, 1, 12, 12), fill=C("b3"))
    d.rectangle((1, 1, 12, 12), outline=C("b1"))
    d.line((1, 1, 12, 12), fill=C("b2"))
    d.line((1, 12, 12, 1), fill=C("b2"))
    d.line((2, 2, 11, 2), fill=C("b4"))
    return outline_inplace(im)


def p_barrel():
    im = mk(12, 16)
    d = ImageDraw.Draw(im)
    d.rectangle((1, 2, 10, 13), fill=C("r1"))
    d.rectangle((1, 2, 3, 13), fill=C("r2"))
    d.ellipse((1, 1, 10, 4), fill=C("r3"))
    d.line((1, 5, 10, 5), fill=C("black"))
    d.line((1, 10, 10, 10), fill=C("black"))
    return outline_inplace(im)


def p_house():
    im = mk(30, 26)
    d = ImageDraw.Draw(im)
    d.rectangle((4, 11, 25, 23), fill=C("cream"))
    d.rectangle((17, 11, 25, 23), fill=C("sand"))
    d.polygon([(2, 12), (15, 2), (28, 12)], fill=C("r1"))
    d.polygon([(15, 2), (28, 12), (15, 12)], fill=C("r0"))
    d.rectangle((21, 3, 23, 8), fill=C("b1"))
    d.rectangle((13, 16, 17, 23), fill=C("b2"))
    d.rectangle((6, 14, 10, 18), fill=C("w2"))
    d.rectangle((6, 14, 10, 18), outline=C("b1"))
    d.point((7, 15), fill=C("w3"))
    return outline_inplace(im)


def p_tower():
    im = mk(16, 38)
    d = ImageDraw.Draw(im)
    d.line((3, 10, 1, 36), fill=C("b2"), width=2)
    d.line((12, 10, 14, 36), fill=C("b2"), width=2)
    d.line((2, 18, 13, 28), fill=C("b1"))
    d.line((13, 18, 2, 28), fill=C("b1"))
    d.line((2, 28, 13, 36), fill=C("b1"))
    d.line((13, 28, 2, 36), fill=C("b1"))
    d.rectangle((1, 8, 14, 10), fill=C("b3"))
    d.rectangle((2, 1, 13, 8), fill=C("b2"))
    d.rectangle((4, 3, 11, 5), fill=C("w2"))
    d.line((1, 1, 14, 1), fill=C("r1"))
    return outline_inplace(im)


def gen_props():
    s = Sheet(256)
    for n, f in (("pine", p_pine), ("round_tree", p_round_tree), ("palm", p_palm), ("bush", p_bush),
                 ("rock", p_rock), ("cactus", p_cactus), ("crate", p_crate), ("barrel", p_barrel),
                 ("house", p_house), ("tower", p_tower)):
        s.add(n, f())
    sheet, meta, _ = s.pack()
    save(sheet, "sprites/props.png")
    jsave({"size": list(sheet.size), "sprites": meta,
           "note": "Billboards: anchor at bottom-center; 1px black outline included."}, "sprites/props.json")


# --------------------------------------------------------------------------
# Particles / effects
# --------------------------------------------------------------------------
def smoke_frames():
    out = []
    ys, xs = np.mgrid[0:16, 0:16]
    for f in range(8):
        r = 3 + f * 0.55
        n = pnoise(16, 4, 2)
        d = np.hypot(xs - 7.5, ys - 7.5)
        inside = d < r * (1 + 0.25 * (n - 0.5))
        shade = np.clip(1 - (xs + ys) / 30.0 + (n - 0.5) * 0.3, 0, 1)
        img = ramp_img(shade, ["steel", "ash", "mist"])
        a = np.array(img)
        al = int(255 * (1 - f / 9.0))
        a[..., 3] = np.where(inside, al, 0)
        out.append(Image.fromarray(a, "RGBA").copy())
    return out


def explosion_frames():
    out = []
    radii = [5, 10, 14, 15, 15, 14, 12, 10]
    heat = [1.5, 1.4, 1.2, 1.0, 0.8, 0.6, 0.45, 0.3]
    alpha = [255, 255, 255, 255, 255, 210, 140, 80]
    ramp = ["night", "r0", "r1", "r2", "r3", "yellow", "white"]
    ys, xs = np.mgrid[0:32, 0:32]
    cols = np.array([RGB[c] for c in ramp], dtype=np.uint8)
    for f in range(8):
        n = pnoise(32, 8, 2)
        d = np.hypot(xs - 15.5, ys - 15.5)
        r = radii[f] * (1 + 0.28 * (n - 0.5))
        inside = d < r
        h = (1 - d / np.maximum(r, 1)) * heat[f] * 1.2 + (n - 0.5) * 0.3
        idx = np.clip((h * (len(ramp) - 1)).astype(int), 0, len(ramp) - 1)
        arr = np.zeros((32, 32, 4), np.uint8)
        arr[..., :3] = cols[idx]
        arr[..., 3] = np.where(inside, alpha[f], 0)
        out.append(Image.fromarray(arr, "RGBA").copy())
    return out


def muzzle_frames():
    out = []
    for f in range(3):
        im = mk(16, 16)
        d = ImageDraw.Draw(im)
        pts = []
        for i in range(16):
            r = (7.5 - f) if i % 2 == 0 else 2.5
            a = i * math.pi / 8 + f * 0.2
            pts.append((7.5 + r * math.cos(a), 7.5 + r * math.sin(a)))
        d.polygon(pts, fill=C("yellow"))
        d.ellipse((4, 4, 11, 11), fill=C("white"))
        out.append(im)
    return out


def dust_frames():
    out = []
    for f in range(4):
        im = mk(10, 10)
        d = ImageDraw.Draw(im)
        r = 2 + f
        d.ellipse((5 - r, 5 - r, 4 + r, 4 + r), fill=C("sand", 230 - f * 50))
        d.ellipse((5 - r, 5 - r, 3 + r, 3 + r), fill=C("cream", 230 - f * 50))
        out.append(im)
    return out


def blob_shadow():
    im = mk(32, 16)
    a = np.zeros((16, 32, 4), np.uint8)
    ys, xs = np.mgrid[0:16, 0:32]
    d = np.sqrt(((xs - 15.5) / 15.5) ** 2 + ((ys - 7.5) / 7.5) ** 2)
    thr = np.tile(BAYER, (5, 9))[:16, :32]
    core = d < 0.62
    ring = (d >= 0.62) & (d < 1.0) & ((1 - d) / 0.38 > thr)
    a[core] = C("black", 120)
    a[ring] = C("black", 120)
    return Image.fromarray(a, "RGBA").copy()


def gen_particles():
    s = Sheet(256)
    s.add_anim("smoke", smoke_frames())
    s.add_anim("explosion", explosion_frames())
    s.add_anim("muzzle", muzzle_frames())
    s.add_anim("dust", dust_frames())
    tr = mk(8, 3)
    ImageDraw.Draw(tr).rectangle((0, 1, 5, 1), fill=C("yellow"))
    tr.putpixel((6, 1), C("white"))
    tr.putpixel((7, 1), C("white"))
    s.add("tracer", tr)
    for i, c in enumerate(("yellow", "r3", "white")):
        sp = mk(4, 4)
        ImageDraw.Draw(sp).rectangle((1, 1, 2, 2), fill=C(c))
        sp.putpixel((0, 1), C(c))
        s.add(f"spark_{i}", sp)
    s.add("blob_shadow", blob_shadow())
    sheet, meta, anims = s.pack()
    save(sheet, "sprites/particles.png")
    jsave({"size": list(sheet.size), "sprites": meta,
           "animations": {k: {"fps": 14 if k != "smoke" else 8, "frames": v} for k, v in anims.items()},
           "note": "RGBA with partial alpha; additive blend recommended for explosion/muzzle."},
          "sprites/particles.json")


# --------------------------------------------------------------------------
# Sky (clouds, sun) and heli side icons, logo
# --------------------------------------------------------------------------
def cloud(w, h, blobs):
    im = mk(w, h)
    d = ImageDraw.Draw(im)
    for (x0, y0, x1, y1) in blobs:
        d.ellipse((x0, y0, x1, y1), fill=C("white"))
    a = np.array(im)
    op = a[..., 3] > 0
    below = np.zeros_like(op)
    below[:-2, :] = op[2:, :]
    shade = op & ~below
    a[shade] = C("mist")
    shade2 = op & ~np.roll(op, -4, axis=0)
    a[shade2 & ~shade] = C("mist")
    return Image.fromarray(a, "RGBA").copy()


def gen_sky():
    s = Sheet(160)
    s.add("cloud_a", cloud(48, 18, [(2, 8, 20, 17), (12, 2, 32, 16), (26, 6, 46, 17)]))
    s.add("cloud_b", cloud(64, 22, [(2, 10, 24, 21), (14, 3, 40, 20), (34, 8, 62, 21), (24, 6, 46, 18)]))
    s.add("cloud_c", cloud(32, 12, [(1, 5, 14, 11), (8, 1, 24, 10), (18, 4, 31, 11)]))
    sun = mk(20, 20)
    d = ImageDraw.Draw(sun)
    d.ellipse((1, 1, 18, 18), fill=C("r3"))
    d.ellipse((3, 3, 16, 16), fill=C("yellow"))
    d.ellipse((6, 5, 12, 10), fill=C("cream"))
    s.add("sun", sun)
    moon = mk(18, 18)
    d = ImageDraw.Draw(moon)
    d.ellipse((1, 1, 16, 16), fill=C("mist"))
    d.ellipse((2, 2, 14, 14), fill=C("white"))
    for p in ((6, 6), (10, 9), (7, 11)):
        d.ellipse((p[0], p[1], p[0] + 2, p[1] + 2), fill=C("ash"))
    s.add("moon", moon)
    sheet, meta, _ = s.pack()
    save(sheet, "sprites/sky.png")
    jsave({"size": list(sheet.size), "sprites": meta}, "sprites/sky.json")


def heli_icon(body, dark, light, stripe=None):
    im = mk(64, 32)
    d = ImageDraw.Draw(im)
    d.polygon([(34, 12), (58, 9), (58, 12), (34, 19)], fill=C(body))
    d.line((34, 18, 57, 12), fill=C(dark))
    d.polygon([(54, 10), (59, 3), (62, 3), (59, 11)], fill=C(body))
    d.line((60, 5, 60, 15), fill=C("ash"))
    d.ellipse((6, 8, 40, 25), fill=C(dark))
    d.ellipse((6, 8, 40, 22), fill=C(body))
    d.line((14, 10, 30, 10), fill=C(light))
    d.rectangle((23, 6, 33, 9), fill=C(dark))
    if stripe:
        d.line((12, 17, 38, 17), fill=C(stripe), width=2)
    d.ellipse((7, 11, 22, 21), fill=C("w1"))
    d.ellipse((7, 11, 21, 18), fill=C("w2"))
    d.line((10, 12, 15, 12), fill=C("w3"))
    d.rectangle((27, 3, 28, 6), fill=C("night"))
    d.line((6, 3, 50, 3), fill=C("night"))
    d.line((6, 3, 9, 3), fill=C("yellow"))
    d.line((47, 3, 50, 3), fill=C("yellow"))
    d.line((8, 29, 38, 29), fill=C("night"))
    d.line((16, 24, 15, 29), fill=C("night"))
    d.line((31, 24, 32, 29), fill=C("night"))
    return outline_inplace(im)


def gen_icons():
    s = Sheet(330)
    skins = [("skin_green", "g2", "g1", "g3", None), ("skin_desert", "b4", "b3", "cream", None),
             ("skin_urban", "steel", "slate", "ash", None), ("skin_rescue", "white", "mist", "white", "r1"),
             ("skin_blackops", "night", "black", "slate", "r1")]
    for n, b, dk, lt, st in skins:
        s.add(n, heli_icon(b, dk, lt, st))
    sheet, meta, _ = s.pack()
    save(sheet, "ui/menu/heli_skins.png")
    jsave({"size": list(sheet.size), "sprites": meta, "note": "Side-view thumbnails for the skin/upgrade menu."},
          "ui/menu/heli_skins.json")

    text = "HELICOPTER3D"
    sc = 3
    w, h = len(text) * 6 - 1, 7
    base = mk(w * sc + 12, h * sc + 12)
    px = base.load()
    grad = ["yellow", "yellow", "r3", "r3", "r2", "r2", "r1"]
    for (tx, ty) in text_pixels(text):
        for ox in range(sc):
            for oy in range(sc):
                px[6 + tx * sc + ox, 6 + ty * sc + oy] = C(grad[ty])
    t2 = outline_inplace(outline_inplace(base))
    sh = np.array(t2)
    shadow = np.zeros_like(sh)
    mask = sh[..., 3] > 0
    shadow[3:, 3:][mask[:-3, :-3]] = C("night", 220)
    out = Image.fromarray(shadow, "RGBA").copy()
    out.alpha_composite(t2)
    save(out, "ui/menu/logo.png")


def gen_data():
    jsave({"count": len(PAL), "colors": PAL, "order": list(PAL.keys())}, "data/palette.json")
    with open(os.path.join(ROOT, "CREDITS.md"), "w", encoding="utf-8") as f:
        f.write("# Assets credits\n\nAll images in this folder were generated procedurally by "
                "`tools/gen_assets.py` (no third-party art). Palette: custom 32 colors "
                "(`data/palette.json`).\n")


# --------------------------------------------------------------------------
# Preview contact sheet
# --------------------------------------------------------------------------
def gen_preview(out_path):
    from PIL import ImageFont
    font = ImageFont.load_default()
    items = [("textures/world_atlas.png", 3), ("textures/vehicle_atlas.png", 3), ("sprites/props.png", 4),
             ("sprites/particles.png", 3), ("sprites/sky.png", 3), ("ui/hud/hud.png", 3), ("ui/hud/touch.png", 3),
             ("fonts/font.png", 4), ("ui/menu/heli_skins.png", 3), ("ui/menu/logo.png", 3)]
    loaded = []
    for rel, sc in items:
        im = Image.open(os.path.join(ROOT, rel)).convert("RGBA")
        loaded.append((rel, im.resize((im.width * sc, im.height * sc), Image.NEAREST)))
    W = max(i.width for _, i in loaded) + 20
    H = sum(i.height + 24 for _, i in loaded) + 10
    canvas = Image.new("RGBA", (W, H), (60, 66, 90, 255))
    d = ImageDraw.Draw(canvas)
    y = 8
    for rel, im in loaded:
        d.text((10, y), rel, fill=(244, 244, 240, 255), font=font)
        y += 14
        checker = Image.new("RGBA", im.size, (31, 34, 51, 255))
        canvas.paste(checker, (10, y))
        canvas.alpha_composite(im, (10, y))
        y += im.height + 10
    canvas.convert("RGB").save(out_path)


def verify_palette():
    allowed = set(RGB.values())
    bad = {}
    for dp, _, fs in os.walk(ROOT):
        for f in fs:
            if f.endswith(".png"):
                a = np.array(Image.open(os.path.join(dp, f)).convert("RGBA"))
                px = a[a[..., 3] > 0][:, :3]
                u = {tuple(int(v) for v in c) for c in np.unique(px, axis=0)}
                off = u - allowed
                if off:
                    bad[f] = len(off)
    return bad


def main():
    gen_world()
    gen_vehicle()
    gen_font()
    gen_hud()
    gen_props()
    gen_particles()
    gen_sky()
    gen_icons()
    gen_data()
    bad = verify_palette()
    print("palette violations:", bad or "none")
    if len(sys.argv) > 2:
        gen_preview(sys.argv[2])


if __name__ == "__main__":
    main()
