# Architecture & Engineering Decisions Log

## 2026-12-07 — Phase 0: Toolchain, Dependencies, and Asset Layout

### D001: Header-Only / Vendorized Core Dependencies
- **Choice:** `glm` (1.0.1), `stb_image` (2.30), `nlohmann/json` (3.11.3), `miniaudio` (0.11.21), and `doctest` (2.4.11) pinned in `external/`.
- **Rationale:** Keeps the build deterministic and fast across Windows MSVC, Linux CI, and Emscripten without requiring external package managers.

### D002: SDL2 Provisioning (Native vs Emscripten)
- **Choice:** Emscripten uses the built-in `-sUSE_SDL=2` port. Native builds first check `find_package(SDL2 CONFIG QUIET)` (fast on Linux CI with `libsdl2-dev`), and fall back to CMake `FetchContent` pinned to `release-2.30.11` (`SDL2-static`) when absent (e.g., Windows).
- **Rationale:** Guarantees out-of-the-box builds on Windows without manual DLL installation while keeping Linux CI builds fast.

### D003: Desktop OpenGL 3.3 Core Loader (`glad`) + Dual GLSL Preamble
- **Choice:** Native builds include a minimal `glad` loader for OpenGL 3.3 Core (`external/glad/`), while Emscripten uses `<GLES3/gl3.h>`. Shaders use a tiny runtime/compile-time version preamble (`#version 300 es\nprecision mediump float;` on GLES3/WebGL2, `#version 330 core` on desktop GL 3.3).
- **Rationale:** WebGL2 and OpenGL 3.3 Core share identical ES 3.00 / GLSL 330 syntax for our shaders (`in`/`out`, `layout(location = ...)`, `texture()`, no fixed-function builtins), avoiding ANGLE/EGL setup complexity on Windows/macOS while keeping 100% WebGL2 compliance.

### D004: C++ Exceptions Disabled (`-fno-exceptions` / `/EHs-c-` optional) & `nlohmann/json`
- **Choice:** Keep `nlohmann/json` configured with `JSON_NOEXCEPTION` (or `nlohmann::json::parse(..., nullptr, false)` non-throwing parse) in runtime code, returning `std::optional` / `Result<T>` for content errors.
- **Rationale:** Aligns with rule 6 ("Preferir compilar sem exceções") and guarantees predictable error handling for invalid maps/manifests.

### D005: Legacy Repo Archive & Asset Layout Adjustments
- **Choice:** Copied original `Files/`, `README.md`, and `LICENSE` untouched to `legacy/`, added `legacy/Files/main_utf8.cpp` converted from Latin-1 to UTF-8, and removed the duplicate `Files/` directory from root on the `remaster` branch (preserving root `LICENSE`). Imported `helicopter3d_assets_v2` into `assets/` and updated references (`audio/sfx/`, `fonts/`, `ui/hud/`, `ui/menu/`) in `sfx.json`, `touch.json`, `tools/assetgen/`, `tools/validate/validate_map.py`, and `docs/`.
- **Rationale:** Keeps `legacy/` strictly read-only, keeps runtime `assets/` free of documentation/previews/generators, and passes `validate_assets.py` + `validate_map.py` with zero errors or orphans.

### D006: Windows Ninja + MSVC Environment Wrapper
- **Choice:** `CMakePresets.json` defines `native-debug`, `native-release`, and `web-release` using Ninja. On Windows with VS 2019 BuildTools, native presets are invoked from a VS Developer environment (`vcvars64.bat`), and web presets use `D:/opt/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake` (or `EMSCRIPTEN` toolchain via `emcmake cmake`).
- **Rationale:** Keeps presets portable across Windows, Linux CI, and macOS without hardcoding machine-specific `C:/...` paths inside `CMakePresets.json`.

## 2026-12-07 — Phase 1: Pixel-Art FBO, Cel Shading, and WebGL2 Stability

### D007: Startup Heap Allocation for Large UI Batch Buffers + 256 KiB WASM Stack
- **Choice:** Allocate `App` via `std::make_unique<h3d::App>()` in `main()`, size `BitmapFont` vertex buffers once during `init()`, and pass `-sSTACK_SIZE=262144` on Emscripten.
- **Rationale:** Inline `std::array` buffers (~192 KiB) inside `App` overflowed Emscripten's default 64 KiB stack (`RuntimeError: memory access out of bounds`), while pre-sizing in `init()` preserves zero per-frame allocations.

