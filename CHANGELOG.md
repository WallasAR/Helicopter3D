# Changelog

## [phase-0] - 2026-12-07
- Archived original legacy repository in `legacy/` (with UTF-8 copy `legacy/Files/main_utf8.cpp`).
- Imported and validated official `helicopter3d_assets_v2` assets into `assets/`, `docs/`, and `tools/`.
- Added `docs/ARCHITECTURE.md`, `docs/DECISIONS.md`, and `docs/ASSETS_IMPORT.md`.
- Set up CMake + Ninja presets (`native-debug`, `native-release`, `web-release`) with vendorized dependencies in `external/`.
- Implemented Phase 0 cross-platform SDL2 + GLES3/GL3.3 shader triangle, fixed-timestep core clock, unit tests (`doctest`), responsive `web/shell.html` with audio unlock, and GitHub Actions CI.
