# Library build of the C17 skeleton core and facade (plan 01-04). The package installed by this file
# is consumed only through find_package(superfriendo CONFIG) from a MOVED prefix (consumer/CMakeLists.txt).
cmake_minimum_required(VERSION 3.25)
project(superfriendo C)

# glibc in strict -std=c17 hides POSIX declarations (realpath, lstat, fchmod) that macOS
# exposes by default. Enable them on non-Apple hosts without changing the language standard.
if(NOT APPLE)
  add_compile_definitions(_GNU_SOURCE)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(SUPERFRIENDO_BUILD_ID "" CACHE STRING "Build id compiled into installed consumers")
if(NOT SUPERFRIENDO_BUILD_ID)
  # Resolve bash portably. CMake's process view on Windows cannot execute the MSYS
  # path /bin/bash, so discover the Git-for-Windows bash through the Git install's
  # usr/bin (the pattern used by the sibling projects). macOS and Linux resolve
  # bash from PATH and the tree-hash helper's output is unchanged.
  set(_superfriendo_bash_paths "")
  if(CMAKE_HOST_WIN32)
    find_package(Git QUIET)
    if(Git_FOUND)
      get_filename_component(_superfriendo_git_bin "${GIT_EXECUTABLE}" DIRECTORY)
      set(_superfriendo_bash_paths "${_superfriendo_git_bin}/../usr/bin" "${_superfriendo_git_bin}/../../usr/bin")
    endif()
  endif()
  find_program(SUPERFRIENDO_BASH NAMES bash PATHS ${_superfriendo_bash_paths} REQUIRED)
  execute_process(COMMAND "${SUPERFRIENDO_BASH}" ${CMAKE_SOURCE_DIR}/scripts/tree-hash.sh
    RESULT_VARIABLE SUPERFRIENDO_TREE_HASH_RESULT OUTPUT_VARIABLE SUPERFRIENDO_TREE_HASH_OUTPUT
    ERROR_VARIABLE SUPERFRIENDO_TREE_HASH_ERROR OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT SUPERFRIENDO_TREE_HASH_RESULT EQUAL 0)
    message(FATAL_ERROR "superfriendo: cannot derive the default SUPERFRIENDO_BUILD_ID: ${SUPERFRIENDO_TREE_HASH_ERROR}")
  endif()
  string(REGEX MATCH "^[0-9a-fA-F]+" SUPERFRIENDO_TREE_HASH "${SUPERFRIENDO_TREE_HASH_OUTPUT}")
  string(LENGTH "${SUPERFRIENDO_TREE_HASH}" SUPERFRIENDO_TREE_HASH_LENGTH)
  if(SUPERFRIENDO_TREE_HASH_LENGTH LESS 16)
    message(FATAL_ERROR "superfriendo: tree-hash helper returned a short identity")
  endif()
  string(SUBSTRING "${SUPERFRIENDO_TREE_HASH}" 0 16 SUPERFRIENDO_BUILD_ID)
  set(SUPERFRIENDO_BUILD_ID "${SUPERFRIENDO_BUILD_ID}" CACHE STRING "Build id compiled into installed consumers" FORCE)
endif()

option(SUPERFRIENDO_SANITIZE "Build with AddressSanitizer and UBSan (test lane)" OFF)
# Probe builds only (checks/poison-differential.sh): the facade skips the block zeroing in superfriendo_create so
# allocator poison reaches the core's own init (D-37b). Production builds and every other row stay OFF (D-07).
# White-box core tests (plan 02-01): superfriendo-core-tests, later superfriendo-cpu-vectors. Never installed, never part of the
# package, and built only by scripts/lib/coretests.sh; OFF everywhere else so the install tree is unchanged.
option(SUPERFRIENDO_BUILD_TESTS "White-box core tests (superfriendo-core-tests, later superfriendo-cpu-vectors); never installed; built only by scripts/lib/coretests.sh" OFF)
option(SUPERFRIENDO_POISON_PROBE "Poison-probe build: the facade does not zero its state block" OFF)
# C17 is the only implementation behind the one header (gate G2: owner_decision=confirm-c17, 2026-11-09). The
# cache variable stays so a stale SUPERFRIENDO_CORE_IMPL=rust request fails loudly instead of building silently.
set(SUPERFRIENDO_CORE_IMPL "c" CACHE STRING "Core implementation: c is the only one")
if(NOT SUPERFRIENDO_CORE_IMPL STREQUAL "c")
  message(FATAL_ERROR "superfriendo: SUPERFRIENDO_CORE_IMPL must be c (the Rust skeleton was deleted at gate G2), got ${SUPERFRIENDO_CORE_IMPL}")
