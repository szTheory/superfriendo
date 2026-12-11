# Library build of the C17 skeleton core and facade (plan 01-04). The package installed by this file
# is consumed only through find_package(xkq CONFIG) from a MOVED prefix (consumer/CMakeLists.txt).
cmake_minimum_required(VERSION 3.25)
project(xkq C)

# glibc in strict -std=c17 hides POSIX declarations (realpath, lstat, fchmod) that macOS
# exposes by default. Enable them on non-Apple hosts without changing the language standard.
if(NOT APPLE)
  add_compile_definitions(_GNU_SOURCE)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(XKQ_BUILD_ID "" CACHE STRING "Build id compiled into installed consumers")
if(NOT XKQ_BUILD_ID)
  execute_process(COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/scripts/tree-hash.sh
    RESULT_VARIABLE XKQ_TREE_HASH_RESULT OUTPUT_VARIABLE XKQ_TREE_HASH_OUTPUT
    ERROR_VARIABLE XKQ_TREE_HASH_ERROR OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT XKQ_TREE_HASH_RESULT EQUAL 0)
    message(FATAL_ERROR "xkq: cannot derive the default XKQ_BUILD_ID: ${XKQ_TREE_HASH_ERROR}")
  endif()
  string(REGEX MATCH "^[0-9a-fA-F]+" XKQ_TREE_HASH "${XKQ_TREE_HASH_OUTPUT}")
  string(LENGTH "${XKQ_TREE_HASH}" XKQ_TREE_HASH_LENGTH)
  if(XKQ_TREE_HASH_LENGTH LESS 16)
    message(FATAL_ERROR "xkq: tree-hash helper returned a short identity")
  endif()
  string(SUBSTRING "${XKQ_TREE_HASH}" 0 16 XKQ_BUILD_ID)
  set(XKQ_BUILD_ID "${XKQ_BUILD_ID}" CACHE STRING "Build id compiled into installed consumers" FORCE)
endif()

option(XKQ_SANITIZE "Build with AddressSanitizer and UBSan (test lane)" OFF)
# Probe builds only (checks/poison-differential.sh): the facade skips the block zeroing in xkq_create so
# allocator poison reaches the core's own init (D-37b). Production builds and every other row stay OFF (D-07).
# White-box core tests (plan 02-01): xkq-core-tests, later xkq-cpu-vectors. Never installed, never part of the
# package, and built only by scripts/lib/coretests.sh; OFF everywhere else so the install tree is unchanged.
option(XKQ_BUILD_TESTS "White-box core tests (xkq-core-tests, later xkq-cpu-vectors); never installed; built only by scripts/lib/coretests.sh" OFF)
option(XKQ_POISON_PROBE "Poison-probe build: the facade does not zero its state block" OFF)
# C17 is the only implementation behind the one header (gate G2: owner_decision=confirm-c17, 2026-11-09). The
# cache variable stays so a stale XKQ_CORE_IMPL=rust request fails loudly instead of building silently.
set(XKQ_CORE_IMPL "c" CACHE STRING "Core implementation: c is the only one")
if(NOT XKQ_CORE_IMPL STREQUAL "c")
  message(FATAL_ERROR "xkq: XKQ_CORE_IMPL must be c (the Rust skeleton was deleted at gate G2), got ${XKQ_CORE_IMPL}")
endif()

set(XKQ_TARGET_WASI OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
  set(XKQ_TARGET_WASI ON)
  if(CMAKE_VERSION VERSION_LESS 3.31)
    message(FATAL_ERROR "xkq: the WASI target requires CMake 3.31 or newer")
  endif()
  if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang" OR
     NOT CMAKE_C_COMPILER_TARGET STREQUAL "wasm32-wasip1")
    message(FATAL_ERROR "xkq: WASI requires the pinned SDK clang targeting wasm32-wasip1")
  endif()
else()
  if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "xkq: the native skeleton is verified with Apple clang only (found ${CMAKE_C_COMPILER_ID})")
  endif()
endif()

execute_process(COMMAND ${CMAKE_C_COMPILER} -print-resource-dir
                OUTPUT_VARIABLE XKQ_CLANG_RESOURCE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE XKQ_RD_RESULT)
if(NOT XKQ_RD_RESULT EQUAL 0 OR NOT EXISTS "${XKQ_CLANG_RESOURCE_DIR}/include/stdint.h")
  message(FATAL_ERROR "xkq: cannot find the compiler resource include directory")
endif()

