# Explicit, project-local wasi-sdk 27.0 cross toolchain.
# Pass -DXKQ_WASI_SDK=<repo>/.tools/wasi-sdk-27.0; this file never discovers,
# downloads, or installs a compiler and never runs a target executable.
if(CMAKE_VERSION VERSION_LESS 3.31)
  message(FATAL_ERROR "xkq: wasm32-wasip1 requires CMake 3.31 or newer (WASI platform support)")
endif()

set(CMAKE_SYSTEM_NAME WASI)
set(CMAKE_SYSTEM_PROCESSOR wasm32)

get_filename_component(_xkq_repo_root "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
set(_xkq_expected_sdk "${_xkq_repo_root}/.tools/wasi-sdk-27.0")
if(NOT DEFINED XKQ_WASI_SDK OR XKQ_WASI_SDK STREQUAL "")
  message(FATAL_ERROR "xkq: pass the exact project-local SDK with -DXKQ_WASI_SDK=${_xkq_expected_sdk}")
endif()
get_filename_component(_xkq_requested_sdk "${XKQ_WASI_SDK}" REALPATH BASE_DIR "${_xkq_repo_root}")
if(NOT _xkq_requested_sdk STREQUAL _xkq_expected_sdk)
  message(FATAL_ERROR "xkq: XKQ_WASI_SDK must resolve to the approved project-local path ${_xkq_expected_sdk}")
endif()

set(_xkq_wasi_clang "${_xkq_expected_sdk}/bin/clang")
set(_xkq_wasi_linker "${_xkq_expected_sdk}/bin/wasm-ld")
set(_xkq_wasi_sysroot "${_xkq_expected_sdk}/share/wasi-sysroot")
if(NOT EXISTS "${_xkq_wasi_clang}" OR IS_DIRECTORY "${_xkq_wasi_clang}" OR IS_SYMLINK "${_xkq_wasi_clang}" OR
   NOT EXISTS "${_xkq_wasi_linker}" OR IS_DIRECTORY "${_xkq_wasi_linker}" OR IS_SYMLINK "${_xkq_wasi_linker}" OR
   NOT IS_DIRECTORY "${_xkq_wasi_sysroot}" OR IS_SYMLINK "${_xkq_wasi_sysroot}" OR IS_SYMLINK "${_xkq_expected_sdk}")
  message(FATAL_ERROR "xkq: the exact local SDK compiler, wasm-ld, or WASI sysroot is missing; run scripts/wasm-toolchain.sh --preflight")
endif()

set(CMAKE_C_COMPILER "${_xkq_wasi_clang}" CACHE FILEPATH "Pinned local WASI SDK clang")
set(CMAKE_C_COMPILER_TARGET wasm32-wasip1)
set(CMAKE_SYSROOT "${_xkq_wasi_sysroot}")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES XKQ_WASI_SDK)
set(CMAKE_EXECUTABLE_SUFFIX ".wasm")
set(CMAKE_FIND_ROOT_PATH "${_xkq_wasi_sysroot}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