### D008: Explicit 1x1 White Texture & Post-Blit Unbind for WebGL2 Feedback-Loop Safety
- **Choice:** Bind a 1x1 white `Texture2D` on `GL_TEXTURE0` for untextured passes (`u_use_texture == 0`) and unbind `GL_TEXTURE_2D` after blitting `offscreen_fbo_`.
- **Rationale:** WebGL2/ANGLE rejects draw calls when the currently bound `sampler2D` on unit 0 points to the active framebuffer's color attachment from the previous frame's blit pass, even if dynamically branched out in GLSL.

## 2026-12-07 — Phase 2: Helicopter Model, Flight Physics, and Ground Effects

### D009: Compass Heading Yaw Convention (`0° = North/-Z, 90° = East/+X`)
- **Choice:** Store `HelicopterState::yaw_deg` as clockwise compass heading matching `docs/MAP_FORMAT.md` (`0° = North/-Z`, `90° = East/+X`), and apply `glm::radians(-yaw_deg)` in the right-handed `+Y`-up renderer.
- **Rationale:** Unifies map spawn angles, AI headings, compass UI, and flight physics under a single coordinate convention.

### D010: Flight Tuning Externalized in `assets/data/tuning.json`
- **Choice:** Store all Section 8.1 flight/fuel parameters in `assets/data/tuning.json` loaded at startup via `load_flight_tuning()`, registered in `validate_assets.py`.
- **Rationale:** Allows tuning flight feel and fuel rates without recompiling while preserving zero-allocation runtime behavior.

## 2026-12-08 — Phase 3: Chunked Terrain, Props, Biomes, and World Collision

### D011: Per-Cell Atlas Quads in 32x32 Terrain Chunks
- **Choice:** Build each 32x32 terrain chunk with 4 vertices per cell (`4096 <= 65535`, fitting `uint16_t` indices) and `0.5`-texel UV inset into `world_atlas.png`, flattening water cells to `water_level_m`.
- **Rationale:** Avoids tile bleeding under `GL_NEAREST` without needing a multi-texture splat shader or 2D texture array, keeping terrain rendering to 15–40 draw calls per frame with frustum culling.

### D012: Hybrid 3D + Billboard Props & Edge-Input Latching
- **Choice:** Batch structural props (`house`, `tower`, `crate`, `barrel`, helipads) into one static 3D atlas mesh (`cel_shader_`) and foliage/rocks (`pine`, `round_tree`, `palm`, `bush`, `rock`, `cactus`) into a culled billboard batch (`sprite_shader_`). Latch edge-triggered inputs (`I`, `Enter`) across frames when `FixedStepClock::advance` returns `0` steps on high-refresh-rate (>60 Hz) monitors.
- **Rationale:** Keeps total draw calls ~45 per frame (<200 budget) with zero per-frame allocations and prevents dropped keypresses on 144 Hz displays.

## 2026-12-08 — Phase 4: Combat, Enemy AI, Projectiles, and HUD

### D013: Crosshair-Ray Aiming & Homing/Unguided Missile Launch
- **Choice:** Compute weapon `aim_dir` from the chase camera center ray against enemies/terrain when camera is in the forward hemisphere (falling back to `-8 deg` forward pitch when orbited away), firing MG bullets toward that convergence point. Pressing `R` fires a homing missile when `lock_ready()` (`12 deg` cone for `1.0 s`) or an unguided forward rocket otherwise.
- **Rationale:** Ensures bullets hit targets under the 320x180 pixel crosshair across varying hover altitudes while keeping `R` responsive before full lock completion.

### D014: Fixed-Capacity Combat Pools & Prebuilt Cel-Shaded Enemy Meshes
- **Choice:** Store active enemies (`kMaxEnemies = 64`, fixed 8-point patrol arrays) and projectiles (`kMaxProjectiles = 160`) in `CombatSim` `std::array` pools with swept segment-sphere tests, and prebuild shared `turret`, `aa_tank`, `drone`, and `missile` meshes once in `CombatRenderer::init()`.
- **Rationale:** Guarantees zero per-frame heap allocations during combat, prevents high-speed (120 m/s) MG tunneling, and keeps WebGL draw calls ~65 per frame.

