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
# sha256.c is the one SHA-256 helper (plan 01-06): content identity and the three digests.
add_executable(xkq-replay replay.c recording.c sha256.c expect.c)
target_include_directories(xkq-replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xkq-replay PRIVATE xkq::xkq)
target_compile_definitions(xkq-replay PRIVATE XKQ_BUILD_ID="${XKQ_BUILD_ID}" XKQ_REPLAY_TESTS=1)
target_compile_options(xkq-replay PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The first-divergence tool for xkq-trace-v0 files (plan 11-07). A build-tree tool of this project only: it is NOT installed
# (checks/check-names.sh names.package pins the installed file list). It needs nothing from the xkq library except the
# header-only section table consumer/state_layout.h.
add_executable(xkq-trace-diff trace_diff.c)
target_include_directories(xkq-trace-diff PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(xkq-trace-diff PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# Standalone, dependency-free writer for runner raw streams. This build-tree helper is not installed.
add_executable(xkq-stream-export stream_export.c)
target_compile_options(xkq-stream-export PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# Synthetic signal controls exercise the exact installed-consumer observer without
# installing a second executable or introducing machine-side audio behavior.
add_executable(xkq-audio-observer tests/audio-observer.c expect.c)
target_include_directories(xkq-audio-observer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xkq-audio-observer PRIVATE xkq::xkq)
target_compile_options(xkq-audio-observer PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The independent SHA-256 vectors sit next to the executable; xkq-replay proves its helper
# against them at every start (D-20). A missing copy fails the run visibly.
configure_file(${CMAKE_SOURCE_DIR}/../fixtures/sha256.vectors ${CMAKE_BINARY_DIR}/sha256.vectors COPYONLY)

enable_testing()

# Recording tests (D-18, D-10). checks/consumer-ctest.sh configures with XKQ_CONTENT set to the
# generated diag-l0 content; without it no recording test is registered, and the wrapper's
# inventory diff against checks/tests.expected then fails (ctest.inventory). No test here may
# declare a skip exit code: a skipped test must not look like a pass (research correction 7).
set(XKQ_CONTENT "" CACHE FILEPATH "Generated diag-l0 content used by the recording tests")
set(XKQ_GOOD_RECORDING "${CMAKE_SOURCE_DIR}/../fixtures/l0/good.xkqr" CACHE FILEPATH
  "The good input recording the bad recordings are mutated from")
set(XKQ_S0_CONTENT "" CACHE FILEPATH "Generated S0 PASS image used by installed-header contract tests")
set(XKQ_S0_OTHER_CONTENT "" CACHE FILEPATH "Generated distinct S0 FAIL image used by installed-header contract tests")
if(XKQ_CONTENT)
  execute_process(
    COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/tests/bad-recordings.sh ${CMAKE_BINARY_DIR}/bad ${XKQ_GOOD_RECORDING}
    RESULT_VARIABLE XKQ_BAD_RC OUTPUT_VARIABLE XKQ_BAD_OUT ERROR_VARIABLE XKQ_BAD_ERR)
  if(NOT XKQ_BAD_RC EQUAL 0)
    message(FATAL_ERROR "bad-recordings.sh failed (${XKQ_BAD_RC}): ${XKQ_BAD_ERR}")
  endif()

  add_test(NAME recording_accept_good
    COMMAND xkq-replay --content ${XKQ_CONTENT} --recording ${XKQ_GOOD_RECORDING})
  set(XKQ_TEST_NAMES recording_accept_good)

  # A run of 75 frames, past the 64 per-frame capture slots of the expectation engine (WR-01): the
  # video and audio totals must keep counting. The wrong-count twin must fail while reporting the
  # TRUE count (got 75), so a total that stops at 64 cannot pass either test.
  execute_process(
    COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/tests/long-run.sh ${CMAKE_BINARY_DIR}/long ${XKQ_GOOD_RECORDING}
    RESULT_VARIABLE XKQ_LONG_RC OUTPUT_VARIABLE XKQ_LONG_OUT ERROR_VARIABLE XKQ_LONG_ERR)
  if(NOT XKQ_LONG_RC EQUAL 0)
    message(FATAL_ERROR "long-run.sh failed (${XKQ_LONG_RC}): ${XKQ_LONG_ERR}")
  endif()
  add_test(NAME recording_long_run_totals
    COMMAND xkq-replay --content ${XKQ_CONTENT} --recording ${CMAKE_BINARY_DIR}/long/long.xkqr
            --expect ${CMAKE_BINARY_DIR}/long/long.expect)
  add_test(NAME recording_long_run_wrong_total_detected
    COMMAND xkq-replay --content ${XKQ_CONTENT} --recording ${CMAKE_BINARY_DIR}/long/long.xkqr
            --expect ${CMAKE_BINARY_DIR}/long/long-wrong.expect)
  set_tests_properties(recording_long_run_wrong_total_detected PROPERTIES
    PASS_REGULAR_EXPRESSION "assert-detail vf video\\.frames got 75 expected == 74")
  list(APPEND XKQ_TEST_NAMES recording_long_run_totals recording_long_run_wrong_total_detected)
  # One test per refusal id: the mutated copy must be refused with exactly recording.ID.
  foreach(id magic version crlf key-unknown key-duplicate key-order key-missing hex-case seed
             time-order after-end profile content-hash content-size limit trailing syntax port)
    add_test(NAME recording_refuse_${id}
      COMMAND xkq-replay --content ${XKQ_CONTENT} --recording ${CMAKE_BINARY_DIR}/bad/${id}.xkqr
              --expect-refusal recording.${id})
    list(APPEND XKQ_TEST_NAMES recording_refuse_${id})
  endforeach()

  # The boundary twin: an event at exactly `end` (WR-02) is the same refusal as one after it.
  add_test(NAME recording_refuse_after-end-at-end
    COMMAND xkq-replay --content ${XKQ_CONTENT} --recording ${CMAKE_BINARY_DIR}/bad/after-end.at-end.xkqr
            --expect-refusal recording.after-end)
  list(APPEND XKQ_TEST_NAMES recording_refuse_after-end-at-end)

  # Contract tests (plan 01-08, D-35..D-37): refusal atomicity, allocation-failure injection and the
  # lifecycle and buffer rules, all through the installed header. One test per name; every name is
  # inventoried in checks/tests.expected. contract_alloc_never_free_detected passes only when the
  # leak oracle reports alloc.leak for a hook that never frees (--expect-fail inverts the result).
  add_test(NAME contract_refusal_twin COMMAND xkq-contract refusal-twin --content ${XKQ_CONTENT})
  add_test(NAME contract_alloc_sweep COMMAND xkq-contract alloc-sweep --content ${XKQ_CONTENT})
  add_test(NAME contract_alloc_never_free_detected
    COMMAND xkq-contract alloc-sweep --content ${XKQ_CONTENT} --hook never-free --expect-fail alloc.leak)
  list(APPEND XKQ_TEST_NAMES contract_refusal_twin contract_alloc_sweep contract_alloc_never_free_detected)
  foreach(c destroy_null_ptr_ok destroy_null_invalid create_null_allocator_invalid
            advance_before_load_bad_state video_before_frame_bad_state read_size_query
            read_null_with_capacity_invalid read_too_small read_idempotent set_input_past_invalid
            set_input_port_unsupported set_input_queue_full_bad_state advance_units_invalid status_names)
    add_test(NAME contract_${c} COMMAND xkq-contract case ${c} --content ${XKQ_CONTENT})
    list(APPEND XKQ_TEST_NAMES contract_${c})
  endforeach()

  if(XKQ_S0_CONTENT OR XKQ_S0_OTHER_CONTENT)
    if(NOT XKQ_S0_CONTENT OR NOT XKQ_S0_OTHER_CONTENT)
      message(FATAL_ERROR "XKQ_S0_CONTENT and XKQ_S0_OTHER_CONTENT must be supplied together")
    endif()
    if(NOT EXISTS "${XKQ_S0_CONTENT}" OR NOT EXISTS "${XKQ_S0_OTHER_CONTENT}")
      message(FATAL_ERROR "S0 contract content paths must exist")
    endif()
    # Installed-header S0 lifecycle and copy-out coverage. These exercise only the public facade;
    # intentional state-change and skip controls are run by checks/consumer-ctest.sh itself.
    foreach(c report-before-load report-size-query report-null-capacity report-undersized report-idempotent
              wram-before-load wram-bounds unloaded-lifecycle advance-null-output video-copy-boundaries audio-copy-boundaries
              audio-zero-length-null refusal-truncated allocation-create
              snapshot-size-query snapshot-too-small snapshot-null-rules snapshot-l0-unsupported snapshot-before-load restore-before-load restore-flip-regions restore-refusal-twin snapshot-no-allocation
              trace-read-before-load trace-read-window
              fault-before-load fault-null-rules fault-zero fault-l0-unsupported fault-no-allocation fault-restore-zero)
      add_test(NAME contract_s0_${c}
        COMMAND xkq-contract s0-case ${c} --content ${XKQ_S0_CONTENT})
      list(APPEND XKQ_TEST_NAMES contract_s0_${c})
    endforeach()
    add_test(NAME contract_s0_allocation-load
      COMMAND xkq-contract s0-case allocation-load --content ${XKQ_S0_CONTENT}
              --other-content ${XKQ_S0_OTHER_CONTENT})
    list(APPEND XKQ_TEST_NAMES contract_s0_allocation-load)
    add_test(NAME contract_s0_restore-wrong-content
      COMMAND xkq-contract s0-case restore-wrong-content --content ${XKQ_S0_CONTENT}
              --other-content ${XKQ_S0_OTHER_CONTENT})
    list(APPEND XKQ_TEST_NAMES contract_s0_restore-wrong-content)
  endif()
  set_tests_properties(${XKQ_TEST_NAMES} PROPERTIES ENVIRONMENT "ASAN_OPTIONS=abort_on_error=1")
endif()

# The relocation check reads this file: the imported library must lie under the moved prefix.
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/imported-location.txt CONTENT "$<TARGET_FILE:xkq::xkq>")
