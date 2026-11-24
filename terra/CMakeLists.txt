cmake_minimum_required(VERSION 3.16)
# The game version lives here; cmake/package.cmake uses it to name the release archives.
project(TerraPrimordia VERSION 4.5.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# GLFW: either an installed package, or a static build pointed to by GLFW_ROOT
set(GLFW_ROOT "" CACHE PATH "Prefix of a GLFW install (contains include/ and lib/)")

add_executable(TerraPrimordia
  src/main.cpp src/render.cpp src/gl.cpp src/worldgen.cpp src/chunks.cpp src/species.cpp src/meshes.cpp
  src/plants_biome.cpp src/plants_trees.cpp src/plants_props.cpp src/plants_jungle.cpp src/plants_extra.cpp src/structures.cpp src/fauna.cpp
  src/creatures_extra.cpp src/creatures_sea.cpp src/creatures_land.cpp
  src/audio.cpp src/settings.cpp src/storm.cpp src/weather.cpp src/ui.cpp src/collision.cpp)
target_include_directories(TerraPrimordia PRIVATE src)
target_compile_definitions(TerraPrimordia PRIVATE TERRA_VERSION="${PROJECT_VERSION}")

if(MSVC)
  target_compile_options(TerraPrimordia PRIVATE /O2 /W3)
else()
  # -ffp-contract=off: no fused multiply-add, so world generation is bit-identical on every machine
  target_compile_options(TerraPrimordia PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter -ffp-contract=off)
endif()

if(GLFW_ROOT)
  if(NOT EXISTS ${GLFW_ROOT}/lib/libglfw3.a)
    message(FATAL_ERROR "No static GLFW in ${GLFW_ROOT}: run ./glfw.sh first")
  endif()
  target_include_directories(TerraPrimordia PRIVATE ${GLFW_ROOT}/include)
  if(WIN32)
    target_link_libraries(TerraPrimordia PRIVATE ${GLFW_ROOT}/lib/libglfw3.a gdi32 user32 shell32 opengl32)
  else()
    target_link_libraries(TerraPrimordia PRIVATE ${GLFW_ROOT}/lib/libglfw3.a dl pthread m)
    # Self-contained Linux binary: GLFW is linked in (it loads X11/Wayland/libGL at runtime with dlopen),
    # libstdc++ and libgcc are static, so only glibc and the system graphics stack are needed.
    target_link_options(TerraPrimordia PRIVATE -static-libgcc -static-libstdc++)
  endif()
else()
  find_package(glfw3 3.3 REQUIRED)
  target_link_libraries(TerraPrimordia PRIVATE glfw)
  if(NOT WIN32)
    target_link_libraries(TerraPrimordia PRIVATE dl m)
  endif()
endif()

find_package(Threads REQUIRED)
target_link_libraries(TerraPrimordia PRIVATE Threads::Threads)

if(WIN32)
  if(MINGW)
    # Fully static, windowed (no console) executable
    target_link_options(TerraPrimordia PRIVATE -static -static-libgcc -static-libstdc++ -mwindows -Wl,--stack,8388608)
  endif()
  set_target_properties(TerraPrimordia PROPERTIES WIN32_EXECUTABLE ON)
endif()

# Dev tools (not part of the game): cmake --build build-linux --target audiolevels worldstats
if(UNIX)
  add_executable(audiolevels EXCLUDE_FROM_ALL tools/audiolevels.cpp src/audio.cpp)
  add_executable(worldstats EXCLUDE_FROM_ALL tools/worldstats.cpp src/worldgen.cpp src/structures.cpp src/meshes.cpp)
  foreach(t audiolevels worldstats)
    target_include_directories(${t} PRIVATE src)
    target_compile_options(${t} PRIVATE -O2 -ffp-contract=off)
    target_link_libraries(${t} PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
  endforeach()
endif()

include(cmake/package.cmake)
