# Console subsystem so --get/--set print in PowerShell; no-arg still opens the GUI.
add_executable(TTimeSettings
  main.cpp
  SettingsWindow.cpp
)

target_include_directories(TTimeSettings PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(TTimeSettings PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  TTIME_VERSION_STRING=L"0.1.0"
)
target_compile_options(TTimeSettings PRIVATE /utf-8 /W4 /EHsc)

target_link_libraries(TTimeSettings PRIVATE
  ttime_win_common
  user32
  gdi32
  comctl32
  shell32
  advapi32
)

set_target_properties(TTimeSettings PROPERTIES
  OUTPUT_NAME "TTimeSettings"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
