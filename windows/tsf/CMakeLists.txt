# Expected from the parent build:
#   TTIME_FFI_LIB, TTIME_FFI_INCLUDE, TTIME_NATIVE_LIBS
# Plus ttime_win_common from windows/CMakeLists.txt.

add_library(TTimeTSF SHARED
  src/DllMain.cpp
  src/ClassFactory.cpp
  src/Register.cpp
  src/Globals.cpp
  src/Guids.cpp
  src/ComposerHost.cpp
  src/TextService.cpp
  src/EditSessions.cpp
  src/DisplayAttribute.cpp
  src/SanskritLexicon.cpp
  src/SuggestionPanel.cpp
  src/AccentPanel.cpp
  src/ModeToolbar.cpp
  src/SymbolsPanel.cpp
  src/StackerPanel.cpp
  TTimeTSF.def
)

target_include_directories(TTimeTSF PRIVATE
  ${TTIME_FFI_INCLUDE}
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(TTimeTSF PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(TTimeTSF PRIVATE /utf-8 /W4 /EHsc)

separate_arguments(_ttime_native_libs NATIVE_COMMAND "${TTIME_NATIVE_LIBS}")

target_link_libraries(TTimeTSF PRIVATE
  ttime_win_common
  "${TTIME_FFI_LIB}"
  ole32
  oleaut32
  uuid
  user32
  advapi32
  shell32
  ${_ttime_native_libs}
)

# Stamp a new output folder each configure so a locked prior DLL does not block the link.
string(TIMESTAMP _ttime_dll_stamp "%Y%m%d%H%M%S")
set(_ttime_dll_dir "${CMAKE_BINARY_DIR}/tip-${_ttime_dll_stamp}")
set_target_properties(TTimeTSF PROPERTIES
  OUTPUT_NAME "TTimeTSF"
  RUNTIME_OUTPUT_DIRECTORY "${_ttime_dll_dir}"
  LIBRARY_OUTPUT_DIRECTORY "${_ttime_dll_dir}"
  ARCHIVE_OUTPUT_DIRECTORY "${_ttime_dll_dir}"
)