# The prefix maps keep the source and build directories out of the object bytes (D-24).
set(XKQ_COMMON_FLAGS -fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
if(XKQ_SANITIZE)
  set(XKQ_SAN_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=all)
endif()
set(XKQ_TARGET_CORE_CPU_FLAG -mgeneral-regs-only)
if(XKQ_TARGET_WASI)
  set(XKQ_TARGET_CORE_CPU_FLAG "")
endif()

# The installed identity record keeps target/flags evidence without leaking host paths. Prefix-map
# locations affect debug-path normalization but are represented by one stable marker in the flags hash.
set(XKQ_PACKAGE_COMPILER "${CMAKE_C_COMPILER_ID}-${CMAKE_C_COMPILER_VERSION}")
set(XKQ_PACKAGE_TARGET "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(XKQ_PACKAGE_CMAKE_VERSION "${CMAKE_VERSION}")
set(XKQ_PACKAGE_BUILD_FLAGS
  "${CMAKE_C_FLAGS};${XKQ_COMMON_FLAGS};-ffreestanding;-fno-builtin;-nostdinc;-isystem;${XKQ_CLANG_RESOURCE_DIR}/include;${XKQ_TARGET_CORE_CPU_FLAG};${XKQ_SAN_FLAGS};runner:${XKQ_SAN_FLAGS};-Wall;-Wextra;-fwrapv")
string(REGEX REPLACE "-ffile-prefix-map=[^=; ]+=" "-ffile-prefix-map=<path>="
  XKQ_PACKAGE_BUILD_FLAGS "${XKQ_PACKAGE_BUILD_FLAGS}")
string(SHA256 XKQ_PACKAGE_FLAGS_SHA256 "${XKQ_PACKAGE_BUILD_FLAGS}")
configure_file(cmake/package-manifest.cmake
  "${CMAKE_CURRENT_BINARY_DIR}/package-manifest-install.cmake" @ONLY)

# Core: host-free freestanding object (D-32 flags). No sanitizer-free guarantee is claimed
# for the sanitized variant; purity checks run on the plain build.
add_library(xkq_core OBJECT c/core/l0_core.c c/core/sys.c)
target_compile_options(xkq_core PRIVATE
  ${XKQ_COMMON_FLAGS} -ffreestanding -fno-builtin -nostdinc -isystem ${XKQ_CLANG_RESOURCE_DIR}/include
  ${XKQ_TARGET_CORE_CPU_FLAG} ${XKQ_SAN_FLAGS})

# Facade plus the core objects in one static library libxkq.a.
add_library(xkq STATIC c/facade/facade.c $<TARGET_OBJECTS:xkq_core>)
target_compile_options(xkq PRIVATE ${XKQ_COMMON_FLAGS} ${XKQ_SAN_FLAGS})
if(XKQ_POISON_PROBE)
  target_compile_definitions(xkq PRIVATE XKQ_POISON_PROBE=1) # facade.c only; the core object target is separate
endif()
target_include_directories(xkq PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
if(XKQ_SANITIZE)
  target_link_options(xkq PUBLIC ${XKQ_SAN_FLAGS})
endif()

# Serialize installs to the same prefix and remove its previous completion record before payload
# files change. The lock is outside the package, keyed by the install prefix, and held to process exit.
install(CODE [[
  if(NOT CMAKE_INSTALL_PREFIX)
    message(FATAL_ERROR "xkq: install prefix is unknown")
  endif()
  set(_xkq_lock_dir "$ENV{TMPDIR}")
  if(NOT _xkq_lock_dir)
    set(_xkq_lock_dir "/tmp")
  endif()
  string(SHA256 _xkq_prefix_key "${CMAKE_INSTALL_PREFIX}")
  file(LOCK "${_xkq_lock_dir}/xkq-package-${_xkq_prefix_key}.lock"
    GUARD PROCESS TIMEOUT 120 RESULT_VARIABLE _xkq_lock_result)
  if(NOT _xkq_lock_result STREQUAL "0")
    message(FATAL_ERROR "xkq: could not acquire package install lock: ${_xkq_lock_result}")
  endif()
  file(MAKE_DIRECTORY "${CMAKE_INSTALL_PREFIX}/share/xkq")
  file(REMOVE "${CMAKE_INSTALL_PREFIX}/share/xkq/package.sha256")
  file(GLOB _xkq_old_stages
    "${CMAKE_INSTALL_PREFIX}/share/xkq/.source-identity.*.stage"
    "${CMAKE_INSTALL_PREFIX}/share/xkq/.package.*.stage")
  if(_xkq_old_stages)
    file(REMOVE ${_xkq_old_stages})
  endif()
]])

install(TARGETS xkq EXPORT xkqTargets ARCHIVE DESTINATION lib)
add_executable(xkq-run consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c)
target_include_directories(xkq-run PRIVATE ${CMAKE_SOURCE_DIR}/consumer)
target_link_libraries(xkq-run PRIVATE xkq)
target_compile_definitions(xkq-run PRIVATE XKQ_BUILD_ID="${XKQ_BUILD_ID}")
target_compile_options(xkq-run PRIVATE ${XKQ_SAN_FLAGS} -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
# Keep the installed runner path identical for native and WASI packages. Wasmtime
# identifies a module by its bytes, so the extensionless installed name is valid.
if(XKQ_TARGET_WASI)
  set_target_properties(xkq-run PROPERTIES SUFFIX "")
  # Package validation keeps PATH_MAX-sized path buffers through bounded directory recursion.
  # Give that validation a predictable stack while Wasmtime caps total guest memory separately.
  target_link_options(xkq-run PRIVATE -Wl,-z,stack-size=1048576)
endif()
configure_file(${CMAKE_SOURCE_DIR}/fixtures/sha256.vectors ${CMAKE_BINARY_DIR}/sha256.vectors COPYONLY)
install(TARGETS xkq-run RUNTIME DESTINATION bin)
install(FILES ${CMAKE_BINARY_DIR}/sha256.vectors DESTINATION bin)
install(FILES profiles/s0-ntsc-lorom.profile DESTINATION share/xkq/profiles)
install(FILES docs/decisions/G4-profile-revision-apu-labels.md DESTINATION share/xkq/docs/decisions)
# The export file is the package config, so no hand-written config file is needed.
install(EXPORT xkqTargets NAMESPACE xkq:: FILE xkqConfig.cmake DESTINATION lib/cmake/xkq)
install(FILES include/xkq/xkq.h DESTINATION include/xkq)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/package-manifest-install.cmake")

if(XKQ_BUILD_TESTS)
  add_subdirectory(tests/core)
endif()
