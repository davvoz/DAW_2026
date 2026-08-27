cmake_minimum_required(VERSION 3.25)

project(DAW_2026 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

option(DAW_BUILD_TESTS "Build unit tests" ON)
option(DAW_BUILD_GUI_DEBUG "Build the ad-hoc ImGui debug/status tool (not the real GUI - that's Fase 14)" ON)
option(DAW_ENABLE_VST3 "Fetch the VST3 SDK and build the VST3 plugin host adapter (Fase 10)" ON)

include(CompilerWarnings)
include(Dependencies)

add_subdirectory(src)

if (DAW_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if (DAW_BUILD_GUI_DEBUG)
  add_subdirectory(tools)
endif()
