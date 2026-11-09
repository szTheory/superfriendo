# C consumer built from an installed (and MOVED) xkq prefix only; never from the source tree.
# Sanitizer flags arrive through CMAKE_C_FLAGS from checks/build-relocate.sh.
cmake_minimum_required(VERSION 3.25)
project(xkq-consumer C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(XKQ_PREFIX "" CACHE PATH "Install prefix holding lib/cmake/xkq (the moved prefix)")
set(XKQ_BUILD_ID "" CACHE STRING "Build id compiled into the consumer (CHECK_BUILD_ID)")
if(NOT XKQ_PREFIX)
  message(FATAL_ERROR "xkq-consumer: XKQ_PREFIX is required")
endif()
if(NOT XKQ_BUILD_ID)
  message(FATAL_ERROR "xkq-consumer: XKQ_BUILD_ID must be non-empty")
endif()

find_package(xkq CONFIG REQUIRED NO_DEFAULT_PATH PATHS ${XKQ_PREFIX})

add_executable(xkq-contract tests/contract.c)
target_link_libraries(xkq-contract PRIVATE xkq::xkq)
target_compile_definitions(xkq-contract PRIVATE XKQ_BUILD_ID="${XKQ_BUILD_ID}")
target_compile_options(xkq-contract PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The recording parser lives here in the harness, never in the core or the facade (COR-01, D-18).
add_executable(xkq-replay replay.c recording.c)
target_include_directories(xkq-replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xkq-replay PRIVATE xkq::xkq)
target_compile_definitions(xkq-replay PRIVATE XKQ_BUILD_ID="${XKQ_BUILD_ID}")
target_compile_options(xkq-replay PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

enable_testing()

# The relocation check reads this file: the imported library must lie under the moved prefix.
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/imported-location.txt CONTENT "$<TARGET_FILE:xkq::xkq>")
