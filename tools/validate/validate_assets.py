#!/usr/bin/env python3
"""Validate all runtime assets in assets/ for Helicopter3D Remaster.

Usage: python3 tools/validate/validate_assets.py [assets_dir]
Exits 0 on success, 1 on any error.
"""
import hashlib
import json
import os
import re
import sys

import numpy as np
from PIL import Image

ASSETS = sys.argv[1] if len(sys.argv) > 1 else "assets"
VALID_NAME = re.compile(r"^[a-z0-9_]+(\.[a-z0-9]+)?$")
STANDALONE_PNGS = {
    "ui/hud/damage_vignette.png",
    "ui/menu/logo.png",
}
MAP_ALLOWED_FILES = {
    "map.json",
    "height.png",
    "tiles.png",
    "preview.png",
    "tiles_preview.png",
}
errors = []


def err(ctx, msg):
    errors.append(f"{ctx}: {msg}")


def load_json(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except Exception as exc:  # noqa: BLE001
        err(path, f"cannot read JSON ({exc})")
        return None


def main():
    if not os.path.isdir(ASSETS):
        err(ASSETS, "assets directory not found")
        print("\n".join(errors))
        sys.exit(1)

    all_files = []
    hashes = {}

    for dp, dirs, fs in sorted(os.walk(ASSETS)):
        dirs.sort()
        for d in dirs:
            if not re.match(r"^[a-z0-9_]+$", d):
                rel_d = os.path.relpath(os.path.join(dp, d), ASSETS).replace("\\", "/")
                err(rel_d, "directory name must be lowercase snake_case ASCII")
        for f in sorted(fs):
            full = os.path.join(dp, f)
            rel = os.path.relpath(full, ASSETS).replace("\\", "/")
            all_files.append(rel)
            if f in ("CREDITS.md", ".gitkeep"):
                continue
            if not VALID_NAME.match(f):
                err(rel, "filename must be lowercase snake_case ASCII without spaces")
            with open(full, "rb") as fp:
                digest = hashlib.sha256(fp.read()).hexdigest()
            if digest in hashes:
                err(rel, f"duplicate content of {hashes[digest]}")
            else:
                hashes[digest] = rel

    file_set = set(all_files)
    referenced = {"CREDITS.md", "data/palette.json", "data/enemies.json", "data/tuning.json"}
    for rel in all_files:
        if rel.endswith("/.gitkeep"):
            referenced.add(rel)

    # 1. Palette
    pal = load_json(os.path.join(ASSETS, "data", "palette.json"))
    allowed_rgb = set()
    if pal and "colors" in pal:
        for hex_col in pal["colors"].values():
            h = hex_col.lstrip("#")
            allowed_rgb.add((int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)))

    # 2. SFX manifest <-> WAV files
    sfx_json_rel = "audio/sfx/sfx.json"
    sfx_data = load_json(os.path.join(ASSETS, sfx_json_rel))
    if sfx_data:
        referenced.add(sfx_json_rel)
        sounds = sfx_data.get("sounds", {})
        sfx_files_in_manifest = set()
        for sid, info in sounds.items():
            frel = info.get("file", "")
            expected = f"audio/sfx/{sid}.wav"
            if frel != expected:
                err(f"{sfx_json_rel}:{sid}", f"file must be {expected!r}, got {frel!r}")
            if frel not in file_set:
                err(f"{sfx_json_rel}:{sid}", f"missing audio file {frel}")
            else:
                referenced.add(frel)
                sfx_files_in_manifest.add(frel)
        for rel in all_files:
            if rel.startswith("audio/sfx/") and rel.endswith(".wav") and rel not in sfx_files_in_manifest:
                err(rel, "WAV file not listed in audio/sfx/sfx.json")

    # 3. Atlas/sheet .png <-> .json pairing & palette check + shaders
    for rel in all_files:
        if rel.startswith("maps/"):
            continue
        if rel.startswith("shaders/") and (rel.endswith(".vert") or rel.endswith(".frag")):
            referenced.add(rel)
            continue
        if rel.endswith(".png"):
            referenced.add(rel)
            if rel not in STANDALONE_PNGS:
                jrel = rel[:-4] + ".json"
                if jrel not in file_set:
                    err(rel, f"missing matching JSON metadata {jrel}")
                else:
                    referenced.add(jrel)
            if allowed_rgb:
                arr = np.array(Image.open(os.path.join(ASSETS, rel)).convert("RGBA"))
                opaque = arr[arr[..., 3] > 0][:, :3]
                if len(opaque) > 0:
                    colors = {tuple(int(c) for c in row) for row in np.unique(opaque, axis=0)}
                    bad = colors - allowed_rgb
                    if bad:
                        err(rel, f"{len(bad)} opaque pixel color(s) not in data/palette.json")
        elif rel.endswith(".json") and not rel.startswith(("data/", "audio/")):
            prel = rel[:-5] + ".png"
            if prel not in file_set:
                err(rel, f"orphan JSON without matching PNG {prel}")

    # 4. Props & enemies definitions vs maps
    props_meta = load_json(os.path.join(ASSETS, "sprites", "props.json")) or {}
    known_props = set(props_meta.get("sprites", {}).keys())
    enemies_meta = load_json(os.path.join(ASSETS, "data", "enemies.json")) or {}
    known_enemies = {k for k in enemies_meta.keys() if not k.startswith("_")}

    maps_dir = os.path.join(ASSETS, "maps")
    if os.path.isdir(maps_dir):
        for map_id in sorted(os.listdir(maps_dir)):
            mdir = os.path.join(maps_dir, map_id)
            if not os.path.isdir(mdir):
                continue
            mjson_rel = f"maps/{map_id}/map.json"
            mdata = load_json(os.path.join(ASSETS, mjson_rel))
            if not mdata:
                continue
            referenced.add(mjson_rel)
            if mdata.get("id") != map_id:
                err(mjson_rel, f"map id {mdata.get('id')!r} != folder name {map_id!r}")
            for field in ("heightmap", "materials"):
                fval = mdata.get(field)
                if fval:
                    frel = f"maps/{map_id}/{fval}"
                    if frel not in file_set:
                        err(mjson_rel, f"missing {field} file {frel}")
                    else:
                        referenced.add(frel)
            tatlas = mdata.get("terrain_atlas")
            if tatlas and tatlas not in file_set:
                err(mjson_rel, f"missing terrain_atlas {tatlas}")
            for i, prop in enumerate(mdata.get("props", [])):
                if prop.get("type") not in known_props:
                    err(f"{mjson_rel}:props[{i}]", f"unknown prop type {prop.get('type')!r}")
            for i, enemy in enumerate(mdata.get("enemies", [])):
                if enemy.get("type") not in known_enemies:
                    err(f"{mjson_rel}:enemies[{i}]", f"unknown enemy type {enemy.get('type')!r}")
            for fname in os.listdir(mdir):
                frel = f"maps/{map_id}/{fname}"
                if fname in ("preview.png", "tiles_preview.png"):
                    referenced.add(frel)
                elif fname not in MAP_ALLOWED_FILES:
                    err(frel, "unexpected file inside map folder")

    # 5. Orphans
    for rel in sorted(file_set - referenced):
        err(rel, "orphan asset file not referenced by any manifest, map, or standard rule")

    for e in errors:
        print("ERROR", e)
    print(f"{'FAIL' if errors else 'OK'}: checked {len(all_files)} files, errors={len(errors)}")
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
