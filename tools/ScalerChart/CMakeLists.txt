cmake_minimum_required(VERSION 3.16)
project(ScalerChart LANGUAGES CXX VERSION 1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(ScalerChart SHARED
  src/chart.cpp
  src/analyze.cpp
  src/report.cpp
  src/overlay.cpp
  src/avs_plugin.cpp
  src/vs_plugin.cpp
)
target_include_directories(ScalerChart PRIVATE src third_party/avisynth third_party/vapoursynth)
set_target_properties(ScalerChart PROPERTIES PREFIX "")

# The chart must be bit-exact: no fused multiply-add, no reassociation.
if(MSVC)
  target_compile_options(ScalerChart PRIVATE /W4 /fp:precise /utf-8 /permissive-)
  target_compile_definitions(ScalerChart PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  set_property(TARGET ScalerChart PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
  target_compile_options(ScalerChart PRIVATE -Wall -Wextra -ffp-contract=off -fno-fast-math)
endif()
