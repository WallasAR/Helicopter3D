cmake_minimum_required(VERSION 3.21)
project(Helicopter3D LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Dependencies)

# 1. Pure simulation core (NO GL, SDL2, or Emscripten headers allowed)
add_library(h3d_core STATIC
  src/core/collision/world_collision.cpp
  src/core/combat/combat.cpp
  src/core/flight/chase_camera.cpp
  src/core/flight/helicopter.cpp
  src/core/input/touch_controls.cpp
  src/core/meta/profile.cpp
  src/core/mission/mission.cpp
  src/core/mission/survivor.cpp
  src/core/mission/tower_defense.cpp
  src/core/sim/clock.cpp
  src/core/sim/particles.cpp
  src/core/world/helipad.cpp
  src/core/world/terrain.cpp
)
target_include_directories(h3d_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(h3d_core PUBLIC h3d_glm)
h3d_apply_warnings(h3d_core)

# 2. Content & asset loading
add_library(h3d_content STATIC
  src/content/asset_path.cpp
  src/content/atlas_loader.cpp
  src/content/enemy_loader.cpp
  src/content/map_loader.cpp
  src/content/profile_storage.cpp
  src/content/tuning_loader.cpp
)
target_include_directories(h3d_content PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(h3d_content PUBLIC h3d_core h3d_json h3d_stb)
h3d_apply_warnings(h3d_content)

# 3. Renderer (GLES 3.0 / WebGL2 / Desktop GL 3.3 Core)
add_library(h3d_render STATIC
  src/render/combat_renderer.cpp
  src/render/fbo.cpp
  src/render/heli_model.cpp
  src/render/hud_overlay.cpp
  src/render/menu_renderer.cpp
  src/render/mesh.cpp
  src/render/mesh_gen.cpp
  src/render/mission_renderer.cpp
  src/render/shader.cpp
  src/render/sky.cpp
  src/render/sprites.cpp
  src/render/terrain.cpp
  src/render/text.cpp
  src/render/texture.cpp
  src/render/world_props.cpp
  src/render/renderer.cpp
)
target_include_directories(h3d_render PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(h3d_render PUBLIC h3d_core h3d_content h3d_glm h3d_stb)
if(NOT EMSCRIPTEN)
  target_link_libraries(h3d_render PUBLIC h3d_glad)
endif()
h3d_apply_warnings(h3d_render)

# 4. Platform abstraction (SDL2, main loop, audio, storage)
add_library(h3d_platform STATIC
  src/audio/audio_system.cpp
  src/platform/platform.cpp
)
target_include_directories(h3d_platform PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(h3d_platform PUBLIC h3d_core h3d_content h3d_miniaudio h3d_sdl2)
if(NOT EMSCRIPTEN)
  target_link_libraries(h3d_platform PUBLIC h3d_glad)
endif()
h3d_apply_warnings(h3d_platform)

# 5. Game orchestration
add_library(h3d_game STATIC
  src/game/app.cpp
)
target_include_directories(h3d_game PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(h3d_game PUBLIC h3d_core h3d_content h3d_render h3d_platform)
h3d_apply_warnings(h3d_game)

# 6. Executable
add_executable(helicopter3d
  src/game/main.cpp
)
target_link_libraries(helicopter3d PRIVATE h3d_game)
h3d_apply_warnings(helicopter3d)

if(EMSCRIPTEN)
  set_target_properties(helicopter3d PROPERTIES
    OUTPUT_NAME "index"
    SUFFIX ".html"
  )
  target_link_options(helicopter3d PRIVATE
    "SHELL:--shell-file ${CMAKE_SOURCE_DIR}/web/shell.html"
    "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/assets@/assets"
    "SHELL:-sUSE_SDL=2"
    "SHELL:-sUSE_WEBGL2=1"
    "SHELL:-sFULL_ES3=1"
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sINITIAL_MEMORY=33554432"
    "SHELL:-sSTACK_SIZE=262144"
    "SHELL:-sASSERTIONS=0"
    "SHELL:-lidbfs.js"
    "SHELL:-sEXPORTED_FUNCTIONS=['_main','_h3d_unlock_audio','_h3d_on_idbfs_ready']"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=['ccall','HEAPF32']"
  )
  add_custom_command(TARGET helicopter3d POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/dist"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE_DIR:helicopter3d>/index.html"
      "$<TARGET_FILE_DIR:helicopter3d>/index.js"
      "$<TARGET_FILE_DIR:helicopter3d>/index.wasm"
      "$<TARGET_FILE_DIR:helicopter3d>/index.data"
      "${CMAKE_SOURCE_DIR}/dist/"
    COMMENT "Packaging web build artifacts into dist/"
  )
else()
  add_custom_command(TARGET helicopter3d POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_SOURCE_DIR}/assets"
      "$<TARGET_FILE_DIR:helicopter3d>/assets"
    COMMENT "Copying runtime assets next to native executable"
  )

  include(CTest)
  if(BUILD_TESTING)
    add_executable(h3d_tests
      tests/test_core.cpp
      src/render/mesh_gen.cpp
    )
    target_link_libraries(h3d_tests PRIVATE h3d_core h3d_content h3d_glm h3d_doctest)
    target_compile_definitions(h3d_tests PRIVATE H3D_TEST_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
    h3d_apply_warnings(h3d_tests)
    add_test(NAME core_tests COMMAND h3d_tests)
  endif()
endif()
