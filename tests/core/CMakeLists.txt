# White-box core tests (plan 02-01). Built only when XKQ_BUILD_TESTS=ON, by scripts/lib/coretests.sh;
# never installed and never registered with CTest (the case names come from checks/core-tests.expected).
# The tests link the in-tree xkq library (so the sanitizer link options propagate) and include sys.h only;
# they never compile a core source or include a core .inc file (checks/core-tests.sh, coretest.core-recompiled).
add_executable(xkq-core-tests core_tests.c poweron_ref.c)
target_include_directories(xkq-core-tests PRIVATE ${CMAKE_SOURCE_DIR}/c/core)
target_link_libraries(xkq-core-tests PRIVATE xkq)
target_compile_options(xkq-core-tests PRIVATE -std=c17 -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
