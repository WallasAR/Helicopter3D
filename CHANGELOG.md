# Changelog

## [phase-3] - 2026-12-08
- Added pure-core `TerrainField` (bilinear height/normal/water sampling) and `resolve_world_collision` (map bounds, terrain floor, prop cylinder colliders) with unit tests.
- Added strict `MapLoader` (`load_map_from_dir`, `discover_maps`) mirroring `validate_map.py` schema/PNG/material/helipad/prop/enemy/objective checks, tested against valid and invalid maps.
- Added two data-only biome maps (`deserto_02` and `floresta_03`) generated via `tools/assetgen/gen_map_*.py` and validated in CI.
- Implemented 32x32 chunked `TerrainRenderer` with 6-plane frustum + fog-range culling, `SkyRenderer` (gradient sky, sun, drifting clouds), and `PropRenderer` (helipads, 3D houses/towers/crates/barrels, billboard foliage).
- Integrated runtime map switching (`Tab`, `1`/`2`/`3`), terrain collisions, and latched edge-triggered input for >60 Hz displays.

## [phase-2] - 2026-12-07
- Added `assets/data/tuning.json`, `FlightTuning` loader, and `SpriteAtlas` metadata loader (with `0.5`-texel inset for `GL_NEAREST`).
- Implemented pure-core `HelicopterSim` (`Off -> Spooling -> On -> Falling -> Crashed`), `ChaseCamera`, and `ParticlePool` with deterministic headless tests (60s hover stability, mid-air shutdown crash, speed/tilt limits).
- Built multi-part low-poly `HeliModel` mapped to `vehicle_atlas.png` with spinning main/tail rotors and swappable skins.
- Added 3D alpha-blended `SpriteBatch` (`sprite.vert`/`sprite.frag`) for altitude-scaled ground `blob_shadow`, rotor `dust`, and crash `explosion`/`smoke`.
- Integrated keyboard flight controls (`W/S/Q/E/A/D/Space/Shift/I/Enter`, arrows, `-`/`=`) and telemetry HUD (`FPS`, `DRAWS`, `MOT`, `RPM`, `ALT`, `VEL`).

## [phase-1] - 2026-12-07
- Added integer-scaled viewport math (`compute_integer_viewport`) and unit tests for aspect/bar preservation.
- Added low-poly primitive mesh generators (`make_box`, `make_cylinder`, `make_cone`, `make_sphere`, `make_plane`) with unit tests.
- Added RAII GPU wrappers (`Mesh`, `Texture2D`, 320x180 `Framebuffer` with `GL_NEAREST`, `Camera`, and extended `ShaderProgram`).
- Added GLSL ES 3.00 cel-shading (4 quantized bands + linear fog), fullscreen blit, and pixel-space UI shaders.
- Added zero-allocation `BitmapFont` debug overlay (`FPS` and `DRAWS`) and 3D pixel-art test scene verified on native and WebAssembly.

## [phase-0] - 2026-12-07
- Archived original legacy repository in `legacy/` (with UTF-8 copy `legacy/Files/main_utf8.cpp`).
- Imported and validated official `helicopter3d_assets_v2` assets into `assets/`, `docs/`, and `tools/`.
- Added `docs/ARCHITECTURE.md`, `docs/DECISIONS.md`, and `docs/ASSETS_IMPORT.md`.
- Set up CMake + Ninja presets (`native-debug`, `native-release`, `web-release`) with vendorized dependencies in `external/`.
- Implemented Phase 0 cross-platform SDL2 + GLES3/GL3.3 shader triangle, fixed-timestep core clock, unit tests (`doctest`), responsive `web/shell.html` with audio unlock, and GitHub Actions CI.