## 2026-12-09 — Phase 5: Fuel, Helipad Resupply, and Soft Landing

### D015: Interpolated 3 s Grounded Service & Pad Idle Fuel Hysteresis
- **Choice:** Snapshot starting fuel/HP/MG/missiles when landing on a servicing pad and linearly restore permitted resources over `3.0 s` (`service_timer_s_`), keeping partial gains if the player lifts off early; while idle on a refueling pad above `capacity - 1.5`, silently keep fuel topped off instead of restarting the 3 s cycle every tick.
- **Rationale:** Matches the ~3 s resupply cadence regardless of depletion depth while preventing idle engine spooling on a pad from repeatedly triggering `"REABASTECENDO"`.

## 2026-12-09 — Phase 6: Missions, Game Flow, Upgrades, Skins, and Persistence

### D016: Combined Map Selection + Workshop/Skins Screen (`MapSelect`)
- **Choice:** Combine the 3-map campaign cards, 4 upgrade rows (`Rotor`, `Armor`, `Fuel`, `Ammo`), and unlockable 5-skin thumbnail selector into a single split-column `MapSelect` screen (`Menu -> MapSelect -> Briefing -> Playing -> Result`) with shared `UiRect` hitboxes for both `BitmapFont`/`MenuRenderer` rendering and 320x180 mouse picking.
- **Rationale:** Keeps navigation fast (2 clicks/presses to launch from Menu) while keeping UI button hit-testing and rendering locked together with zero dynamic UI widget allocations.

### D017: Asynchronous `IDBFS` Reload Hook on Emscripten Web Builds
- **Choice:** Mount Emscripten `IDBFS` at `/save` during `Platform::init()`, sync existing saves asynchronously via `FS.syncfs(true, ...)` calling exported `_h3d_on_idbfs_ready`, and flush back via `FS.syncfs(false, ...)` after each upgrade/skin/result write; use `emscripten_run_script` raw strings instead of zero-arg `EM_ASM` to satisfy `-Wpedantic -Werror`.
- **Rationale:** Avoids blocking startup while ensuring IndexedDB persistence reloads cleanly across browser sessions and obeys strict C++17 pedantic warning flags.

## 2026-12-09 — Phase 7: Complete HUD, Audio System, Pause/Settings, and Multi-Input

### D018: Procedural `miniaudio` Chiptune Data Source & Post-Gesture Init
- **Choice:** Implement chiptune background music as a zero-allocation `ma_data_source` PCM generator (square lead, triangle bass, noise percussion at 44.1 kHz) mixed alongside decoded WAV SFX from `sfx.json`, initializing `AudioSystem` only after `Platform::audio_engine()` becomes valid (immediately on desktop, after first user gesture on Web).
- **Rationale:** Avoids shipping extra large audio files while honoring browser autoplay policies and providing independent SFX/music volume groups.

### D019: Pure-Core `TouchControls` & Adaptive Radar Placement
- **Choice:** Keep virtual joystick/button hit-testing and deadzone math in `src/core/input/touch_controls.*` (`std::array` finger slots) for deterministic unit testing, and automatically relocate the 64x64 radar minimap from bottom-right to upper-left when touch overlays are active.
- **Rationale:** Guarantees mobile/touch usability without overlapping the right virtual stick while keeping desktop HUD placement clean.

## 2026-12-11 — Phase 8: Optimization, Packaging, and Deployment

### D020: CI-Enforced `< 8 MiB` Web Bundle Budget & Automated Pages/itch.io Packaging
- **Choice:** Add `tools/package_itch.py` to generate `dist/helicopter3d_web_itch.zip` at deflate level 9 and fail CI if the compressed bundle reaches 8 MiB, paired with `.github/workflows/pages.yml` (`actions/deploy-pages@v4`) and `-sASSERTIONS=0` in Emscripten release builds.
- **Rationale:** Keeps total web deliverable at `3.04 MiB` compressed (`4.72 MiB` uncompressed) for fast (<1 s) browser loading while automating both GitHub Pages and itch.io distribution.








