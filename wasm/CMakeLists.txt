cmake_minimum_required(VERSION 3.22)
project(ABDRSYS8_WASM LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(DEFINED ENV{ABDSHARED_CODE_DIR} AND NOT DEFINED ABDSHARED_CODE_DIR)
    set(ABDSHARED_CODE_DIR "$ENV{ABDSHARED_CODE_DIR}")
endif()
if(NOT DEFINED ABDSHARED_CODE_DIR OR "${ABDSHARED_CODE_DIR}" STREQUAL "")
    set(ABDSHARED_CODE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../ABDShared/Code")
endif()
get_filename_component(_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
include("${_root}/DspSources.cmake")
include("${ABDSHARED_CODE_DIR}/PluginWrapper/ABDRSynthTemplate.cmake")
abd_synth_template_wasm(
    TARGET abdrsys8_dsp
    ROOT_DIR "${_root}"
    ENGINE_LIB abdrsys8_wasm_engine
    SOURCES ${ABDRSYS8_ADAPTER_SOURCES}
    LINK_LIBS ABDShared::SynthCore ABDShared::DspCore ABDShared::DiagnosticProbe
    INITIAL_MEMORY 33554432
)
