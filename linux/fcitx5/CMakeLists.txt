cmake_minimum_required(VERSION 3.21)
if(NOT TTIME_VERSION)
  set(TTIME_VERSION 0.0.0)
endif()
project(fcitx5-ttime VERSION ${TTIME_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

include(GNUInstallDirs)

find_package(Fcitx5Core 5.1.12 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0 gio-2.0)
pkg_check_modules(JSONGLIB REQUIRED IMPORTED_TARGET json-glib-1.0)
# Helper process only (addon itself stays free of GTK):
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
pkg_check_modules(SOUP REQUIRED IMPORTED_TARGET libsoup-3.0)
pkg_check_modules(WEBKIT REQUIRED IMPORTED_TARGET webkitgtk-6.0)
pkg_check_modules(X11 IMPORTED_TARGET x11)

include("${FCITX_INSTALL_CMAKECONFIG_DIR}/Fcitx5Utils/Fcitx5CompilerSettings.cmake")

if(NOT TTIME_FFI_LIB)
  message(FATAL_ERROR "TTIME_FFI_LIB must point at libttime_ffi.a")
endif()
if(NOT TTIME_FFI_INCLUDE)
  message(FATAL_ERROR "TTIME_FFI_INCLUDE must point at crates/ttime-ffi/include")
endif()
if(NOT TTIME_LINUX_COMMON)
  set(TTIME_LINUX_COMMON "${CMAKE_CURRENT_SOURCE_DIR}/../common")
endif()
if(NOT TTIME_LINUX_UI)
  set(TTIME_LINUX_UI "${CMAKE_CURRENT_SOURCE_DIR}/../ui")
endif()

# --- fcitx5 addon (no GTK; talks to ttime-ui over a Unix socket) ---
add_library(ttime SHARED
  src/ttime_engine.cpp
  src/ui_bridge.cpp
  "${TTIME_LINUX_COMMON}/composer_host.c"
  "${TTIME_LINUX_COMMON}/lexicon_host.c"
  "${TTIME_LINUX_COMMON}/prefs.c"
  "${TTIME_LINUX_COMMON}/ui_ipc.c"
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

# --- ttime-ui helper (own process, own GLib/GTK main loop) ---
add_executable(ttime-ui
  ../ttime-ui/main.c
  "${TTIME_LINUX_COMMON}/ui_ipc.c"
  "${TTIME_LINUX_COMMON}/prefs.c"
  "${TTIME_LINUX_COMMON}/i18n.c"
  "${TTIME_LINUX_COMMON}/convert_cli.c"
  "${TTIME_LINUX_COMMON}/composer_host.c"
  "${TTIME_LINUX_COMMON}/lexicon_host.c"
  "${TTIME_LINUX_UI}/mode_toolbar.c"
  "${TTIME_LINUX_UI}/symbols_panel.c"
  "${TTIME_LINUX_UI}/stacker_panel.c"
  "${TTIME_LINUX_UI}/dictionary_panel.c"
  "${TTIME_LINUX_UI}/convert_window.c"
  "${TTIME_LINUX_UI}/navigator.c"
  "${TTIME_LINUX_UI}/panel_theme.c"
  "${TTIME_LINUX_UI}/panel_palette.c"
)
target_include_directories(ttime-ui PRIVATE
  "${TTIME_FFI_INCLUDE}"
  "${TTIME_LINUX_COMMON}"
  "${TTIME_LINUX_UI}"
)
target_link_libraries(ttime-ui PRIVATE
  PkgConfig::GLIB
  PkgConfig::JSONGLIB
  PkgConfig::GTK4
  PkgConfig::SOUP
  PkgConfig::WEBKIT
  "${TTIME_FFI_LIB}"
  ${CMAKE_DL_LIBS}
  m
  pthread
)
if(X11_FOUND)
  target_link_libraries(ttime-ui PRIVATE PkgConfig::X11)
endif()
if(TTIME_FFI_NATIVE_LIBS)
  target_link_libraries(ttime-ui PRIVATE ${_native})
endif()

install(TARGETS ttime-ui DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}")
