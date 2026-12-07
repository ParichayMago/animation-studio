cmake_minimum_required(VERSION 3.16)

# All build output belongs in build/ at the top of the project.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR
    "Don't build in the source tree. Use:\n"
    "  cmake -S . -B build && cmake --build build\n"
    "and delete the CMakeFiles/ folder this attempt left in the source tree.")
endif()

project(animation-studio VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
# Playing sound while scrubbing along a recording is optional: without PulseAudio's
# development files (libpulse-dev) the program is built without it.
pkg_check_modules(PULSE_SIMPLE IMPORTED_TARGET libpulse-simple)

add_compile_options(-Wall -Wextra)

# Drawing data and cairo rendering, kept free of GTK so tests can use them.
add_library(studio_core STATIC src/shot.c src/camera.c src/fill.c src/shot_file.c src/render.c src/strip.c src/xsheet.c src/sound.c src/scrub.c src/audio_loop.c)
target_include_directories(studio_core PUBLIC src)
target_link_libraries(studio_core PUBLIC PkgConfig::GLIB PkgConfig::CAIRO m)
find_package(Threads REQUIRED)
target_link_libraries(studio_core PUBLIC Threads::Threads)

add_executable(animation-studio src/main.c)
target_link_libraries(animation-studio PRIVATE studio_core PkgConfig::GTK3)
if(PULSE_SIMPLE_FOUND)
  target_sources(animation-studio PRIVATE src/audio_pulse.c)
  target_link_libraries(animation-studio PRIVATE PkgConfig::PULSE_SIMPLE)
else()
  message(STATUS "libpulse-simple not found: building without sound output")
  target_sources(animation-studio PRIVATE src/audio_none.c)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(test_core tests/test_core.c)
  target_link_libraries(test_core PRIVATE studio_core)
  add_test(NAME core COMMAND test_core)

  add_executable(test_shot_file tests/test_shot_file.c)
  target_link_libraries(test_shot_file PRIVATE studio_core)
  add_test(NAME shot_file COMMAND test_shot_file)

  add_executable(test_sound tests/test_sound.c)
  target_link_libraries(test_sound PRIVATE studio_core)
  add_test(NAME sound COMMAND test_sound)

  add_executable(test_scrub tests/test_scrub.c)
  target_link_libraries(test_scrub PRIVATE studio_core)
  add_test(NAME scrub COMMAND test_scrub)

  add_executable(test_audio_loop tests/test_audio_loop.c)
  target_link_libraries(test_audio_loop PRIVATE studio_core)
  add_test(NAME audio_loop COMMAND test_audio_loop)
endif()
