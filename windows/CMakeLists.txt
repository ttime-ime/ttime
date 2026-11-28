cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)
project(TTimeWindows LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The C runtime is linked in statically (/MT), as ttime-ffi's is (.cargo/config.toml):
# the text service is loaded into other programs and must not depend on a Visual C++
# Redistributable being installed, nor mix two runtimes.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT TTIME_FFI_LIB)
  message(FATAL_ERROR "TTIME_FFI_LIB is required (path to ttime_ffi.lib)")
endif()
if(NOT TTIME_FFI_INCLUDE)
  message(FATAL_ERROR "TTIME_FFI_INCLUDE is required (directory containing ttime.h)")
endif()

# The version is Cargo.toml's, passed in by scripts/build-windows-tsf.ps1.
if(NOT TTIME_VERSION OR NOT TTIME_VERSION_WIN)
  message(FATAL_ERROR "TTIME_VERSION and TTIME_VERSION_WIN are required (scripts/version.ps1)")
endif()
string(REPLACE "." "," TTIME_VERSION_COMMAS "${TTIME_VERSION_WIN}")
configure_file(ttime_version.h.in "${CMAKE_BINARY_DIR}/generated/ttime_version.h" @ONLY)

add_library(ttime_win_common STATIC
  common/Settings.cpp
  common/LatinLayouts.cpp
  common/DebugLog.cpp
  common/Json.cpp
  common/UpdateLogic.cpp
)
target_include_directories(ttime_win_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/common)
target_compile_definitions(ttime_win_common PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(ttime_win_common PRIVATE /utf-8 /W4 /EHsc)
target_link_libraries(ttime_win_common PUBLIC advapi32 user32)

add_subdirectory(tsf)
add_subdirectory(settings)
