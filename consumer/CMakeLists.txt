# C consumer built from an installed (and MOVED) superfriendo prefix only; never from the source tree.
# Sanitizer flags arrive through CMAKE_C_FLAGS from checks/build-relocate.sh.
cmake_minimum_required(VERSION 3.25)
project(superfriendo-consumer C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(SUPERFRIENDO_PREFIX "" CACHE PATH "Install prefix holding lib/cmake/superfriendo (the moved prefix)")
set(SUPERFRIENDO_BUILD_ID "" CACHE STRING "Build id compiled into the consumer (CHECK_BUILD_ID)")
if(NOT SUPERFRIENDO_PREFIX)
  message(FATAL_ERROR "superfriendo-consumer: SUPERFRIENDO_PREFIX is required")
endif()
if(NOT SUPERFRIENDO_BUILD_ID)
  message(FATAL_ERROR "superfriendo-consumer: SUPERFRIENDO_BUILD_ID must be non-empty")
endif()

find_package(superfriendo CONFIG REQUIRED NO_DEFAULT_PATH PATHS ${SUPERFRIENDO_PREFIX})

add_executable(superfriendo-contract tests/contract.c)
target_link_libraries(superfriendo-contract PRIVATE superfriendo::superfriendo)
target_compile_definitions(superfriendo-contract PRIVATE SUPERFRIENDO_BUILD_ID="${SUPERFRIENDO_BUILD_ID}")
target_compile_options(superfriendo-contract PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The build-tree admission diagnostic (Phase 43; ADMIT-01, ADMIT-02): one machine-readable
# class/reason/stage line per load. Not installed (checks/check-names.sh pins the installed file list).
add_executable(superfriendo-admit admission.c)
target_link_libraries(superfriendo-admit PRIVATE superfriendo::superfriendo)
target_compile_definitions(superfriendo-admit PRIVATE SUPERFRIENDO_BUILD_ID="${SUPERFRIENDO_BUILD_ID}")
target_compile_options(superfriendo-admit PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The build-tree first-visible-frame observation (Phase 69; OBS-01): one tab-separated six-key record for
# N frames. Not installed (checks/check-names.sh pins the installed file list, the superfriendo-admit pattern).
add_executable(superfriendo-observe observe.c)
target_link_libraries(superfriendo-observe PRIVATE superfriendo::superfriendo)
target_compile_definitions(superfriendo-observe PRIVATE SUPERFRIENDO_BUILD_ID="${SUPERFRIENDO_BUILD_ID}")
target_compile_options(superfriendo-observe PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# Register-behaviour cases on original in-memory guests (Phase 80; STALL-02). Build-tree only, not installed.
add_executable(superfriendo-ports tests/ports.c)
target_link_libraries(superfriendo-ports PRIVATE superfriendo::superfriendo)
target_compile_options(superfriendo-ports PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The recording parser lives here in the harness, never in the core or the facade (COR-01, D-18).
# sha256.c is the one SHA-256 helper (plan 01-06): content identity and the three digests.
add_executable(superfriendo-replay replay.c recording.c sha256.c expect.c audio_stats.c)
target_include_directories(superfriendo-replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(superfriendo-replay PRIVATE superfriendo::superfriendo)
target_compile_definitions(superfriendo-replay PRIVATE SUPERFRIENDO_BUILD_ID="${SUPERFRIENDO_BUILD_ID}" SUPERFRIENDO_REPLAY_TESTS=1)
target_compile_options(superfriendo-replay PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The first-divergence tool for superfriendo-trace-v0 files (plan 11-07). A build-tree tool of this project only: it is NOT installed
# (checks/check-names.sh names.package pins the installed file list). It needs nothing from the superfriendo library except the
# header-only section table consumer/state_layout.h.
add_executable(superfriendo-trace-diff trace_diff.c)
target_include_directories(superfriendo-trace-diff PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(superfriendo-trace-diff PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# Standalone, dependency-free writer for runner raw streams. This build-tree helper is not installed.
add_executable(superfriendo-stream-export stream_export.c audio_stats.c)
target_compile_options(superfriendo-stream-export PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# Synthetic signal controls exercise the exact installed-consumer observer without
# installing a second executable or introducing machine-side audio behavior.
add_executable(superfriendo-audio-observer tests/audio-observer.c expect.c audio_stats.c)
target_include_directories(superfriendo-audio-observer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(superfriendo-audio-observer PRIVATE superfriendo::superfriendo)
target_compile_definitions(superfriendo-audio-observer PRIVATE AUDIO_STATS_SELFTEST=1)
target_compile_options(superfriendo-audio-observer PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

# The independent SHA-256 vectors sit next to the executable; superfriendo-replay proves its helper
# against them at every start (D-20). A missing copy fails the run visibly.
configure_file(${CMAKE_SOURCE_DIR}/../fixtures/sha256.vectors ${CMAKE_BINARY_DIR}/sha256.vectors COPYONLY)

enable_testing()

# Recording tests (D-18, D-10). checks/consumer-ctest.sh configures with SUPERFRIENDO_CONTENT set to the
# generated diag-l0 content; without it no recording test is registered, and the wrapper's
# inventory diff against checks/tests.expected then fails (ctest.inventory). No test here may
# declare a skip exit code: a skipped test must not look like a pass (research correction 7).
set(SUPERFRIENDO_CONTENT "" CACHE FILEPATH "Generated diag-l0 content used by the recording tests")
set(SUPERFRIENDO_GOOD_RECORDING "${CMAKE_SOURCE_DIR}/../fixtures/l0/good.xkqr" CACHE FILEPATH
  "The good input recording the bad recordings are mutated from")
set(SUPERFRIENDO_S0_CONTENT "" CACHE FILEPATH "Generated S0 PASS image used by installed-header contract tests")
set(SUPERFRIENDO_S0_OTHER_CONTENT "" CACHE FILEPATH "Generated distinct S0 FAIL image used by installed-header contract tests")
if(SUPERFRIENDO_CONTENT)
  execute_process(
    COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/tests/bad-recordings.sh ${CMAKE_BINARY_DIR}/bad ${SUPERFRIENDO_GOOD_RECORDING}
    RESULT_VARIABLE SUPERFRIENDO_BAD_RC OUTPUT_VARIABLE SUPERFRIENDO_BAD_OUT ERROR_VARIABLE SUPERFRIENDO_BAD_ERR)
  if(NOT SUPERFRIENDO_BAD_RC EQUAL 0)
    message(FATAL_ERROR "bad-recordings.sh failed (${SUPERFRIENDO_BAD_RC}): ${SUPERFRIENDO_BAD_ERR}")
  endif()

  add_test(NAME recording_accept_good
    COMMAND superfriendo-replay --content ${SUPERFRIENDO_CONTENT} --recording ${SUPERFRIENDO_GOOD_RECORDING})
  set(SUPERFRIENDO_TEST_NAMES recording_accept_good)

  # A run of 75 frames, past the 64 per-frame capture slots of the expectation engine (WR-01): the
  # video and audio totals must keep counting. The wrong-count twin must fail while reporting the
  # TRUE count (got 75), so a total that stops at 64 cannot pass either test.
  execute_process(
    COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/tests/long-run.sh ${CMAKE_BINARY_DIR}/long ${SUPERFRIENDO_GOOD_RECORDING}
    RESULT_VARIABLE SUPERFRIENDO_LONG_RC OUTPUT_VARIABLE SUPERFRIENDO_LONG_OUT ERROR_VARIABLE SUPERFRIENDO_LONG_ERR)
  if(NOT SUPERFRIENDO_LONG_RC EQUAL 0)
    message(FATAL_ERROR "long-run.sh failed (${SUPERFRIENDO_LONG_RC}): ${SUPERFRIENDO_LONG_ERR}")
  endif()
  add_test(NAME recording_long_run_totals
    COMMAND superfriendo-replay --content ${SUPERFRIENDO_CONTENT} --recording ${CMAKE_BINARY_DIR}/long/long.xkqr
            --expect ${CMAKE_BINARY_DIR}/long/long.expect)
  add_test(NAME recording_long_run_wrong_total_detected
    COMMAND superfriendo-replay --content ${SUPERFRIENDO_CONTENT} --recording ${CMAKE_BINARY_DIR}/long/long.xkqr
            --expect ${CMAKE_BINARY_DIR}/long/long-wrong.expect)
  set_tests_properties(recording_long_run_wrong_total_detected PROPERTIES
    PASS_REGULAR_EXPRESSION "assert-detail vf video\\.frames got 75 expected == 74")
  list(APPEND SUPERFRIENDO_TEST_NAMES recording_long_run_totals recording_long_run_wrong_total_detected)

  # The accepted cap (OBS-04): end=600000000 (REC_MAX_END) parses and exits 0 with --parse-only, so the
  # required lane proves the cap without a 1,678-frame run and without creating a machine. The refused
  # twin is recording_refuse_limit (end=600000001). cap-max.xkqr lives under cap/, never under bad/.
  execute_process(
    COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/tests/cap-recordings.sh ${CMAKE_BINARY_DIR}/cap ${SUPERFRIENDO_GOOD_RECORDING}
    RESULT_VARIABLE SUPERFRIENDO_CAP_RC OUTPUT_VARIABLE SUPERFRIENDO_CAP_OUT ERROR_VARIABLE SUPERFRIENDO_CAP_ERR)
  if(NOT SUPERFRIENDO_CAP_RC EQUAL 0)
    message(FATAL_ERROR "cap-recordings.sh failed (${SUPERFRIENDO_CAP_RC}): ${SUPERFRIENDO_CAP_ERR}")
  endif()
  add_test(NAME recording_accept_cap
    COMMAND superfriendo-replay --recording ${CMAKE_BINARY_DIR}/cap/cap-max.xkqr --parse-only)
  set_tests_properties(recording_accept_cap PROPERTIES PASS_REGULAR_EXPRESSION "PARSE-OK")
  list(APPEND SUPERFRIENDO_TEST_NAMES recording_accept_cap)

  # One test per refusal id: the mutated copy must be refused with exactly recording.ID.
  foreach(id magic version crlf key-unknown key-duplicate key-order key-missing hex-case seed
             time-order after-end profile content-hash content-size limit trailing syntax port)
    add_test(NAME recording_refuse_${id}
      COMMAND superfriendo-replay --content ${SUPERFRIENDO_CONTENT} --recording ${CMAKE_BINARY_DIR}/bad/${id}.xkqr
              --expect-refusal recording.${id})
    list(APPEND SUPERFRIENDO_TEST_NAMES recording_refuse_${id})
  endforeach()

  # The boundary twin: an event at exactly `end` (WR-02) is the same refusal as one after it.
  add_test(NAME recording_refuse_after-end-at-end
    COMMAND superfriendo-replay --content ${SUPERFRIENDO_CONTENT} --recording ${CMAKE_BINARY_DIR}/bad/after-end.at-end.xkqr
            --expect-refusal recording.after-end)
  list(APPEND SUPERFRIENDO_TEST_NAMES recording_refuse_after-end-at-end)

  # Contract tests (plan 01-08, D-35..D-37): refusal atomicity, allocation-failure injection and the
  # lifecycle and buffer rules, all through the installed header. One test per name; every name is
  # inventoried in checks/tests.expected. contract_alloc_never_free_detected passes only when the
  # leak oracle reports alloc.leak for a hook that never frees (--expect-fail inverts the result).
  add_test(NAME contract_refusal_twin COMMAND superfriendo-contract refusal-twin --content ${SUPERFRIENDO_CONTENT})
  add_test(NAME contract_alloc_sweep COMMAND superfriendo-contract alloc-sweep --content ${SUPERFRIENDO_CONTENT})
  add_test(NAME contract_alloc_never_free_detected
    COMMAND superfriendo-contract alloc-sweep --content ${SUPERFRIENDO_CONTENT} --hook never-free --expect-fail alloc.leak)
  list(APPEND SUPERFRIENDO_TEST_NAMES contract_refusal_twin contract_alloc_sweep contract_alloc_never_free_detected)
  foreach(c destroy_null_ptr_ok destroy_null_invalid create_null_allocator_invalid
            advance_before_load_bad_state video_before_frame_bad_state read_size_query
            read_null_with_capacity_invalid read_too_small read_idempotent set_input_past_invalid
            set_input_port_unsupported set_input_queue_full_bad_state advance_units_invalid status_names)
    add_test(NAME contract_${c} COMMAND superfriendo-contract case ${c} --content ${SUPERFRIENDO_CONTENT})
    list(APPEND SUPERFRIENDO_TEST_NAMES contract_${c})
  endforeach()

  if(SUPERFRIENDO_S0_CONTENT OR SUPERFRIENDO_S0_OTHER_CONTENT)
    if(NOT SUPERFRIENDO_S0_CONTENT OR NOT SUPERFRIENDO_S0_OTHER_CONTENT)
      message(FATAL_ERROR "SUPERFRIENDO_S0_CONTENT and SUPERFRIENDO_S0_OTHER_CONTENT must be supplied together")
    endif()
    if(NOT EXISTS "${SUPERFRIENDO_S0_CONTENT}" OR NOT EXISTS "${SUPERFRIENDO_S0_OTHER_CONTENT}")
      message(FATAL_ERROR "S0 contract content paths must exist")
    endif()
    # Installed-header S0 lifecycle and copy-out coverage. These exercise only the public facade;
    # intentional state-change and skip controls are run by checks/consumer-ctest.sh itself.
    foreach(c report-before-load report-size-query report-null-capacity report-undersized report-idempotent
              wram-before-load wram-bounds unloaded-lifecycle advance-null-output video-copy-boundaries audio-copy-boundaries
              audio-zero-length-null refusal-truncated allocation-create
              snapshot-size-query snapshot-too-small snapshot-null-rules snapshot-l0-unsupported snapshot-before-load restore-before-load restore-flip-regions restore-refusal-twin snapshot-no-allocation
              trace-read-before-load trace-read-window
              fault-before-load fault-null-rules fault-zero fault-l0-unsupported fault-no-allocation fault-restore-zero
              admission-declared admission-before-load admission-null-rules admission-l0-unsupported
              admission-no-allocation admission-restore-zero
              observation-before-load observation-null-rules observation-l0-unsupported observation-no-allocation)
      add_test(NAME contract_s0_${c}
        COMMAND superfriendo-contract s0-case ${c} --content ${SUPERFRIENDO_S0_CONTENT})
      list(APPEND SUPERFRIENDO_TEST_NAMES contract_s0_${c})
    endforeach()
    add_test(NAME contract_s0_allocation-load
      COMMAND superfriendo-contract s0-case allocation-load --content ${SUPERFRIENDO_S0_CONTENT}
              --other-content ${SUPERFRIENDO_S0_OTHER_CONTENT})
    list(APPEND SUPERFRIENDO_TEST_NAMES contract_s0_allocation-load)
    add_test(NAME contract_s0_restore-wrong-content
      COMMAND superfriendo-contract s0-case restore-wrong-content --content ${SUPERFRIENDO_S0_CONTENT}
              --other-content ${SUPERFRIENDO_S0_OTHER_CONTENT})
    list(APPEND SUPERFRIENDO_TEST_NAMES contract_s0_restore-wrong-content)
    # The observation tool's one-record shape, refused-load silence and no-path/no-hash privacy contract
    # (Phase 69; OBS-01). The S0 path is guaranteed by this block.
    add_test(NAME observe_record_shape
      COMMAND /bin/bash ${CMAKE_SOURCE_DIR}/tests/observe-shape.sh
              $<TARGET_FILE:superfriendo-observe> ${SUPERFRIENDO_S0_CONTENT} ${SUPERFRIENDO_CONTENT})
    list(APPEND SUPERFRIENDO_TEST_NAMES observe_record_shape)
  endif()
  # The classifier self-test runs unconditionally at tool start and as this required-lane case (Phase 69;
  # OBS-02, OBS-03). It needs no content; the marker proves all ten hand-derived cases ran.
  add_test(NAME observe_classifier_self_test COMMAND superfriendo-observe --self-test)
  set_tests_properties(observe_classifier_self_test PROPERTIES PASS_REGULAR_EXPRESSION "OBSERVE-SELFTEST ok cases=10")
  list(APPEND SUPERFRIENDO_TEST_NAMES observe_classifier_self_test)
  # One CPU-visible register or port behaviour per test, on the installed package (Phase 80; STALL-02).
  foreach(c irq_v_only irq_h_only irq_hv_control nmi_late_enable nmi_late_enable_acked_control
             rdnmi_clears_at_vblank_end rdnmi_read_in_vblank_control rdnmi_version irq_disable_ack
             irq_reenable_keeps_control joy2_reads_zero joyser1_bits dma_regs_readback muldiv_rddiv_multiply
             pad1_report_control muldiv_divide_control dma_run_control wrio_readback wrio_latch_on_fall
             wrio_gates_slhv slhv_every_read_latches slhv_first_read_control wrio_no_fall_control vram_read_prefetch
             vram_first_read_control upload_first_byte_at_once upload_first_byte_late_control
             cgram_low_byte_waits cgram_word_lands_control)
    add_test(NAME ports_${c} COMMAND superfriendo-ports ${c})
    list(APPEND SUPERFRIENDO_TEST_NAMES ports_${c})
  endforeach()
  set_tests_properties(${SUPERFRIENDO_TEST_NAMES} PROPERTIES ENVIRONMENT "ASAN_OPTIONS=abort_on_error=1")
endif()

# The relocation check reads this file: the imported library must lie under the moved prefix.
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/imported-location.txt CONTENT "$<TARGET_FILE:superfriendo::superfriendo>")
