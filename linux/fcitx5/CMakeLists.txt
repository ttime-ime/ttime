cmake_minimum_required(VERSION 3.21)
# scripts/build-linux-fcitx5.sh passes the version from Cargo.toml (0.0.0 placeholder otherwise).
if(NOT TTIME_VERSION)
  set(TTIME_VERSION 0.0.0)
endif()
project(fcitx5-ttime VERSION ${TTIME_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

find_package(Fcitx5Core REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0 gio-2.0)
pkg_check_modules(JSONGLIB REQUIRED IMPORTED_TARGET json-glib-1.0)

include("${FCITX_INSTALL_CMAKECONFIG_DIR}/Fcitx5Utils/Fcitx5CompilerSettings.cmake")

if(NOT TTIME_FFI_LIB)
  message(FATAL_ERROR "TTIME_FFI_LIB must point at libttime_ffi.a (set by scripts/build-linux-fcitx5.sh)")
endif()
if(NOT TTIME_FFI_INCLUDE)
  message(FATAL_ERROR "TTIME_FFI_INCLUDE must point at crates/ttime-ffi/include")
endif()
if(NOT TTIME_LINUX_COMMON)
  set(TTIME_LINUX_COMMON "${CMAKE_CURRENT_SOURCE_DIR}/../common")
endif()

add_library(ttime SHARED
  src/ttime_engine.cpp
  "${TTIME_LINUX_COMMON}/composer_host.c"
  "${TTIME_LINUX_COMMON}/lexicon_host.c"
  "${TTIME_LINUX_COMMON}/prefs.c"
)
set_target_properties(ttime PROPERTIES PREFIX "" OUTPUT_NAME "ttime")
target_include_directories(ttime PRIVATE
  "${TTIME_FFI_INCLUDE}"
  "${TTIME_LINUX_COMMON}"
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(ttime PRIVATE
  Fcitx5::Core
  PkgConfig::GLIB
  PkgConfig::JSONGLIB
  "${TTIME_FFI_LIB}"
  ${CMAKE_DL_LIBS}
  m
  pthread
)

# Rust staticlib may need extra system libs (openssl, etc.).
if(TTIME_FFI_NATIVE_LIBS)
  separate_arguments(_native UNIX_COMMAND "${TTIME_FFI_NATIVE_LIBS}")
  target_link_libraries(ttime PRIVATE ${_native})
endif()

install(TARGETS ttime DESTINATION "${FCITX_INSTALL_LIBDIR}/fcitx5")

configure_file(ttime-addon.conf.in ttime-addon.conf @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/ttime-addon.conf"
        RENAME ttime.conf
        DESTINATION "${FCITX_INSTALL_PKGDATADIR}/addon")

configure_file(ttime-im.conf.in ttime.conf @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/ttime.conf"
        DESTINATION "${FCITX_INSTALL_PKGDATADIR}/inputmethod")
