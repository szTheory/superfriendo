# Library build of the C17 skeleton core and facade (plan 01-04). The package installed by this file
# is consumed only through find_package(xkq CONFIG) from a MOVED prefix (consumer/CMakeLists.txt).
cmake_minimum_required(VERSION 3.25)
project(xkq C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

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

if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "xkq: the skeleton is verified with Apple clang only (found ${CMAKE_C_COMPILER_ID})")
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

# Core: host-free freestanding object (D-32 flags). No sanitizer-free guarantee is claimed
# for the sanitized variant; purity checks run on the plain build.
add_library(xkq_core OBJECT c/core/l0_core.c c/core/sys.c)
target_compile_options(xkq_core PRIVATE
  ${XKQ_COMMON_FLAGS} -ffreestanding -fno-builtin -nostdinc -isystem ${XKQ_CLANG_RESOURCE_DIR}/include
  -mgeneral-regs-only ${XKQ_SAN_FLAGS})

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

install(TARGETS xkq EXPORT xkqTargets ARCHIVE DESTINATION lib)
# The export file is the package config, so no hand-written config file is needed.
install(EXPORT xkqTargets NAMESPACE xkq:: FILE xkqConfig.cmake DESTINATION lib/cmake/xkq)
install(FILES include/xkq/xkq.h DESTINATION include/xkq)

if(XKQ_BUILD_TESTS)
  add_subdirectory(tests/core)
endif()
