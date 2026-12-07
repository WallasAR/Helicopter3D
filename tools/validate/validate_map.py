#!/usr/bin/env python3
"""Validate a Helicopter3D map folder. Usage: python3 tools/validate_map.py <map_dir> [assets_dir]
Prints one line per problem as `path: message` (path = JSON field) and exits 1 if any error."""
import json
import os
import re
import sys

import numpy as np
from PIL import Image

map_dir = sys.argv[1]
assets = sys.argv[2] if len(sys.argv) > 2 else os.path.join(map_dir, "..", "..")
errors, warnings = [], []


def err(path, msg):
    errors.append(f"{path}: {msg}")


def warn(path, msg):
    warnings.append(f"{path}: {msg}")


def load_json(p):
    try:
        with open(p, encoding="utf-8") as f:
            return json.load(f)
    except Exception as e:  # noqa: BLE001
        err(p, f"cannot read JSON ({e})")
        return None


m = load_json(os.path.join(map_dir, "map.json"))
if m is None:
    print("\n".join(errors))
    sys.exit(1)

REQ = ["schema_version", "id", "name", "size_m", "cell_m", "height_scale", "water_level_m", "heightmap", "materials",
       "sky", "fog", "light", "spawn", "helipads", "props", "enemies", "objectives", "medals"]
for k in REQ:
    if k not in m:
        err(k, "required field missing")
if errors:
    print("\n".join(errors))
    sys.exit(1)
if m["schema_version"] != 1:
    err("schema_version", f"unsupported version {m['schema_version']}")

HEX = re.compile(r"^#[0-9a-fA-F]{6}$")
for i, c in enumerate(m["sky"]):
    if not HEX.match(c):
        err(f"sky[{i}]", f"invalid color {c!r}")
for key in ("color",):
    if not HEX.match(m["fog"].get(key, "")):
        err(f"fog.{key}", "invalid color")
if not m["fog"].get("near", 0) < m["fog"].get("far", 0):
    err("fog", "near must be < far")

try:
    H = np.array(Image.open(os.path.join(map_dir, m["heightmap"])))
    T = np.array(Image.open(os.path.join(map_dir, m["materials"])))
except Exception as e:  # noqa: BLE001
    print(f"heightmap/materials: cannot open image ({e})")
    sys.exit(1)
if H.ndim != 2 or T.ndim != 2:
    err("heightmap/materials", "must be 8-bit grayscale (mode L)")
if H.shape != T.shape:
    err("materials", f"size {T.shape} differs from heightmap {H.shape}")
rows, cols = H.shape[:2]
W_m, D_m = cols * m["cell_m"], rows * m["cell_m"]
if [W_m, D_m] != [float(m["size_m"][0]), float(m["size_m"][1])]:
    err("size_m", f"{m['size_m']} does not match heightmap {cols}x{rows} * cell_m {m['cell_m']}")
if cols > 256 or rows > 256:
    warn("heightmap", "larger than 256x256 (budget exceeded)")

atlas = load_json(os.path.join(assets, "textures", "world_atlas.json")) or {"terrain_materials": {}}
valid_ids = {int(k) for k in atlas["terrain_materials"]}
bad_ids = sorted(set(np.unique(T).tolist()) - valid_ids)
if bad_ids:
    err("materials", f"unknown material ids in tiles.png: {bad_ids}")

HM = H.astype(float) / 255.0 * m["height_scale"]


def ground(x, z):
    fx, fz = min(max(x / m["cell_m"], 0), cols - 1.001), min(max(z / m["cell_m"], 0), rows - 1.001)
    x0, z0 = int(fx), int(fz)
    tx, tz = fx - x0, fz - z0
    return ((HM[z0, x0] * (1 - tx) + HM[z0, x0 + 1] * tx) * (1 - tz) + (HM[z0 + 1, x0] * (1 - tx) + HM[z0 + 1, x0 + 1] * tx) * tz)


def inb(p):
    return 0 <= p[0] <= W_m and 0 <= p[1] <= D_m


def land(p):
    return ground(*p) > m["water_level_m"] + 0.3


def chk_pos(path, p, need_land=True):
    if not (isinstance(p, list) and len(p) == 2):
        err(path, "pos must be [x, z]")
        return False
    if not inb(p):
        err(path, f"{p} outside map bounds {W_m}x{D_m}")
        return False
    if need_land and not land(p):
        err(path, f"{p} is in water (ground {ground(*p):.1f} m <= water {m['water_level_m']} m)")
        return False
    return True


