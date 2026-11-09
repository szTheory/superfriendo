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
option(XKQ_POISON_PROBE "Poison-probe build: the facade does not zero its state block" OFF)
# Which implementation sits behind the one header: c (default) or rust (plan 01-14). Both coexist only until gate G2.
set(XKQ_CORE_IMPL "c" CACHE STRING "Core implementation: c or rust")
set_property(CACHE XKQ_CORE_IMPL PROPERTY STRINGS c rust)
if(NOT XKQ_CORE_IMPL STREQUAL "c" AND NOT XKQ_CORE_IMPL STREQUAL "rust")
  message(FATAL_ERROR "xkq: XKQ_CORE_IMPL must be c or rust, got ${XKQ_CORE_IMPL}")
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

if(XKQ_CORE_IMPL STREQUAL "rust")
# BEGIN rust path (feeds the gate 2a line count). The pinned toolchain comes only from the configure environment
# (scripts/lib/rust-env.sh), never from CMAKE_SOURCE_DIR; cargo writes only under the CMake binary dir, never rs/.
foreach(v RUSTUP_HOME CARGO_HOME RUSTUP_TOOLCHAIN)
  if("$ENV{${v}}" STREQUAL "" OR (NOT v STREQUAL "RUSTUP_TOOLCHAIN" AND NOT IS_ABSOLUTE "$ENV{${v}}"))
    message(FATAL_ERROR "xkq: XKQ_CORE_IMPL=rust needs ${v} (absolute) from scripts/lib/rust-env.sh; run /bin/bash scripts/bootstrap-rust.sh, then source that file")
  endif()
endforeach()
set(XKQ_RS_LIB ${CMAKE_BINARY_DIR}/rust/libxkq.a)
set(XKQ_RS_CARGO build --locked --offline --release -p xkq-facade --target-dir ${CMAKE_BINARY_DIR}/cargo
  --manifest-path ${CMAKE_SOURCE_DIR}/rs/Cargo.toml)
if(XKQ_POISON_PROBE)
  list(APPEND XKQ_RS_CARGO --features poison-probe)
endif()
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/rust)
add_custom_target(xkq_rust ALL BYPRODUCTS ${XKQ_RS_LIB} VERBATIM
  COMMAND ${CMAKE_COMMAND} -E env RUSTUP_HOME=$ENV{RUSTUP_HOME} CARGO_HOME=$ENV{CARGO_HOME}
          RUSTUP_TOOLCHAIN=$ENV{RUSTUP_TOOLCHAIN} RUSTUP_AUTO_INSTALL=0 $ENV{CARGO_HOME}/bin/cargo ${XKQ_RS_CARGO}
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/cargo/release/libxkq_facade.a ${XKQ_RS_LIB})
# CMake cannot export an externally built archive, so the package config is written by hand (same layout and target).
file(WRITE ${CMAKE_BINARY_DIR}/rust/xkqConfig.cmake [=[
get_filename_component(_xkq_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
add_library(xkq::xkq STATIC IMPORTED)
set_target_properties(xkq::xkq PROPERTIES IMPORTED_LOCATION "${_xkq_prefix}/lib/libxkq.a"
  INTERFACE_INCLUDE_DIRECTORIES "${_xkq_prefix}/include")
unset(_xkq_prefix)
]=])
install(FILES ${XKQ_RS_LIB} DESTINATION lib)
install(FILES ${CMAKE_BINARY_DIR}/rust/xkqConfig.cmake DESTINATION lib/cmake/xkq)
# END rust path
else()
# Core: host-free freestanding object (D-32 flags). No sanitizer-free guarantee is claimed
# for the sanitized variant; purity checks run on the plain build.
add_library(xkq_core OBJECT c/core/l0_core.c)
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
endif()
install(FILES include/xkq/xkq.h DESTINATION include/xkq)
