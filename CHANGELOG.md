# Changelog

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
