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

add_compile_options(-Wall -Wextra)

# Drawing data and cairo rendering, kept free of GTK so tests can use them.
add_library(studio_core STATIC src/shot.c src/camera.c src/fill.c src/shot_file.c src/render.c src/strip.c src/xsheet.c)
target_include_directories(studio_core PUBLIC src)
target_link_libraries(studio_core PUBLIC PkgConfig::GLIB PkgConfig::CAIRO m)

add_executable(animation-studio src/main.c)
target_link_libraries(animation-studio PRIVATE studio_core PkgConfig::GTK3)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_core tests/test_core.c)
  target_link_libraries(test_core PRIVATE studio_core)
  add_test(NAME core COMMAND test_core)

  add_executable(test_shot_file tests/test_shot_file.c)
  target_link_libraries(test_shot_file PRIVATE studio_core)
  add_test(NAME shot_file COMMAND test_shot_file)
endif()
