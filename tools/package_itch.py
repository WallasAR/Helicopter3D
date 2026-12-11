"""Packages dist/ web build artifacts into an itch.io-ready ZIP and checks the <8 MB compressed budget."""

from __future__ import annotations

import pathlib
import sys
import zipfile

REQUIRED_FILES = ("index.html", "index.js", "index.wasm", "index.data")
MAX_COMPRESSED_BYTES = 8 * 1024 * 1024


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    dist_dir = root / "dist"
    out_zip = dist_dir / "helicopter3d_web_itch.zip"

    missing = [name for name in REQUIRED_FILES if not (dist_dir / name).is_file()]
    if missing:
        print(f"ERROR: missing dist files: {', '.join(missing)}", file=sys.stderr)
        return 1

    raw_total = 0
    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for name in REQUIRED_FILES:
            path = dist_dir / name
            raw_total += path.stat().st_size
            zf.write(path, arcname=name)

    zip_size = out_zip.stat().st_size
    raw_mb = raw_total / (1024 * 1024)
    zip_mb = zip_size / (1024 * 1024)
    print(f"itch.io package: {out_zip}")
    print(f"Uncompressed total: {raw_total:,} B ({raw_mb:.2f} MiB)")
    print(f"Compressed ZIP:     {zip_size:,} B ({zip_mb:.2f} MiB / limit 8.00 MiB)")

    if zip_size >= MAX_COMPRESSED_BYTES:
        print("ERROR: compressed web bundle exceeds 8 MiB budget!", file=sys.stderr)
        return 1
    print("OK: Web bundle within < 8 MiB quality budget.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
