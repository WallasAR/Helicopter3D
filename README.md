# Helicopter3D Remaster

Modern C++17 / OpenGL ES 3.0 (WebGL2) remaster of Helicopter3D, built with SDL2, glm, miniaudio, stb_image, and nlohmann/json.

## Build & Run

### Native (Desktop)
Prerequisites: CMake >= 3.21, Ninja, C++17 compiler (MSVC 2019+, GCC, or Clang), SDL2 (optional on Linux/macOS; fetched automatically via CMake if missing).

```bash
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
./build/native-debug/helicopter3d
```

### WebAssembly (Emscripten)
Prerequisites: [Emscripten SDK (`emsdk`)](https://emscripten.org/) activated in your shell (`EMSDK` env var set), CMake >= 3.21, Ninja.

```bash
cmake --preset web-release
cmake --build --preset web-release
python3 -m http.server --directory dist 8080
```

Open `http://localhost:8080` in a browser and click **Clique para começar** to unlock WebAudio and view the WebGL2 scene.

## Asset & Map Validation

```bash
python3 tools/validate/validate_assets.py assets
python3 tools/validate/validate_map.py assets/maps/teste_01 assets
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
