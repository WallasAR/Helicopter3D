#!/usr/bin/env python3
"""Generates assets/maps/deserto_02: arid dunes, canyon mesa, and oasis lake.
Deterministic. Usage: python3 tools/assetgen/gen_map_deserto02.py [assets_dir]
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ASSETS = sys.argv[1] if len(sys.argv) > 1 else "assets"
MAPDIR = os.path.join(ASSETS, "maps", "deserto_02")
S = 256
HS = 45.0
WATER = 0.095
rng = np.random.default_rng(202)
zz, xx = np.mgrid[0:S, 0:S].astype(float)


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def fbm(beta):
    F = np.fft.fft2(rng.standard_normal((S, S)))
    fx, fy = np.fft.fftfreq(S)[None, :], np.fft.fftfreq(S)[:, None]
    f = np.sqrt(fx ** 2 + fy ** 2)
    f[0, 0] = 1
    F = F * f ** (-beta / 2)
    F[0, 0] = 0
    a = np.real(np.fft.ifft2(F))
    return (a - a.min()) / (a.max() - a.min())


def dist(cx, cz):
    return np.hypot(xx - cx, zz - cz)


def flatten(h, cx, cz, r_in, r_out, target):
    w = 1 - smooth(r_in, r_out, dist(cx, cz))
    return h * (1 - w) + target * w


PAD_A = (44, 210)
PAD_B = (196, 62)
PAD_C = (128, 134)
OASIS = (118, 130)
MESA = (196, 62)
OUT1 = (94, 58)
OUT2 = (204, 194)

# Heightfield: rolling dunes, eastern rocky mesa, central oasis basin
dune_wave = 0.5 + 0.5 * np.sin((xx * 0.11 + zz * 0.05) + 3.0 * fbm(2.2))
h = 0.14 + 0.07 * dune_wave + 0.08 * fbm(2.4)
# Rocky mesa plateau
dm = dist(*MESA) + 14 * (fbm(2.2) - 0.5)
h += 0.36 * (1 - smooth(24, 52, dm))
# Western canyon ridge
h += 0.42 * np.exp(-((xx - 36 + 10 * fbm(2.0)) / 18) ** 2) * smooth(20, 110, zz) * (1 - smooth(150, 210, zz))
# Oasis depression
do = dist(*OASIS) + 8 * (fbm(2.2) - 0.5)
h -= 0.16 * np.exp(-(do / 24) ** 2)
# Border rim
edge = np.minimum.reduce([xx, zz, S - 1 - xx, S - 1 - zz])
h += 0.18 * (1 - smooth(0, 22, edge))
h = np.clip(h, 0.02, 1.0)

h = flatten(h, *PAD_A, 12, 22, 0.16)
h = flatten(h, *PAD_B, 12, 22, 0.50)
h = flatten(h, *PAD_C, 9, 15, 0.14)
h = flatten(h, *OUT1, 10, 18, 0.20)
h = flatten(h, *OUT2, 10, 18, 0.19)

hm = h * HS
gz, gx = np.gradient(hm)
slope = np.hypot(gx, gz)

G_A, G_B, FOREST, DIRT, SAND, DUNES, ROCK, ROCKD, SNOW, ICE, WAT, WATD, MUD, CHAR, CONC, ASPH, LINE, FLOW = range(18)
M = np.full((S, S), SAND, np.uint8)
M[(dune_wave > 0.52) & (slope < 0.7)] = DUNES
M[(fbm(1.9) > 0.65) & (slope < 0.6)] = DIRT
M[(slope > 0.85) | (h > 0.44)] = ROCK
M[(slope > 1.25) | (h > 0.62)] = ROCKD
M[dist(*OASIS) < 28] = G_A
M[(h >= WATER) & (h < WATER + 0.025)] = SAND
M[h < WATER] = WAT
M[h < WATER - 0.03] = WATD
land = h >= WATER

for (cx, cz), r in ((PAD_A, 12), (PAD_B, 11), (PAD_C, 9), (OUT1, 8), (OUT2, 8)):
    M[(dist(cx, cz) < r) & land] = CONC

# Props
ok = land & (slope < 0.6) & (h > WATER + 0.03)
for cx, cz in (PAD_A, PAD_B, PAD_C, OUT1, OUT2):
    ok &= dist(cx, cz) > 13

props, placed = [], []


def sample(mask, n, min_d):
    pts = []
    cand = np.argwhere(mask)
    for idx in rng.permutation(len(cand)):
        z, x = cand[idx]
        px, pz = float(x) + rng.random(), float(z) + rng.random()
        if all((px - ox) ** 2 + (pz - oz) ** 2 >= min_d ** 2 for ox, oz in pts + placed):
            pts.append((px, pz))
            if len(pts) >= n:
                break
    return pts


def add(kind, pts):
    for x, z in pts:
        props.append({"type": kind, "pos": [round(float(x), 1), round(float(z), 1)], "yaw": int(rng.integers(0, 360))})
        placed.append((x, z))


add("cactus", sample(ok & np.isin(M, [SAND, DUNES]), 95, 7.0))
add("rock", sample(ok & np.isin(M, [SAND, DUNES, DIRT, ROCK]), 75, 7.5))
add("palm", sample(ok & (dist(*OASIS) < 34), 18, 4.5))
add("bush", sample(ok & (dist(*OASIS) < 34), 14, 4.0))
for ox, oz in (PAD_A, OUT1, OUT2):
    add("house", [(ox + 10, oz - 6), (ox - 10, oz + 5)])
    add("tower", [(ox + 9, oz + 8)])
    add("crate", [(ox - 7, oz - 7), (ox - 5, oz - 8)])
    add("barrel", [(ox + 6, oz - 8)])

enemies = [
    {"id": "aa_01", "type": "aa_tank", "pos": [94, 58], "patrol": [[94, 58], [108, 66]]},
    {"id": "aa_02", "type": "aa_tank", "pos": [204, 194], "patrol": [[204, 194], [190, 186]]},
    {"id": "aa_03", "type": "aa_tank", "pos": [182, 74], "patrol": [[182, 74], [174, 86]]},
    {"id": "tur_01", "type": "turret", "pos": [86, 52]},
    {"id": "tur_02", "type": "turret", "pos": [208, 202]},
    {"id": "tur_03", "type": "turret", "pos": [196, 80]},
    {"id": "drone_01", "type": "drone", "pos": [118, 100], "agl_m": 14, "patrol": [[118, 100], [148, 130], [118, 160], [88, 130]]},
    {"id": "drone_02", "type": "drone", "pos": [160, 140], "agl_m": 16, "patrol": [[160, 140], [180, 110], [200, 140], [180, 170]]},
]

rings = [(68, 184, 12), (96, 154, 14), (122, 128, 10), (154, 100, 16), (178, 78, 18), (196, 62, 10)]
surv = [(78.0, 120.0), (150.0, 160.0), (172.0, 208.0)]

mapjson = {
    "schema_version": 1,
    "id": "deserto_02",
    "name": "Deserto 02 — Cânion e Oásis",
    "size_m": [S, S],
    "cell_m": 1.0,
    "height_scale": HS,
    "water_level_m": round(WATER * HS, 2),
    "heightmap": "height.png",
    "materials": "tiles.png",
    "terrain_atlas": "textures/world_atlas.json",
    "sky": ["#3f8fd1", "#f2e6b8"],
    "sun": {"sprite": "sun", "dir": [-0.55, -0.72, -0.42]},
    "fog": {"color": "#e6cf8a", "near": 65, "far": 185},
    "light": {"dir": [-0.55, -0.72, -0.42], "color": "#ffd84a", "ambient": "#a8743f"},
    "clouds": {"count": 8, "types": ["cloud_a", "cloud_c"], "altitude_m": 95, "wind": [1.6, -0.4]},
    "ambient": {"loop": "wind_loop", "volume": 0.35},
    "bounds": {"soft_margin_m": 14, "max_altitude_m": 60},
    "time_limit_s": 600,
    "spawn": {"pos": list(PAD_A), "yaw": 45, "pad": "pad_a"},
    "helipads": [
        {"id": "pad_a", "pos": list(PAD_A), "radius_m": 9, "refuel": True, "rearm": True, "repair": True},
        {"id": "pad_b", "pos": list(PAD_B), "radius_m": 9, "refuel": True, "rearm": True, "repair": False},
        {"id": "pad_c", "pos": list(PAD_C), "radius_m": 7, "refuel": True, "rearm": False, "repair": True},
    ],
    "props": props,
    "enemies": enemies,
    "checkpoints": [{"pos": [x, z], "agl_m": a, "radius_m": 9} for x, z, a in rings],
    "survivors": [[x, z] for x, z in surv],
    "objectives": [
        {"id": "obj_destroy_aa", "type": "destroy", "enemy_type": "aa_tank", "count": 3, "required": True, "score": 1000},
        {"id": "obj_land_b", "type": "land", "pad": "pad_b", "required": True, "after": ["obj_destroy_aa"], "score": 600},
        {"id": "obj_rings", "type": "checkpoints", "required": False, "par_time_s": 110, "score": 700},
        {"id": "obj_rescue", "type": "rescue", "count": 3, "required": False, "score": 600},
    ],
    "medals": {"gold": 3800, "silver": 2500, "bronze": 1400},
}

os.makedirs(MAPDIR, exist_ok=True)
Image.fromarray(np.round(h * 255).astype(np.uint8), "L").save(os.path.join(MAPDIR, "height.png"))
Image.fromarray(M, "L").save(os.path.join(MAPDIR, "tiles.png"))
with open(os.path.join(MAPDIR, "map.json"), "w", encoding="utf-8", newline="\n") as f:
    json.dump(mapjson, f, indent=1, ensure_ascii=False)

atlas = Image.open(os.path.join(ASSETS, "textures", "world_atlas.png")).convert("RGBA")
meta = json.load(open(os.path.join(ASSETS, "textures", "world_atlas.json"), encoding="utf-8"))
mats = meta["terrain_materials"]
col = np.zeros((18, 3))
for i in range(18):
    t = meta["tiles"][mats[str(i)]]
    a = np.array(atlas.crop((t["x"], t["y"], t["x"] + 32, t["y"] + 32))).reshape(-1, 4)
    col[i] = a[a[:, 3] > 0][:, :3].mean(0)
rgb = col[M]
Image.fromarray(rgb.astype(np.uint8), "RGB").save(os.path.join(MAPDIR, "tiles_preview.png"))
Image.fromarray(rgb.astype(np.uint8), "RGB").resize((S * 2, S * 2), Image.NEAREST).save(os.path.join(MAPDIR, "preview.png"))
print("ok", MAPDIR, "props", len(props))