# helipads
pads = {}
for i, hp in enumerate(m["helipads"]):
    pa = f"helipads[{i}]"
    if hp["id"] in pads:
        err(pa + ".id", f"duplicate id {hp['id']!r}")
    pads[hp["id"]] = hp
    if chk_pos(pa + ".pos", hp["pos"]):
        r = hp["radius_m"]
        pts = [ground(hp["pos"][0] + r * np.cos(a), hp["pos"][1] + r * np.sin(a)) for a in np.linspace(0, 6.28, 16)] + [ground(*hp["pos"])]
        if max(pts) - min(pts) > 0.8:
            err(pa, f"terrain not flat within radius {r} m (range {max(pts)-min(pts):.2f} m > 0.8)")
sp = m["spawn"]
if sp.get("pad") not in pads:
    err("spawn.pad", f"unknown helipad {sp.get('pad')!r}")

# props
prop_types = set((load_json(os.path.join(assets, "sprites", "props.json")) or {"sprites": {}})["sprites"].keys())
for i, p in enumerate(m["props"]):
    pa = f"props[{i}]"
    if p["type"] not in prop_types:
        err(pa + ".type", f"unknown prop type {p['type']!r} (known: {sorted(prop_types)})")
    chk_pos(pa + ".pos", p["pos"])

# enemies
etypes = load_json(os.path.join(assets, "data", "enemies.json")) or {}
etypes = {k: v for k, v in etypes.items() if not k.startswith("_")}
ids, count_by_type = set(), {}
for i, e in enumerate(m["enemies"]):
    pa = f"enemies[{i}]"
    if e["id"] in ids:
        err(pa + ".id", f"duplicate id {e['id']!r}")
    ids.add(e["id"])
    if e["type"] not in etypes:
        err(pa + ".type", f"unknown enemy type {e['type']!r} (known: {sorted(etypes)})")
        continue
    count_by_type[e["type"]] = count_by_type.get(e["type"], 0) + 1
    fly = etypes[e["type"]]["flying"]
    chk_pos(pa + ".pos", e["pos"], need_land=not fly)
    for j, w in enumerate(e.get("patrol", [])):
        chk_pos(f"{pa}.patrol[{j}]", w, need_land=not fly)
    if fly and "agl_m" not in e:
        warn(pa, "flying enemy without agl_m")

# objectives
surv = m.get("survivors", [])
for i, s in enumerate(surv):
    chk_pos(f"survivors[{i}]", s)
cps = m.get("checkpoints", [])
for i, c in enumerate(cps):
    chk_pos(f"checkpoints[{i}].pos", c["pos"], need_land=False)
oids = {o["id"] for o in m["objectives"]}
for i, o in enumerate(m["objectives"]):
    pa = f"objectives[{i}]"
    t = o["type"]
    if t == "destroy":
        if o["enemy_type"] not in etypes:
            err(pa + ".enemy_type", f"unknown {o['enemy_type']!r}")
        elif o["count"] > count_by_type.get(o["enemy_type"], 0):
            err(pa + ".count", f"{o['count']} > {count_by_type.get(o['enemy_type'], 0)} enemies of that type on the map")
    elif t == "land":
        if o["pad"] not in pads:
            err(pa + ".pad", f"unknown helipad {o['pad']!r}")
    elif t == "checkpoints":
        if not cps:
            err(pa, "no top-level checkpoints defined")
    elif t == "rescue":
        if o["count"] > len(surv):
            err(pa + ".count", f"{o['count']} > {len(surv)} survivors")
    else:
        err(pa + ".type", f"unknown objective type {t!r}")
    for a in o.get("after", []):
        if a not in oids:
            err(pa + ".after", f"unknown objective {a!r}")
if not any(o.get("required") for o in m["objectives"]):
    warn("objectives", "no required objective")
md = m["medals"]
if not (md["gold"] > md["silver"] > md["bronze"] > 0):
    err("medals", "must satisfy gold > silver > bronze > 0")

# audio reference
amb = m.get("ambient")
if amb:
    sfx = load_json(os.path.join(assets, "audio", "sfx", "sfx.json")) or {"sounds": {}}
    if amb["loop"] not in sfx["sounds"]:
        err("ambient.loop", f"unknown sfx {amb['loop']!r}")

for w in warnings:
    print("WARN ", w)
for e in errors:
    print("ERROR", e)
print(f"{'FAIL' if errors else 'OK'}: {m['id']} ({cols}x{rows}) props={len(m['props'])} enemies={len(m['enemies'])} "
      f"helipads={len(pads)} errors={len(errors)} warnings={len(warnings)}")
sys.exit(1 if errors else 0)
