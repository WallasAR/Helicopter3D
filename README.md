# Helicopter3D Remaster

Modern C++17 / OpenGL ES 3.0 (WebGL2) arcade helicopter action remaster built with SDL2, glm, miniaudio, stb_image, and nlohmann/json.

## Features
- **320x180 Pixel-Art Renderer:** Integer-scaled FBO with `GL_NEAREST`, 4-band quantized cel shading, fog, chunked terrain (`32x32` with frustum culling), billboards, and blob shadows.
- **Arcade Flight & Combat:** Fixed `1/60 s` deterministic simulation (`Off -> Spooling -> On -> Falling -> Crashed`), machine gun (`10 rps`), lock-on homing missiles (`12 deg` cone / `1.0 s`), 3 enemy archetypes (`turret`, `aa_tank`, `drone`), camera shake, and damage vignette.
- **Resources & Helipads:** Speed-scaled fuel consumption, `~3 s` grounded refuel/rearm/repair on helipads, and soft-landing detection (`vy < 2 m/s`, `tilt < 10 deg`) for `+250` bonus.
- **Missions, Meta-Game & Audio:** Data-driven objectives (`destroy`, `land`, `checkpoints`, `rescue`, `deliver`), combo multipliers (`x1..x5`), Bronze/Silver/Gold medals, 4 upgrades, 5 unlockable skins, persistent saves (`SDL_GetPrefPath` / Web `IDBFS`), `miniaudio` SFX loops, and synthesized chiptune music.
- **Multi-Input:** Keyboard, `SDL_GameController` gamepad, and dual virtual touch joysticks + action buttons (`touch.png`).

## Controls

| Action | Keyboard | Gamepad | Touch |
| --- | --- | --- | --- |
| Move / Tilt | `W/S`, `Q/E` (strafe) | Left Stick | Left Virtual Stick |
| Yaw (Turn) | `A/D` | Right Stick (X) | Right Virtual Stick (X) |
| Climb / Descend | `Space` / `Shift` | `A` / `LT` / Right Stick (Y) | Right Virtual Stick (Y) |
| Engine Start/Stop | `I` | `Y` | `I` Button |
| Machine Gun | `M` or Left Click | `RT` | `M` Button |
| Homing Missile | `R` | `RB` | `R` Button |
| Camera Orbit/Zoom | Arrow Keys, `-` / `=` | — | — |
| Pause / Back | `Esc` | `Start` / `B` | `P` Button |
| Debug Overlay | `F3` | — | — |

## Build & Run

### Native (Desktop)
Prerequisites: CMake >= 3.21, Ninja, C++17 compiler (MSVC 2019+, GCC, or Clang), SDL2 (optional on Linux/macOS; fetched automatically via CMake if missing).

```bash
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
./build/native-debug/helicopter3d
```

For an optimized desktop build, use `native-release`.

### WebAssembly (Emscripten) & itch.io Package
Prerequisites: [Emscripten SDK (`emsdk`)](https://emscripten.org/) activated in your shell (`EMSDK` env var set), CMake >= 3.21, Ninja, Python 3.

```bash
cmake --preset web-release
cmake --build --preset web-release
python3 tools/package_itch.py
python3 -m http.server --directory dist 8080
```

- Open `http://localhost:8080` in a desktop or mobile browser and click/tap **Clique para começar** to unlock Web Audio.
- Upload `dist/helicopter3d_web_itch.zip` directly to itch.io (set kind to **HTML**, check *This file will be played in the browser*).
- Pushing to `main` or `remaster` triggers [GitHub Pages deployment](.github/workflows/pages.yml) automatically once Pages is enabled (`Settings -> Pages -> Source: GitHub Actions`).

## Asset & Map Validation

```bash
python3 tools/validate/validate_assets.py assets
python3 tools/validate/validate_map.py assets/maps/teste_01 assets
python3 tools/validate/validate_map.py assets/maps/deserto_02 assets
python3 tools/validate/validate_map.py assets/maps/floresta_03 assets
```

## Documentation
- [Architecture](docs/ARCHITECTURE.md)
- [Engineering Decisions](docs/DECISIONS.md)
- [Assets Overview](docs/ASSETS.md)
- [Assets Import Inventory](docs/ASSETS_IMPORT.md)
- [Map Format](docs/MAP_FORMAT.md)
- [Legacy Reference](legacy/README.md)

## License
Preserves the original GPLv3 license (`LICENSE`). Game assets in `assets/` are procedurally generated (`assets/CREDITS.md`).