endif()

set(SUPERFRIENDO_TARGET_WASI OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
  set(SUPERFRIENDO_TARGET_WASI ON)
  if(CMAKE_VERSION VERSION_LESS 3.31)
    message(FATAL_ERROR "superfriendo: the WASI target requires CMake 3.31 or newer")
  endif()
  if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang" OR
     NOT CMAKE_C_COMPILER_TARGET STREQUAL "wasm32-wasip1")
    message(FATAL_ERROR "superfriendo: WASI requires the pinned SDK clang targeting wasm32-wasip1")
  endif()
else()
  if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "superfriendo: the native skeleton is verified with Apple clang only (found ${CMAKE_C_COMPILER_ID})")
  endif()
endif()

execute_process(COMMAND ${CMAKE_C_COMPILER} -print-resource-dir
                OUTPUT_VARIABLE SUPERFRIENDO_CLANG_RESOURCE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE SUPERFRIENDO_RD_RESULT)
if(NOT SUPERFRIENDO_RD_RESULT EQUAL 0 OR NOT EXISTS "${SUPERFRIENDO_CLANG_RESOURCE_DIR}/include/stdint.h")
  message(FATAL_ERROR "superfriendo: cannot find the compiler resource include directory")
endif()

# The prefix maps keep the source and build directories out of the object bytes (D-24).
set(SUPERFRIENDO_COMMON_FLAGS -fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
if(SUPERFRIENDO_SANITIZE)
  set(SUPERFRIENDO_SAN_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=all)
endif()
set(SUPERFRIENDO_TARGET_CORE_CPU_FLAG -mgeneral-regs-only)
if(SUPERFRIENDO_TARGET_WASI)
  set(SUPERFRIENDO_TARGET_CORE_CPU_FLAG "")
endif()

# The installed identity record keeps target/flags evidence without leaking host paths. Prefix-map
# locations affect debug-path normalization but are represented by one stable marker in the flags hash.
set(SUPERFRIENDO_PACKAGE_COMPILER "${CMAKE_C_COMPILER_ID}-${CMAKE_C_COMPILER_VERSION}")
set(SUPERFRIENDO_PACKAGE_TARGET "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(SUPERFRIENDO_PACKAGE_CMAKE_VERSION "${CMAKE_VERSION}")
set(SUPERFRIENDO_PACKAGE_BUILD_FLAGS
  "${CMAKE_C_FLAGS};${SUPERFRIENDO_COMMON_FLAGS};-ffreestanding;-fno-builtin;-nostdinc;-isystem;${SUPERFRIENDO_CLANG_RESOURCE_DIR}/include;${SUPERFRIENDO_TARGET_CORE_CPU_FLAG};${SUPERFRIENDO_SAN_FLAGS};runner:${SUPERFRIENDO_SAN_FLAGS};-Wall;-Wextra;-fwrapv")
string(REGEX REPLACE "-ffile-prefix-map=[^=; ]+=" "-ffile-prefix-map=<path>="
  SUPERFRIENDO_PACKAGE_BUILD_FLAGS "${SUPERFRIENDO_PACKAGE_BUILD_FLAGS}")
string(SHA256 SUPERFRIENDO_PACKAGE_FLAGS_SHA256 "${SUPERFRIENDO_PACKAGE_BUILD_FLAGS}")
configure_file(cmake/package-manifest.cmake
  "${CMAKE_CURRENT_BINARY_DIR}/package-manifest-install.cmake" @ONLY)

# Core: host-free freestanding object (D-32 flags). No sanitizer-free guarantee is claimed
# for the sanitized variant; purity checks run on the plain build.
add_library(superfriendo_core OBJECT c/core/l0_core.c c/core/sys.c)
target_compile_options(superfriendo_core PRIVATE
  ${SUPERFRIENDO_COMMON_FLAGS} -ffreestanding -fno-builtin -nostdinc -isystem ${SUPERFRIENDO_CLANG_RESOURCE_DIR}/include
  ${SUPERFRIENDO_TARGET_CORE_CPU_FLAG} ${SUPERFRIENDO_SAN_FLAGS})

# Facade plus the core objects in one static library libsuperfriendo.a.
add_library(superfriendo STATIC c/facade/facade.c $<TARGET_OBJECTS:superfriendo_core>)
target_compile_options(superfriendo PRIVATE ${SUPERFRIENDO_COMMON_FLAGS} ${SUPERFRIENDO_SAN_FLAGS})
if(SUPERFRIENDO_POISON_PROBE)
  target_compile_definitions(superfriendo PRIVATE SUPERFRIENDO_POISON_PROBE=1) # facade.c only; the core object target is separate
endif()
target_include_directories(superfriendo PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
if(SUPERFRIENDO_SANITIZE)
  target_link_options(superfriendo PUBLIC ${SUPERFRIENDO_SAN_FLAGS})
endif()

# Serialize installs to the same prefix and remove its previous completion record before payload
# files change. The lock is outside the package, keyed by the install prefix, and held to process exit.
install(CODE [[
  if(NOT CMAKE_INSTALL_PREFIX)
    message(FATAL_ERROR "superfriendo: install prefix is unknown")
  endif()
  set(_superfriendo_lock_dir "$ENV{TMPDIR}")
  if(NOT _superfriendo_lock_dir)
    set(_superfriendo_lock_dir "/tmp")
  endif()
  string(SHA256 _superfriendo_prefix_key "${CMAKE_INSTALL_PREFIX}")
  file(LOCK "${_superfriendo_lock_dir}/superfriendo-package-${_superfriendo_prefix_key}.lock"
    GUARD PROCESS TIMEOUT 120 RESULT_VARIABLE _superfriendo_lock_result)
  if(NOT _superfriendo_lock_result STREQUAL "0")
    message(FATAL_ERROR "superfriendo: could not acquire package install lock: ${_superfriendo_lock_result}")
  endif()
  file(MAKE_DIRECTORY "${CMAKE_INSTALL_PREFIX}/share/superfriendo")
  file(REMOVE "${CMAKE_INSTALL_PREFIX}/share/superfriendo/package.sha256")
  file(GLOB _superfriendo_old_stages
    "${CMAKE_INSTALL_PREFIX}/share/superfriendo/.source-identity.*.stage"
    "${CMAKE_INSTALL_PREFIX}/share/superfriendo/.package.*.stage")
  if(_superfriendo_old_stages)
    file(REMOVE ${_superfriendo_old_stages})
  endif()
]])

install(TARGETS superfriendo EXPORT superfriendoTargets ARCHIVE DESTINATION lib)
add_executable(superfriendo-run consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c)
if(WIN32)
  # The Windows compile probe has no POSIX headers; this supplies the runner's small POSIX
  # surface. It is built only into the runner and never changes the macOS/Linux object bytes.
  target_sources(superfriendo-run PRIVATE consumer/win32_compat.c)
endif()
# The shared, dependency-free audio measurement helper (Phase 73, AUD-01). Added with
# target_sources so the add_executable line above stays byte-identical for the wasm checks.
target_sources(superfriendo-run PRIVATE consumer/audio_stats.c)
target_include_directories(superfriendo-run PRIVATE ${CMAKE_SOURCE_DIR}/consumer)
target_link_libraries(superfriendo-run PRIVATE superfriendo)
target_compile_definitions(superfriendo-run PRIVATE SUPERFRIENDO_BUILD_ID="${SUPERFRIENDO_BUILD_ID}")
target_compile_options(superfriendo-run PRIVATE ${SUPERFRIENDO_SAN_FLAGS} -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
# Keep the installed runner path identical for native and WASI packages. Wasmtime
# identifies a module by its bytes, so the extensionless installed name is valid.
if(SUPERFRIENDO_TARGET_WASI)
  set_target_properties(superfriendo-run PROPERTIES SUFFIX "")
  # Package validation keeps PATH_MAX-sized path buffers through bounded directory recursion.
  # Give that validation a predictable stack while Wasmtime caps total guest memory separately.
  target_link_options(superfriendo-run PRIVATE -Wl,-z,stack-size=1048576)
endif()
configure_file(${CMAKE_SOURCE_DIR}/fixtures/sha256.vectors ${CMAKE_BINARY_DIR}/sha256.vectors COPYONLY)
install(TARGETS superfriendo-run RUNTIME DESTINATION bin)
install(FILES ${CMAKE_BINARY_DIR}/sha256.vectors DESTINATION bin)
install(FILES profiles/s0-ntsc-lorom.profile DESTINATION share/superfriendo/profiles)
install(FILES docs/decisions/G4-profile-revision-apu-labels.md DESTINATION share/superfriendo/docs/decisions)
# The export file is the package config, so no hand-written config file is needed.
install(EXPORT superfriendoTargets NAMESPACE superfriendo:: FILE superfriendoConfig.cmake DESTINATION lib/cmake/superfriendo)
install(FILES include/superfriendo/superfriendo.h DESTINATION include/superfriendo)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/package-manifest-install.cmake")

if(SUPERFRIENDO_BUILD_TESTS)
  add_subdirectory(tests/core)
endif()
