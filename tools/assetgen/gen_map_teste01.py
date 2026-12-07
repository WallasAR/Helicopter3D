#!/usr/bin/env python3
"""Generates assets/maps/teste_01: height.png, tiles.png (material ids), tiles_preview.png, map.json, preview.png.
Deterministic. Usage: python3 tools/gen_map_teste01.py [assets_dir]
Coordinates: x = east (m), z = south (m); image column = x, row = z; 1 cell = 1 m.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ASSETS = sys.argv[1] if len(sys.argv) > 1 else "assets"
MAPDIR = os.path.join(ASSETS, "maps", "teste_01")
S = 256
HS = 40.0
WATER = 0.12
rng = np.random.default_rng(77)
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


def blur(a, sigma):
    fx, fy = np.fft.fftfreq(S)[None, :], np.fft.fftfreq(S)[:, None]
    return np.real(np.fft.ifft2(np.fft.fft2(a) * np.exp(-2 * (np.pi * sigma) ** 2 * (fx ** 2 + fy ** 2))))


def dist(cx, cz):
    return np.hypot(xx - cx, zz - cz)


def flatten(h, cx, cz, r_in, r_out, target):
    w = 1 - smooth(r_in, r_out, dist(cx, cz))
    return h * (1 - w) + target * w


def chaikin(pts, it=2):
    pts = [tuple(p) for p in pts]
    for _ in range(it):
        new = [pts[0]]
        for a, b in zip(pts[:-1], pts[1:]):
            new += [(0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]), (0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1])]
        new.append(pts[-1])
        pts = new
    return pts


# ---------------------------------------------------------------- layout (meters)
PAD_A, PAD_B, PAD_C = (50, 50), (160, 110), (70, 185)
OUT1, OUT2, PASS = (120, 90), (205, 200), (172, 84)
ROAD = [(50, 50), (78, 64), (100, 84), (120, 90), (140, 100), (160, 110), (180, 128), (196, 160), (205, 200)]
LAKE = (70, 185)
MTN = (190, 60)

# ---------------------------------------------------------------- heightfield
h = 0.13 + 0.12 * fbm(2.6) + 0.008 * fbm(1.6)
dm = dist(*MTN) + 20 * (fbm(2.4) - 0.5)
ridge = 1 - np.abs(2 * fbm(2.0) - 1)
h += 0.78 * np.clip(1 - dm / 62, 0, 1) ** 1.5 * (0.75 + 0.35 * ridge)
dl = dist(*LAKE) + 14 * (fbm(2.4) - 0.5)
h -= 0.24 * np.exp(-(dl / 36) ** 2)
edge = np.minimum.reduce([xx, zz, S - 1 - xx, S - 1 - zz])
h += 0.2 * (1 - smooth(0, 26, edge))
h = np.clip(h, 0.03, 1.0)
h = flatten(h, *PAD_A, 18, 30, 0.17)
h = flatten(h, *PAD_B, 14, 30, 0.40)
h = flatten(h, *PAD_C, 9, 15, 0.16)
h = flatten(h, *OUT1, 10, 18, 0.20)
h = flatten(h, *OUT2, 12, 22, float(h[int(OUT2[1]), int(OUT2[0])]))

# road distance field + arc length
rp = chaikin(ROAD, 3)
dense = []
acc = 0.0
for a, b in zip(rp[:-1], rp[1:]):
    seg = math.hypot(b[0] - a[0], b[1] - a[1])
    for t in np.arange(0, seg, 0.5):
        dense.append((a[0] + (b[0] - a[0]) * t / seg, a[1] + (b[1] - a[1]) * t / seg, acc + t))
    acc += seg
dense = np.array(dense)
road_d = np.full((S, S), 1e9)
road_s = np.zeros((S, S))
for i in range(0, len(dense), 40):
    ch = dense[i:i + 40]
    d = np.hypot(xx[..., None] - ch[:, 0], zz[..., None] - ch[:, 1])
    k = d.argmin(-1)
    dm_ = d.min(-1)
    m = dm_ < road_d
    road_d = np.where(m, dm_, road_d)
    road_s = np.where(m, ch[k, 2], road_s)
w = 1 - smooth(3.0, 9.0, road_d)
h = np.clip(h * (1 - w) + blur(h, 6) * w, 0.03, 1.0)

hm = h * HS
gz, gx = np.gradient(blur(hm, 1.5))
slope = np.hypot(gx, gz)

# ---------------------------------------------------------------- materials (ids = world_atlas.json terrain_materials)
G_A, G_B, FOREST, DIRT, SAND, DUNES, ROCK, ROCKD, SNOW, ICE, WAT, WATD, MUD, CHAR, CONC, ASPH, LINE, FLOW = range(18)
M = np.full((S, S), G_A, np.uint8)


def disk(cx, cz, r, amp=1.5):
    return dist(cx, cz) + (fbm(1.6) - 0.5) * 2 * amp < r


keyp = [PAD_A, PAD_B, PAD_C, OUT1, OUT2, PASS]
near_key = np.zeros((S, S), bool)
for kx, kz in keyp:
    near_key |= dist(kx, kz) < 26

M[(fbm(1.2) > 0.80) & (slope < 0.35)] = FLOW
M[(fbm(2.0) > 0.60) | (h > 0.30)] = G_B
forest = (fbm(2.0) > 0.55 + 0.25 * xx / S) & (h > WATER + 0.04) & (h < 0.35) & ~near_key & (road_d > 8) & (slope < 0.8)
M[forest] = FOREST
M[(fbm(1.8) > 0.72) & np.isin(M, [G_A, G_B, FLOW])] = DIRT
for cx, cz in (OUT1, OUT2, PASS):
    M[disk(cx, cz, 10)] = DIRT
dd = dist(*OUT2) + 10 * (fbm(2.2) - 0.5)
M[(dd < 75) & (dd >= 58) & np.isin(M, [G_A, FLOW])] = G_B
M[dd < 58] = SAND
M[(dd < 40) & (fbm(1.8) > 0.45) & (slope < 0.5)] = DUNES
beach = (h >= WATER) & (h < WATER + 0.025)
M[beach] = SAND
M[(h >= WATER + 0.025) & (h < WATER + 0.045) & (fbm(1.6) > 0.45)] = MUD
M[(slope > 0.75) | (h > 0.52)] = ROCK
M[(slope > 1.0) | ((h > 0.66) & (fbm(2.6) > 0.5))] = ROCKD
M[(h > 0.70) & (slope < 1.2)] = SNOW
M[(h > 0.80) & (fbm(2.8) > 0.55)] = ICE
M[h < WATER] = WAT
M[h < WATER - 0.045] = WATD
land = h >= WATER
M[disk(OUT1[0] - 4, OUT1[1] + 2, 8, 2.5) & land] = CHAR
for (cx, cz), r in ((PAD_A, 20), (PAD_B, 12), (PAD_C, 8), (OUT1, 7), (OUT2, 7)):
    M[disk(cx, cz, r, 1.2) & land] = CONC
M[(road_d < 2.6) & land] = ASPH
M[(road_d < 0.55) & ((road_s % 10) < 5) & land] = LINE

# ---------------------------------------------------------------- props
def sample(mask, n, min_d, existing=None):
    pts = []
    ex = list(existing or [])
    cand = np.argwhere(mask)
    for idx in rng.permutation(len(cand)):
        z, x = cand[idx]
        x, z = x + rng.random(), z + rng.random()
        if all((x - px) ** 2 + (z - pz) ** 2 >= min_d ** 2 for px, pz in pts + ex):
            pts.append((x, z))
            if len(pts) >= n:
                break
    return pts


clear = (road_d < 5)
for kx, kz in keyp + [(50, 50)]:
    clear |= dist(kx, kz) < 16
ok = land & (slope < 0.6) & ~clear & (h > WATER + 0.03)
props, placed = [], []


def add(kind, pts):
    for x, z in pts:
        props.append({"type": kind, "pos": [round(float(x), 1), round(float(z), 1)], "yaw": int(rng.integers(0, 360))})
        placed.append((x, z))


tf = sample(ok & (M == FOREST), 130, 4.5)
for i, p in enumerate(tf):
    add("pine" if i % 5 < 3 else "round_tree", [p])
add("round_tree", sample(ok & np.isin(M, [G_A, G_B, FLOW]), 22, 12, placed))
add("pine", sample(ok & np.isin(M, [G_A, G_B, FLOW]), 10, 12, placed))
add("bush", sample(ok & np.isin(M, [G_A, G_B, FLOW, FOREST]), 40, 6, placed))
add("rock", sample(ok & np.isin(M, [G_A, G_B, DIRT, SAND]), 20, 8, placed))
add("rock", sample((M == ROCK) & land & (slope < 1.0), 25, 6, placed))
add("cactus", sample(ok & np.isin(M, [SAND, DUNES]) & (dist(*OUT2) < 55), 28, 7, placed))
add("rock", sample(ok & np.isin(M, [SAND, DUNES]) & (dist(*OUT2) < 55), 8, 9, placed))
add("palm", sample(ok & (M == SAND) & (dist(*LAKE) < 50), 10, 6, placed))


def snap_flat(x, z, r=12):
    best, bs = (x, z), 1e9
    for _ in range(300):
        a, d = rng.uniform(0, 2 * math.pi), rng.uniform(0, r)
        px, pz = x + d * math.cos(a), z + d * math.sin(a)
        ix, iz = int(px), int(pz)
        if 4 < ix < S - 4 and 4 < iz < S - 4 and h[iz, ix] > WATER + 0.06 and M[iz, ix] in (G_A, G_B, DIRT, FLOW) and slope[iz, ix] < bs:
            best, bs = (px, pz), slope[iz, ix]
    return best


village = [snap_flat(x, z) for x, z in ((98, 36), (108, 40), (116, 34), (102, 50), (112, 52))]
add("house", village)
add("barrel", sample(land & (M == CONC) & (dist(*PAD_A) > 12) & (dist(*PAD_A) < 18), 6, 3.5, placed))
add("crate", sample(land & (M == CONC) & (dist(*PAD_A) > 12) & (dist(*PAD_A) < 18), 6, 3.5, placed))
for p in ((PAD_A[0] + 22, PAD_A[1] - 14), (OUT1[0] + 7, OUT1[1] - 6), (OUT2[0] + 7, OUT2[1] - 6), (PASS[0] + 5, PASS[1] + 5)):
    add("tower", [snap_flat(*p, r=4)])
for ox, oz in (OUT1, OUT2):
    add("crate", sample(land & (dist(ox, oz) < 9) & (dist(ox, oz) > 4), 3, 3.0, placed))
    add("barrel", sample(land & (dist(ox, oz) < 9) & (dist(ox, oz) > 4), 3, 3.0, placed))

# ---------------------------------------------------------------- gameplay data
rings = [(82, 62, 14), (122, 72, 18), (160, 98, 26), (176, 140, 18), (150, 168, 14), (108, 182, 10), (72, 185, 8)]
surv = [snap_flat(40, 118, 8), snap_flat(92, 138, 8), snap_flat(28, 160, 6)]
lake_pts = [[round(LAKE[0] + 46 * math.cos(a), 1), round(LAKE[1] + 46 * math.sin(a), 1)] for a in np.linspace(0, 2 * math.pi, 7)[:-1]]
des_pts = [[round(OUT2[0] + 24 * math.cos(a), 1), round(OUT2[1] + 24 * math.sin(a), 1)] for a in np.linspace(0, 2 * math.pi, 7)[:-1]]


def clampi(p):
    return [min(S - 10, max(10, p[0])), min(S - 10, max(10, p[1]))]


enemies = [
    {"id": "aa_01", "type": "aa_tank", "pos": [122, 94], "patrol": [[122, 94], [134, 98]]},
    {"id": "aa_02", "type": "aa_tank", "pos": [203, 204], "patrol": [[203, 204], [214, 206]]},
    {"id": "aa_03", "type": "aa_tank", "pos": [210, 196], "patrol": [[210, 196], [210, 186]]},
    {"id": "tur_01", "type": "turret", "pos": [116, 86]},
    {"id": "tur_02", "type": "turret", "pos": [127, 86]},
    {"id": "tur_03", "type": "turret", "pos": list(PASS)},
    {"id": "tur_04", "type": "turret", "pos": [198, 194]},
    {"id": "drone_01", "type": "drone", "pos": clampi(des_pts[0]), "agl_m": 14, "patrol": [clampi(p) for p in des_pts]},
    {"id": "drone_02", "type": "drone", "pos": clampi(des_pts[3]), "agl_m": 18, "patrol": [clampi(p) for p in des_pts[3:] + des_pts[:3]]},
    {"id": "drone_03", "type": "drone", "pos": clampi(lake_pts[0]), "agl_m": 12, "patrol": [clampi(p) for p in lake_pts]},
    {"id": "drone_04", "type": "drone", "pos": clampi(lake_pts[3]), "agl_m": 16, "patrol": [clampi(p) for p in lake_pts[3:] + lake_pts[:3]]},
]

mapjson = {
    "schema_version": 1, "id": "teste_01", "name": "Teste 01 \u2014 Plan\u00edcie, lago e deserto",
    "size_m": [S, S], "cell_m": 1.0, "height_scale": HS, "water_level_m": round(WATER * HS, 2),
    "heightmap": "height.png", "materials": "tiles.png", "terrain_atlas": "textures/world_atlas.json",
    "sky": ["#3f8fd1", "#8fd0f0"], "sun": {"sprite": "sun", "dir": [-0.45, -0.8, -0.4]},
    "fog": {"color": "#c9ccd8", "near": 70, "far": 190},
    "light": {"dir": [-0.45, -0.8, -0.4], "color": "#f4f4f0", "ambient": "#8a8ea3"},
    "clouds": {"count": 14, "types": ["cloud_a", "cloud_b", "cloud_c"], "altitude_m": 90, "wind": [1.2, 0.3]},
    "ambient": {"loop": "wind_loop", "volume": 0.35},
    "bounds": {"soft_margin_m": 14, "max_altitude_m": 60},
    "time_limit_s": 600,
    "spawn": {"pos": list(PAD_A), "yaw": 90, "pad": "pad_a"},
    "helipads": [
        {"id": "pad_a", "pos": list(PAD_A), "radius_m": 9, "refuel": True, "rearm": True, "repair": True},
        {"id": "pad_b", "pos": list(PAD_B), "radius_m": 8, "refuel": True, "rearm": True, "repair": False},
        {"id": "pad_c", "pos": list(PAD_C), "radius_m": 7, "refuel": True, "rearm": False, "repair": True},
    ],
    "props": props,
    "enemies": enemies,
    "checkpoints": [{"pos": [x, z], "agl_m": a, "radius_m": 9} for x, z, a in rings],
    "survivors": [[round(float(x), 1), round(float(z), 1)] for x, z in surv],
    "objectives": [
        {"id": "obj_destroy_aa", "type": "destroy", "enemy_type": "aa_tank", "count": 3, "required": True, "score": 1000},
        {"id": "obj_land_c", "type": "land", "pad": "pad_c", "required": True, "after": ["obj_destroy_aa"], "score": 500},
        {"id": "obj_rings", "type": "checkpoints", "required": False, "par_time_s": 120, "score": 800},
        {"id": "obj_rescue", "type": "rescue", "count": 3, "required": False, "score": 600},
    ],
    "medals": {"gold": 4000, "silver": 2800, "bronze": 1500},
}

# ---------------------------------------------------------------- write files
os.makedirs(MAPDIR, exist_ok=True)
Image.fromarray(np.round(h * 255).astype(np.uint8), "L").save(os.path.join(MAPDIR, "height.png"))
Image.fromarray(M, "L").save(os.path.join(MAPDIR, "tiles.png"))
with open(os.path.join(MAPDIR, "map.json"), "w", encoding="utf-8") as f:
    json.dump(mapjson, f, indent=1, ensure_ascii=False)

# material colors from the atlas (mean of opaque pixels)
atlas = Image.open(os.path.join(ASSETS, "textures", "world_atlas.png")).convert("RGBA")
meta = json.load(open(os.path.join(ASSETS, "textures", "world_atlas.json")))
mats = meta["terrain_materials"]
col = np.zeros((18, 3))
for i in range(18):
    t = meta["tiles"][mats[str(i)]]
    a = np.array(atlas.crop((t["x"], t["y"], t["x"] + 32, t["y"] + 32))).reshape(-1, 4)
    col[i] = a[a[:, 3] > 0][:, :3].mean(0)
rgb = col[M]
Image.fromarray(rgb.astype(np.uint8), "RGB").save(os.path.join(MAPDIR, "tiles_preview.png"))

b = (0.5 * gx + 0.5 * gz + 0.7) / np.sqrt(1 + gx ** 2 + gz ** 2)
shade = np.clip(0.55 + 0.9 * (b - 0.5), 0.55, 1.3)[..., None]
img = Image.fromarray(np.clip(rgb * shade, 0, 255).astype(np.uint8), "RGB").resize((S * 3, S * 3), Image.NEAREST)
d = ImageDraw.Draw(img)
font = ImageFont.load_default()
for g in range(64, S, 64):
    d.line((g * 3, 0, g * 3, S * 3), fill=(255, 255, 255), width=1)
    d.line((0, g * 3, S * 3, g * 3), fill=(255, 255, 255), width=1)
    d.text((g * 3 + 3, 3), f"{g}", fill=(255, 255, 255), font=font)
    d.text((3, g * 3 + 3), f"{g}", fill=(255, 255, 255), font=font)
PC = {"pine": (23, 51, 31), "round_tree": (37, 81, 43), "palm": (46, 143, 122), "bush": (102, 168, 63), "rock": (85, 89, 110),
      "cactus": (163, 209, 90), "crate": (168, 116, 63), "barrel": (179, 46, 46), "house": (242, 230, 184), "tower": (78, 47, 32)}
for p in props:
    x, z = p["pos"][0] * 3, p["pos"][1] * 3
    r = 4 if p["type"] in ("house", "tower") else 2
    d.rectangle((x - r, z - r, x + r, z + r), fill=PC[p["type"]], outline=(15, 18, 32))
for hp_ in mapjson["helipads"]:
    x, z = hp_["pos"][0] * 3, hp_["pos"][1] * 3
    d.rectangle((x - 11, z - 11, x + 11, z + 11), fill=(31, 90, 158), outline=(244, 244, 240), width=2)
    d.text((x - 3, z - 5), "H", fill=(244, 244, 240), font=font)
for e in enemies:
    x, z = e["pos"][0] * 3, e["pos"][1] * 3
    if e["type"] == "aa_tank":
        d.polygon([(x, z - 8), (x + 8, z + 6), (x - 8, z + 6)], fill=(230, 90, 46), outline=(15, 18, 32))
    elif e["type"] == "turret":
        d.rectangle((x - 6, z - 6, x + 6, z + 6), fill=(179, 46, 46), outline=(15, 18, 32))
    else:
        d.ellipse((x - 6, z - 6, x + 6, z + 6), fill=(245, 154, 58), outline=(15, 18, 32))
        pts = [(q[0] * 3, q[1] * 3) for q in e["patrol"]]
        d.line(pts + [pts[0]], fill=(245, 154, 58), width=1)
for i, c in enumerate(mapjson["checkpoints"], 1):
    x, z = c["pos"][0] * 3, c["pos"][1] * 3
    d.ellipse((x - 9, z - 9, x + 9, z + 9), outline=(255, 216, 74), width=2)
    d.text((x - 3, z - 5), str(i), fill=(255, 216, 74), font=font)
for s_ in mapjson["survivors"]:
    x, z = s_[0] * 3, s_[1] * 3
    d.ellipse((x - 5, z - 5, x + 5, z + 5), fill=(244, 244, 240), outline=(15, 18, 32))
sx, sz = PAD_A[0] * 3, PAD_A[1] * 3
d.polygon([(sx + 22, sz), (sx + 8, sz - 7), (sx + 8, sz + 7)], fill=(244, 244, 240), outline=(15, 18, 32))
leg = Image.new("RGB", (S * 3, 52), (31, 34, 51))
ld = ImageDraw.Draw(leg)
ld.text((8, 6), "teste_01  256x256 m  |  H=helipad  triangulo=AA tank  quadrado=torre  circulo=drone (linha=patrulha)", fill=(244, 244, 240), font=font)
ld.text((8, 22), "anel amarelo=checkpoint  ponto branco=sobrevivente  seta branca=spawn  grade a cada 64 m  agua=azul", fill=(244, 244, 240), font=font)
ld.text((8, 36), f"props={len(props)}  inimigos={len(enemies)}  altura max={hm.max():.1f} m  nivel da agua={WATER*HS:.1f} m", fill=(143, 208, 240), font=font)
out = Image.new("RGB", (S * 3, S * 3 + 52))
out.paste(img, (0, 0))
out.paste(leg, (0, S * 3))
out.save(os.path.join(MAPDIR, "preview.png"))
print("ok", MAPDIR, "props", len(props), "materials used", sorted(set(np.unique(M).tolist())))
