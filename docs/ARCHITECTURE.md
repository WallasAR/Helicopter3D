# Helicopter3D Remaster — Architecture

## 1. Mission & Non-Negotiable Constraints
Helicopter3D Remaster recreates the legacy GLUT/OpenGL 1.x helicopter prototype as a modern, 3D pixel-art arcade-lite helicopter game targeting **WebAssembly (Emscripten / WebGL2)** as the primary platform and **native desktop (Windows/Linux/macOS)** for rapid debugging.

- **Language & Standards:** C++17 (`-Wall -Wextra -Werror` in CI), formatted with `clang-format`, no exceptions in runtime paths (errors returned via `std::optional` / `Result<T>`).
- **Graphics API:** OpenGL ES 3.0 / WebGL2 shader pipeline (OpenGL 3.3 Core compatible on desktop). Fixed-function GL (`glBegin/glEnd`, display lists, `GL_QUADS`, GLU, GLUT, `LEGACY_GL_EMULATION`) is strictly prohibited.
- **Pixel-Art Pipeline:** Internal offscreen FBO at **320x180** with **GL_NEAREST** filtering, integer upscaling with letterbox/pillarbox bars, 32-color palette (`assets/data/palette.json`), 32x32 texture atlases, and 3–4 band cel-shaded directional lighting + per-map fog.
- **Strict Layer Isolation:** `src/core/` is pure, deterministic C++17 with **zero** GL, SDL2, or Emscripten headers and no wall-clock reads (uses seeded PRNG).
- **Zero Per-Frame Allocations:** Pre-allocated pools for projectiles, particles, enemies, and persistent GL buffers/VAOs (no per-frame heap churn or GL object creation).
- **Single-Threaded:** No pthreads/SharedArrayBuffer so web builds deploy without COOP/COEP headers.
- **Data-Driven:** Maps, palette, enemies, tuning, weapons, and SFX manifests load from `assets/` via a centralized `asset_path()` resolver.

## 2. Module Layers & Frame Flow

```
  platform/ (SDL2 window, Emscripten main loop, input polling, miniaudio, IDBFS/file save)
      │  builds InputState
      ▼
  core/     (math, rng, sim, flight, weapons, ai, collision, mission — pure C++17)
      │  advances N fixed 1/60 s steps (accumulator, max 5 catch-up steps)
      ▼
  game/     (app state machine, HUD layout, menus, snapshot generation + pt-BR string table)
      │  produces RenderSnapshot (with alpha interpolation)
      ▼
  render/   (GLES3/GL3.3 shaders, VBO/VAO meshes, 320x180 FBO, terrain chunks, sprites, text)

  content/  (map_loader, asset_manager, schema validation — bridges assets/ to core & render)
```

## 3. Tech Stack
- **Build:** CMake + `CMakePresets.json` (`native-debug`, `native-release`, `web-release`), Ninja generator.
- **Platform/Window/Input:** SDL2 (`-sUSE_SDL=2` on Emscripten; system or pinned FetchContent on native).
- **Math / Images / JSON / Audio / Tests:** `glm`, `stb_image`, `nlohmann/json`, `miniaudio`, `doctest` (pinned in `external/`).
- **Desktop GL Loader:** `glad` (GL 3.3 Core) for native builds; WebGL2 / GLES3 directly on Emscripten.

## 4. Legacy Helicopter Parts Inventory (`legacy/Files/main_utf8.cpp`)
The legacy model spans ~5.0 units in length and decomposes into 10 low-poly primitive groups (to be generated procedurally as static VBOs and mapped to `assets/textures/vehicle_atlas.json`):

1. **Tail Boom (`draw`):** Tapered cylinder (`r = 0.25..0.40`, len `5.0`) + rear rounded cap.
2. **Fuselage Core (`Circlebody`):** Scaled ellipsoid (`r = 1.0`, scale `1.0 x 1.0 x 2.0`).
3. **Cockpit Canopy (`internCabine`, `desenhaCabine`):** Inner frame shell + outer tinted canopy dome.
4. **Rotor Mast & Cowling (`desenhaCone`, `propellers` hub):** Stepped engine/mast cones (`r = 0.6 -> 0.0`, `0.5 -> 0.7`) and multi-tier hub cylinders.
5. **Main Rotor (`propellers`):** 4 orthogonal rectangular blades rotating around the vertical mast axis.
6. **Vertical Tail Fin (`desenhaCauda`):** Angled trapezoidal fin mounted at the rear tail boom.
7. **Tail Anti-Torque Rotor (`miniPropellers`):** 2 crossed rectangular blades + conical hub on the tail side (`+X`).
8. **Landing Skids (`baseHelicoper`):** Left/right skid rails (`len = 4.0` scaled `0.5`), 4 angled vertical struts (±20°), and 4 diagonal cross-bars (±55°).
9. **Nose Machine Gun (`Gun`):** Rectangular turret base + dual coaxial barrels (`r = 0.05` and `0.02`, len `0.7`).
10. **Weapon Pylons & Missiles (`Missiles`):** Left/right stub wings/pylons + 4 missile bodies (`r = 0.19`, len `1.0`) with nose cones (`r = 0.001..0.20`, len `0.4`).
