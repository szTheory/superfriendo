# Explicit, project-local wasi-sdk 27.0 cross toolchain.
# Pass -DSUPERFRIENDO_WASI_SDK=<repo>/.tools/wasi-sdk-27.0; this file never discovers,
# downloads, or installs a compiler and never runs a target executable.
if(CMAKE_VERSION VERSION_LESS 3.31)
  message(FATAL_ERROR "superfriendo: wasm32-wasip1 requires CMake 3.31 or newer (WASI platform support)")
endif()

set(CMAKE_SYSTEM_NAME WASI)
set(CMAKE_SYSTEM_PROCESSOR wasm32)

get_filename_component(_superfriendo_repo_root "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
set(_superfriendo_expected_sdk "${_superfriendo_repo_root}/.tools/wasi-sdk-27.0")
if(NOT DEFINED SUPERFRIENDO_WASI_SDK OR SUPERFRIENDO_WASI_SDK STREQUAL "")
  message(FATAL_ERROR "superfriendo: pass the exact project-local SDK with -DSUPERFRIENDO_WASI_SDK=${_superfriendo_expected_sdk}")
endif()
get_filename_component(_superfriendo_requested_sdk "${SUPERFRIENDO_WASI_SDK}" REALPATH BASE_DIR "${_superfriendo_repo_root}")
if(NOT _superfriendo_requested_sdk STREQUAL _superfriendo_expected_sdk)
  message(FATAL_ERROR "superfriendo: SUPERFRIENDO_WASI_SDK must resolve to the approved project-local path ${_superfriendo_expected_sdk}")
endif()

set(_superfriendo_wasi_clang "${_superfriendo_expected_sdk}/bin/clang")
set(_superfriendo_wasi_linker "${_superfriendo_expected_sdk}/bin/wasm-ld")
set(_superfriendo_wasi_sysroot "${_superfriendo_expected_sdk}/share/wasi-sysroot")
execute_process(COMMAND /bin/bash "${_superfriendo_repo_root}/scripts/wasm-toolchain.sh" --validate-installed
  RESULT_VARIABLE _superfriendo_sdk_validation
  OUTPUT_VARIABLE _superfriendo_sdk_validation_output ERROR_VARIABLE _superfriendo_sdk_validation_error)
if(NOT _superfriendo_sdk_validation EQUAL 0)
  message(FATAL_ERROR "superfriendo: SDK authority/provenance validation refused before compiler selection: ${_superfriendo_sdk_validation_error}")
endif()

set(CMAKE_C_COMPILER "${_superfriendo_wasi_clang}" CACHE FILEPATH "Pinned local WASI SDK clang")
set(CMAKE_C_COMPILER_TARGET wasm32-wasip1)
set(CMAKE_SYSROOT "${_superfriendo_wasi_sysroot}")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES SUPERFRIENDO_WASI_SDK)
# The project keeps the installed superfriendo-run name extensionless so package self-validation
# and guest argv0 use the same path on native and WASI; Wasmtime loads by module bytes.
set(CMAKE_EXECUTABLE_SUFFIX ".wasm")
set(CMAKE_FIND_ROOT_PATH "${_superfriendo_wasi_sysroot}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
