# White-box core tests (plan 02-01). Built only when SUPERFRIENDO_BUILD_TESTS=ON, by scripts/lib/coretests.sh;
# never installed and never registered with CTest (the case names come from checks/core-tests.expected).
# The tests link the in-tree superfriendo library (so the sanitizer link options propagate) and include sys.h only;
# they never compile a core source or include a core .inc file (checks/core-tests.sh, coretest.core-recompiled).
add_executable(superfriendo-core-tests core_tests.c poweron_ref.c ${CMAKE_SOURCE_DIR}/consumer/sha256.c)
target_include_directories(superfriendo-core-tests PRIVATE ${CMAKE_SOURCE_DIR}/c/core ${CMAKE_SOURCE_DIR}/consumer)
target_link_libraries(superfriendo-core-tests PRIVATE superfriendo)
target_compile_options(superfriendo-core-tests PRIVATE -std=c17 -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The owner-local boot cases (plan 23-01): same sources, includes, link and flags as superfriendo-core-tests plus
# -DSUPERFRIENDO_BOOT_CASES, so boot_cases.h is compiled in only here. The required superfriendo-core-tests target and its
# inventory stay unchanged (the boot ROM needs the owner-local pinned cc65).
add_executable(superfriendo-boot-cases core_tests.c poweron_ref.c ${CMAKE_SOURCE_DIR}/consumer/sha256.c)
target_include_directories(superfriendo-boot-cases PRIVATE ${CMAKE_SOURCE_DIR}/c/core ${CMAKE_SOURCE_DIR}/consumer)
target_link_libraries(superfriendo-boot-cases PRIVATE superfriendo)
target_compile_options(superfriendo-boot-cases PRIVATE -std=c17 -Wall -Wextra -fwrapv -DSUPERFRIENDO_BOOT_CASES
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The CPU vector runner (plan 02-04): same flags and link as superfriendo-core-tests, plus the strict vector parser and
# the repository's SHA-256 helper (consumer/sha256.c, proven by the sha256-vectors row).
add_executable(superfriendo-cpu-vectors cpu_vectors.c vecjson.c ${CMAKE_SOURCE_DIR}/consumer/sha256.c)
target_include_directories(superfriendo-cpu-vectors PRIVATE ${CMAKE_SOURCE_DIR}/c/core)
target_link_libraries(superfriendo-cpu-vectors PRIVATE superfriendo)
target_compile_options(superfriendo-cpu-vectors PRIVATE -std=c17 -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
