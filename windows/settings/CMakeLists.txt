# T-Time companion app (GUI). WINDOWS subsystem so it behaves like a normal
# Start Menu / future Store package entry; --get/--set still work via AllocConsole.
add_executable(TTime WIN32
  main.cpp
  SettingsWindow.cpp
  Updater.cpp
  TTime.rc
  ../toolbar/ToolbarHost.cpp
)

target_include_directories(TTime PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../toolbar
  ${CMAKE_CURRENT_SOURCE_DIR}/../common
  ${CMAKE_BINARY_DIR}/generated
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
