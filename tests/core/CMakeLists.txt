# White-box core tests (plan 02-01). Built only when XKQ_BUILD_TESTS=ON, by scripts/lib/coretests.sh;
# never installed and never registered with CTest (the case names come from checks/core-tests.expected).
# The tests link the in-tree xkq library (so the sanitizer link options propagate) and include sys.h only;
# they never compile a core source or include a core .inc file (checks/core-tests.sh, coretest.core-recompiled).
add_executable(xkq-core-tests core_tests.c poweron_ref.c ${CMAKE_SOURCE_DIR}/consumer/sha256.c)
target_include_directories(xkq-core-tests PRIVATE ${CMAKE_SOURCE_DIR}/c/core ${CMAKE_SOURCE_DIR}/consumer)
target_link_libraries(xkq-core-tests PRIVATE xkq)
target_compile_options(xkq-core-tests PRIVATE -std=c17 -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The owner-local boot cases (plan 23-01): same sources, includes, link and flags as xkq-core-tests plus
# -DXKQ_BOOT_CASES, so boot_cases.h is compiled in only here. The required xkq-core-tests target and its
# inventory stay unchanged (the boot ROM needs the owner-local pinned cc65).
add_executable(xkq-boot-cases core_tests.c poweron_ref.c ${CMAKE_SOURCE_DIR}/consumer/sha256.c)
target_include_directories(xkq-boot-cases PRIVATE ${CMAKE_SOURCE_DIR}/c/core ${CMAKE_SOURCE_DIR}/consumer)
target_link_libraries(xkq-boot-cases PRIVATE xkq)
target_compile_options(xkq-boot-cases PRIVATE -std=c17 -Wall -Wextra -fwrapv -DXKQ_BOOT_CASES
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The CPU vector runner (plan 02-04): same flags and link as xkq-core-tests, plus the strict vector parser and
# the repository's SHA-256 helper (consumer/sha256.c, proven by the sha256-vectors row).
add_executable(xkq-cpu-vectors cpu_vectors.c vecjson.c ${CMAKE_SOURCE_DIR}/consumer/sha256.c)
target_include_directories(xkq-cpu-vectors PRIVATE ${CMAKE_SOURCE_DIR}/c/core)
target_link_libraries(xkq-cpu-vectors PRIVATE xkq)
target_compile_options(xkq-cpu-vectors PRIVATE -std=c17 -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
