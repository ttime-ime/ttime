# T-Time companion app (GUI). WINDOWS subsystem so it behaves like a normal
# Start Menu / future Store package entry; --get/--set still work via AllocConsole.
add_executable(TTime WIN32
  main.cpp
  SettingsWindow.cpp
  Updater.cpp
  TTime.rc
  ../toolbar/ToolbarHost.cpp
  ../dictionary/DictionaryHost.cpp
)

target_include_directories(TTime PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../toolbar
  ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
  ${CMAKE_CURRENT_SOURCE_DIR}/../common
  ${CMAKE_BINARY_DIR}/generated
  "${TTIME_WEBVIEW2_ROOT}/build/native/include"
)

target_compile_definitions(TTime PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
)
target_compile_options(TTime PRIVATE /utf-8 /W4 /EHsc)

target_link_libraries(TTime PRIVATE
  ttime_win_common
  user32
  gdi32
  comctl32
  shell32
  advapi32
  windowscodecs
  ole32
  oleaut32
  uuid
  version
  "${TTIME_WEBVIEW2_LIB}"
  # The updater (Updater.cpp): HTTPS, SHA-256, Authenticode, Windows Installer, and
  # the console user's session.
  winhttp
  bcrypt
  wintrust
  crypt32
  msi
  wtsapi32
)

set_target_properties(TTime PROPERTIES
  OUTPUT_NAME "TTime"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

# Ship WebView2Loader.dll next to TTime.exe (Evergreen runtime is separate).
add_custom_command(TARGET TTime POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${TTIME_WEBVIEW2_DLL}"
    "$<TARGET_FILE_DIR:TTime>/WebView2Loader.dll"
  COMMENT "Copy WebView2Loader.dll beside TTime.exe"
)
