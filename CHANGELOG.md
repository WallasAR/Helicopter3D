# Changelog

## [phase-8] - 2026-12-11
- Locked mobile touch gestures (`touch-action: none`, `user-select: none`) in `web/shell.html` and enabled `-sASSERTIONS=0` for `web-release`.
- Added `tools/package_itch.py` packaging `dist/` into `dist/helicopter3d_web_itch.zip` (`3.04 MiB` compressed / `4.72 MiB` uncompressed, well below the `8.00 MiB` budget) and wired budget enforcement into `.github/workflows/ci.yml`.
- Added `.github/workflows/pages.yml` for automated GitHub Pages deployment and updated `README.md` with controls, native/web build steps, itch.io packaging, and deployment instructions.
- Verified `native-release`, `native-debug`, `web-release`, `ctest` (100% passed), and mobile `844x390` WebGL viewport (`72-135 FPS`, `74` draw calls, `0` errors).

## [phase-7] - 2026-12-09
- Completed pixel-crisp 320x180 HUD in `HudOverlay` and `Renderer`: 120 px wrapping `compass.png`, `radar_frame` minimap with rotated heading-up blips, directional `objective_arrow` with distance readout, and always-visible flight telemetry (`ALT`, `V`).
- Added `AudioSystem` (`miniaudio`) loading `assets/audio/sfx/sfx.json` with post-gesture Web Audio initialization, pitch/volume-modulated engine/rotor/wind/alert loops, group randomization (`mg_shot`, `hit_metal`), and a synthesized 120 BPM chiptune music loop.
- Added `GameScreen::Paused` (`CONTINUAR`, `CONFIGURACOES`, `REINICIAR`, `SAIR P/ MAPAS`) and `GameScreen::Settings` (SFX volume, music volume, integer render scale cap, touch controls mode) persisted in `PlayerProfile::settings`.
- Added `SDL_GameController` support (analog sticks, triggers, buttons, hotplug) and zero-allocation `TouchControls` dual virtual joysticks + action buttons (`M`, `R`, `I`, `P`) rendered with `touch.png`.

## [phase-6] - 2026-12-09
- Implemented zero-allocation data-driven `MissionSystem` (`Destroy`, `Land` with `after` dependency gating, ordered `Checkpoints` with par-time bonus, `Rescue`, `Deliver`), combo scoring (`x1..x5` within 6 s window), and `Bronze`/`Silver`/`Gold` medals.
- Implemented `PlayerProfile` meta-progression (credits, 4 upgrade tracks: `Rotor`, `Armor`, `Fuel`, `Ammo`, 5 unlockable helicopter skins applied to `HeliModel`, per-map records/medals) with JSON serialization (`profile_storage`) backed by `SDL_GetPrefPath` (native) and `/save` `IDBFS` (Web).
- Added 3D mission markers (`MissionRenderer`: checkpoint rings and stranded survivors with pulsing beacons) and pixel-crisp `MenuRenderer` screens (`Menu -> MapSelect/Workshop -> Briefing -> Playing -> Result`) with keyboard and 320x180 viewport-mapped mouse navigation.
- Added automated unit tests for objective dependencies, combo scoring, medals, profile upgrades/skin unlocks, save roundtrip, and map objective conversion across all 3 maps.

## [phase-5] - 2026-12-09
- Implemented fuel burn in `HelicopterSim` (`fuel_base_rate_per_s = 1.0/s`, `+50%` at max horizontal speed), engine cutout/freefall when fuel empties mid-air, and startup lock when empty.
- Added exact touchdown metrics (`touchdown_just_occurred`, vertical speed, max tilt) and zero-allocation `HelipadSystem` evaluating soft landings (`vy < 2 m/s`, `tilt < 10 deg`, inside pad -> `+250` score `"POUSO PERFEITO! +250"`) and ~3 s grounded refuel/rearm/repair service.
- Added HUD fuel gauge (`icon_fuel` + `bar_fill_fuel` / `bar_fill_danger`), low/empty fuel warnings, perfect landing banner, and helipad service progress readout.
- Added unit tests for fuel depletion fallout and helipad soft landing + 3 s resource replenishment.

## [phase-4] - 2026-12-08
- Implemented zero-allocation pure-core `CombatSim` (`std::array` enemy & projectile pools), swept `segment_intersects_sphere` collision, machine gun (10 rps, 120 ammo, 1.5 deg spread, 120 m/s), and lock-on missiles (6 units, 12 deg cone / 1.0 s lock, 150 m range, 40 m/s homing + smoke trail).
- Added 3 enemy archetypes (`turret`, `aa_tank`, `drone`) with `Patrol -> Alert -> Attack` FSM loaded from `assets/data/enemies.json` via `load_enemy_specs`, plus deterministic unit tests for MG/missile kills, player death, and FSM transitions.
- Expanded `ParticlePool` (256 capacity) with `Muzzle` and `Spark` particles and `ChaseCamera` with deterministic trauma-based camera shake.
- Added prebuilt low-poly 3D `CombatRenderer` meshes (`turret`, `aa_tank`, `drone`, `missile`), glowing velocity-aligned `SpriteBatch` tracers, and zero-allocation `HudOverlay` (crosshair/hit-marker, projected lock-on reticle, damage vignette, HP/MG bars, missile icons, enemy/score readout).
- Wired mouse-left / `M` (MG) and `R` (missile with >60 Hz edge latch) in `Platform` and `App`.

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
