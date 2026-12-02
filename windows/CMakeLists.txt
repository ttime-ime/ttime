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
  common/KeyMap.cpp
  common/LatinLayouts.cpp
  common/DebugLog.cpp
  common/Json.cpp
  common/I18n.cpp
  common/UpdateLogic.cpp
  common/PanelChrome.cpp
  common/ConvertLogic.cpp
)
target_include_directories(ttime_win_common PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/common
  ${TTIME_FFI_INCLUDE}
)
target_compile_definitions(ttime_win_common PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(ttime_win_common PRIVATE /utf-8 /W4 /EHsc)
target_link_libraries(ttime_win_common PUBLIC advapi32 user32 gdi32 dwmapi windowscodecs)

# WebView2 SDK (NuGet) for TTime.exe --dictionary. Evergreen runtime is assumed installed.
set(TTIME_WEBVIEW2_VERSION "1.0.2903.40")
set(TTIME_WEBVIEW2_ROOT "${CMAKE_BINARY_DIR}/_deps/webview2-${TTIME_WEBVIEW2_VERSION}")
set(TTIME_WEBVIEW2_HEADER "${TTIME_WEBVIEW2_ROOT}/build/native/include/WebView2.h")
if(NOT EXISTS "${TTIME_WEBVIEW2_HEADER}")
  set(_ttime_wv2_nupkg "${CMAKE_BINARY_DIR}/_deps/Microsoft.Web.WebView2.${TTIME_WEBVIEW2_VERSION}.nupkg")
  message(STATUS "Downloading Microsoft.Web.WebView2 ${TTIME_WEBVIEW2_VERSION}")
  file(DOWNLOAD
    "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${TTIME_WEBVIEW2_VERSION}"
    "${_ttime_wv2_nupkg}"
    SHOW_PROGRESS
    STATUS _ttime_wv2_status
  )
  list(GET _ttime_wv2_status 0 _ttime_wv2_code)
  if(NOT _ttime_wv2_code EQUAL 0)
    message(FATAL_ERROR "Failed to download WebView2 SDK: ${_ttime_wv2_status}")
  endif()
  file(ARCHIVE_EXTRACT INPUT "${_ttime_wv2_nupkg}" DESTINATION "${TTIME_WEBVIEW2_ROOT}")
endif()
if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "ARM64")
  set(TTIME_WEBVIEW2_ARCH "arm64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(TTIME_WEBVIEW2_ARCH "x86")
else()
  set(TTIME_WEBVIEW2_ARCH "x64")
endif()
set(TTIME_WEBVIEW2_LIB
  "${TTIME_WEBVIEW2_ROOT}/build/native/${TTIME_WEBVIEW2_ARCH}/WebView2Loader.dll.lib")
set(TTIME_WEBVIEW2_DLL
  "${TTIME_WEBVIEW2_ROOT}/runtimes/win-${TTIME_WEBVIEW2_ARCH}/native/WebView2Loader.dll")
if(NOT EXISTS "${TTIME_WEBVIEW2_LIB}")
  message(FATAL_ERROR "WebView2 import lib missing: ${TTIME_WEBVIEW2_LIB}")
endif()
if(NOT EXISTS "${TTIME_WEBVIEW2_DLL}")
  message(FATAL_ERROR "WebView2Loader.dll missing: ${TTIME_WEBVIEW2_DLL}")
endif()

add_subdirectory(tsf)
add_subdirectory(settings)

# Console shell tests (issue #5). Run by scripts/build-windows-tsf.ps1 after the build.
separate_arguments(_ttime_native_libs_tests NATIVE_COMMAND "${TTIME_NATIVE_LIBS}")
add_executable(TTimeShellTests
  tests/main.cpp
  tests/SanskritLexiconStub.cpp
  tsf/src/ComposerHost.cpp
)
target_include_directories(TTimeShellTests PRIVATE
  ${TTIME_FFI_INCLUDE}
  ${CMAKE_CURRENT_SOURCE_DIR}/common
  ${CMAKE_CURRENT_SOURCE_DIR}/tsf/src
)
target_compile_definitions(TTimeShellTests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(TTimeShellTests PRIVATE /utf-8 /W4 /EHsc)
target_link_libraries(TTimeShellTests PRIVATE
  ttime_win_common
  "${TTIME_FFI_LIB}"
  ole32
  user32
  advapi32
  ${_ttime_native_libs_tests}
)
