include(FetchContent)

# Header-only / vendorized libraries in external/ (SYSTEM includes suppress third-party warnings)
add_library(h3d_glm INTERFACE)
target_include_directories(h3d_glm SYSTEM INTERFACE "${CMAKE_SOURCE_DIR}/external/glm")

add_library(h3d_json INTERFACE)
target_include_directories(h3d_json SYSTEM INTERFACE "${CMAKE_SOURCE_DIR}/external")

add_library(h3d_stb STATIC "${CMAKE_SOURCE_DIR}/external/stb/stb_image_impl.c")
target_include_directories(h3d_stb SYSTEM PUBLIC "${CMAKE_SOURCE_DIR}/external/stb")

add_library(h3d_miniaudio STATIC "${CMAKE_SOURCE_DIR}/external/miniaudio/miniaudio_impl.c")
target_include_directories(h3d_miniaudio SYSTEM PUBLIC "${CMAKE_SOURCE_DIR}/external/miniaudio")
if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
  find_package(Threads REQUIRED)
  target_link_libraries(h3d_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
elseif(APPLE)
  find_library(COREAUDIO_LIB CoreAudio)
  find_library(AUDIOTOOLBOX_LIB AudioToolbox)
  find_library(COREFOUNDATION_LIB CoreFoundation)
  target_link_libraries(h3d_miniaudio PUBLIC ${COREAUDIO_LIB} ${AUDIOTOOLBOX_LIB} ${COREFOUNDATION_LIB})
endif()

add_library(h3d_doctest INTERFACE)
target_include_directories(h3d_doctest SYSTEM INTERFACE "${CMAKE_SOURCE_DIR}/external/doctest")

if(EMSCRIPTEN)
  add_library(h3d_sdl2 INTERFACE)
  target_compile_options(h3d_sdl2 INTERFACE "SHELL:-sUSE_SDL=2")
  target_link_options(h3d_sdl2 INTERFACE "SHELL:-sUSE_SDL=2")
else()
  # Desktop OpenGL 3.3 Core loader
  add_library(h3d_glad STATIC "${CMAKE_SOURCE_DIR}/external/glad/src/gl.c")
  target_include_directories(h3d_glad SYSTEM PUBLIC "${CMAKE_SOURCE_DIR}/external/glad/include")
  if(UNIX AND NOT APPLE)
    target_link_libraries(h3d_glad PRIVATE ${CMAKE_DL_LIBS})
  endif()

  # SDL2: prefer installed package (e.g. Linux CI), fall back to pinned FetchContent
  find_package(SDL2 CONFIG QUIET)
  if(TARGET SDL2::SDL2)
    add_library(h3d_sdl2 INTERFACE)
    if(TARGET SDL2::SDL2main)
      target_link_libraries(h3d_sdl2 INTERFACE SDL2::SDL2main SDL2::SDL2)
    else()
      target_link_libraries(h3d_sdl2 INTERFACE SDL2::SDL2)
    endif()
  else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
      SDL2
      URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.11/SDL2-2.30.11.zip
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(SDL2)
    add_library(h3d_sdl2 INTERFACE)
    if(TARGET SDL2::SDL2main)
      target_link_libraries(h3d_sdl2 INTERFACE SDL2::SDL2main SDL2::SDL2-static)
    else()
      target_link_libraries(h3d_sdl2 INTERFACE SDL2::SDL2-static)
    endif()
  endif()
endif()
