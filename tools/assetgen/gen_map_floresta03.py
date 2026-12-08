#!/usr/bin/env python3
"""Generates assets/maps/floresta_03: dense misty pine valley, river, and alpine peaks.
Deterministic. Usage: python3 tools/assetgen/gen_map_floresta03.py [assets_dir]
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image

ASSETS = sys.argv[1] if len(sys.argv) > 1 else "assets"
MAPDIR = os.path.join(ASSETS, "maps", "floresta_03")
S = 256
HS = 48.0
WATER = 0.105
rng = np.random.default_rng(303)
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


PAD_A = (46, 46)
PAD_B = (206, 126)
PAD_C = (64, 206)
CAMP1 = (132, 82)
CAMP2 = (164, 190)

# River meandering diagonally from SW to NE
river_center = 128 + 32 * np.sin(xx * 0.045) + 12 * (fbm(2.0) - 0.5)
river_dist = np.abs(zz - river_center)

h = 0.17 + 0.14 * fbm(2.5)
# Northern alpine ridge
h += 0.65 * np.exp(-((zz - 28) / 30) ** 2) * smooth(95, 190, xx)
# Southern hill
h += 0.35 * np.exp(-(dist(210, 210) / 42) ** 2)
# Carve river bed
h -= 0.14 * np.exp(-(river_dist / 13) ** 2)
edge = np.minimum.reduce([xx, zz, S - 1 - xx, S - 1 - zz])
h += 0.18 * (1 - smooth(0, 20, edge))
h = np.clip(h, 0.02, 1.0)

h = flatten(h, *PAD_A, 12, 22, 0.22)
h = flatten(h, *PAD_B, 11, 20, 0.24)
h = flatten(h, *PAD_C, 10, 18, 0.20)
h = flatten(h, *CAMP1, 9, 16, 0.22)
h = flatten(h, *CAMP2, 9, 16, 0.23)

hm = h * HS
gz, gx = np.gradient(hm)
slope = np.hypot(gx, gz)

G_A, G_B, FOREST, DIRT, SAND, DUNES, ROCK, ROCKD, SNOW, ICE, WAT, WATD, MUD, CHAR, CONC, ASPH, LINE, FLOW = range(18)
M = np.full((S, S), FOREST, np.uint8)
M[(fbm(2.0) > 0.58)] = G_B
M[(fbm(1.6) > 0.72)] = G_A
M[(fbm(1.4) > 0.84) & (slope < 0.4)] = FLOW
M[(river_dist < 16) & (h >= WATER)] = MUD
M[(slope > 0.80) | (h > 0.48)] = ROCK
M[(slope > 1.20) | (h > 0.64)] = ROCKD
M[(h > 0.72) & (slope < 1.1)] = SNOW
M[h < WATER] = WAT
M[h < WATER - 0.03] = WATD
land = h >= WATER

for (cx, cz), r in ((PAD_A, 12), (PAD_B, 10), (PAD_C, 9), (CAMP1, 8), (CAMP2, 8)):
    M[(dist(cx, cz) < r) & land] = CONC
    M[(dist(cx, cz) >= r) & (dist(cx, cz) < r + 4) & land] = DIRT

ok = land & (slope < 0.65) & (h > WATER + 0.03)
for cx, cz in (PAD_A, PAD_B, PAD_C, CAMP1, CAMP2):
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


add("pine", sample(ok & np.isin(M, [FOREST, G_B]), 150, 5.2))
add("round_tree", sample(ok & np.isin(M, [G_A, G_B, FLOW]), 60, 6.5))
add("bush", sample(ok & np.isin(M, [FOREST, G_A, G_B, FLOW]), 55, 5.0))
add("rock", sample(ok & np.isin(M, [ROCK, MUD, G_B]), 28, 7.0))
for ox, oz in (PAD_A, CAMP1, CAMP2):
    add("house", [(ox + 10, oz - 5), (ox - 10, oz + 6)])
    add("tower", [(ox + 9, oz + 8)])
    add("crate", [(ox - 7, oz - 7)])
    add("barrel", [(ox + 6, oz - 8)])

enemies = [
    {"id": "aa_01", "type": "aa_tank", "pos": [132, 82], "patrol": [[132, 82], [146, 86]]},
    {"id": "aa_02", "type": "aa_tank", "pos": [164, 190], "patrol": [[164, 190], [150, 196]]},
    {"id": "aa_03", "type": "aa_tank", "pos": [196, 120], "patrol": [[196, 120], [186, 134]]},
    {"id": "tur_01", "type": "turret", "pos": [124, 76]},
    {"id": "tur_02", "type": "turret", "pos": [172, 194]},
    {"id": "tur_03", "type": "turret", "pos": [76, 198]},
    {"id": "drone_01", "type": "drone", "pos": [96, 130], "agl_m": 16, "patrol": [[96, 130], [140, 140], [180, 120], [130, 105]]},
    {"id": "drone_02", "type": "drone", "pos": [110, 175], "agl_m": 18, "patrol": [[110, 175], [140, 210], [80, 210]]},
]

rings = [(78, 62, 14), (108, 76, 16), (144, 102, 18), (180, 124, 16), (148, 168, 16), (92, 194, 12)]
surv = [(82.0, 92.0), (188.0, 166.0), (96.0, 216.0)]

mapjson = {
    "schema_version": 1,
    "id": "floresta_03",
    "name": "Floresta 03 — Vale Nebuloso",
    "size_m": [S, S],
    "cell_m": 1.0,
    "height_scale": HS,
    "water_level_m": round(WATER * HS, 2),
    "heightmap": "height.png",
    "materials": "tiles.png",
    "terrain_atlas": "textures/world_atlas.json",
    "sky": ["#14305c", "#8fd0f0"],
    "sun": {"sprite": "sun", "dir": [-0.35, -0.82, -0.45]},
    "fog": {"color": "#c9ccd8", "near": 55, "far": 165},
    "light": {"dir": [-0.35, -0.82, -0.45], "color": "#f4f4f0", "ambient": "#55596e"},
    "clouds": {"count": 16, "types": ["cloud_a", "cloud_b", "cloud_c"], "altitude_m": 85, "wind": [0.9, 0.5]},
    "ambient": {"loop": "wind_loop", "volume": 0.40},
    "bounds": {"soft_margin_m": 14, "max_altitude_m": 60},
    "time_limit_s": 600,
    "spawn": {"pos": list(PAD_A), "yaw": 135, "pad": "pad_a"},
    "helipads": [
        {"id": "pad_a", "pos": list(PAD_A), "radius_m": 9, "refuel": True, "rearm": True, "repair": True},
        {"id": "pad_b", "pos": list(PAD_B), "radius_m": 8, "refuel": True, "rearm": True, "repair": False},
        {"id": "pad_c", "pos": list(PAD_C), "radius_m": 8, "refuel": True, "rearm": False, "repair": True},
    ],
    "props": props,
    "enemies": enemies,
    "checkpoints": [{"pos": [x, z], "agl_m": a, "radius_m": 9} for x, z, a in rings],
    "survivors": [[x, z] for x, z in surv],
    "objectives": [
        {"id": "obj_destroy_aa", "type": "destroy", "enemy_type": "aa_tank", "count": 3, "required": True, "score": 1000},
        {"id": "obj_land_c", "type": "land", "pad": "pad_c", "required": True, "after": ["obj_destroy_aa"], "score": 600},
        {"id": "obj_rings", "type": "checkpoints", "required": False, "par_time_s": 120, "score": 800},
        {"id": "obj_rescue", "type": "rescue", "count": 3, "required": False, "score": 600},
    ],
    "medals": {"gold": 4000, "silver": 2700, "bronze": 1500},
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
