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
  src/ToolbarClient.cpp
  src/DictionaryClient.cpp
  src/SymbolsPanel.cpp
  src/StackerPanel.cpp
  TTimeTSF.def
)

target_include_directories(TTimeTSF PRIVATE
  ${TTIME_FFI_INCLUDE}
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/../common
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
# One DLL per architecture, named so they can sit side by side in one folder:
# TTimeTSF32 (x86, for 32-bit apps), TTimeTSF (x64) and TTimeTSFArm64 (ARM64). On ARM64
# machines TTimeTSF64X.dll (an ARM64X forwarder, scripts/build-windows-tip-forwarder.ps1)
# sends x64 apps to TTimeTSF and ARM64 apps to TTimeTSFArm64.
if(NOT TTIME_TIP_NAME)
  set(TTIME_TIP_NAME "TTimeTSF")
endif()
set_target_properties(TTimeTSF PROPERTIES
  OUTPUT_NAME "${TTIME_TIP_NAME}"
  RUNTIME_OUTPUT_DIRECTORY "${_ttime_dll_dir}"
  LIBRARY_OUTPUT_DIRECTORY "${_ttime_dll_dir}"
  ARCHIVE_OUTPUT_DIRECTORY "${_ttime_dll_dir}"
)
