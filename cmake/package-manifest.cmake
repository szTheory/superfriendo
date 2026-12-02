# Configured as the final install script by CMakeLists.txt. Metadata and the package manifest are
# generated from actual install bytes; neither record contains the source, build, or prefix path.
set(XKQ_PACKAGE_SOURCE_ROOT "@CMAKE_SOURCE_DIR@")
set(XKQ_PACKAGE_BUILD_ID "@XKQ_BUILD_ID@")
set(XKQ_PACKAGE_COMPILER "@XKQ_PACKAGE_COMPILER@")
set(XKQ_PACKAGE_TARGET "@XKQ_PACKAGE_TARGET@")
set(XKQ_PACKAGE_CMAKE_VERSION "@XKQ_PACKAGE_CMAKE_VERSION@")
set(XKQ_PACKAGE_FLAGS_SHA256 "@XKQ_PACKAGE_FLAGS_SHA256@")

set(_xkq_prefix "${CMAKE_INSTALL_PREFIX}")
set(_xkq_share "${_xkq_prefix}/share/xkq")
set(_xkq_export_fragments "")
if(CMAKE_INSTALL_CONFIG_NAME)
  string(TOLOWER "${CMAKE_INSTALL_CONFIG_NAME}" _xkq_install_config_lower)
  list(APPEND _xkq_export_fragments "xkqConfig-${_xkq_install_config_lower}.cmake")
else()
  list(APPEND _xkq_export_fragments "xkqConfig-noconfig.cmake")
endif()
set(_xkq_expected
  "bin/sha256.vectors"
  "bin/xkq-run"
  "include/xkq/xkq.h"
  "lib/cmake/xkq/xkqConfig.cmake"
  "lib/libxkq.a"
  "share/xkq/docs/decisions/G4-profile-revision-apu-labels.md"
  "share/xkq/profiles/s0-ntsc-lorom.profile"
  "share/xkq/source-identity.tsv")
foreach(_xkq_export_fragment IN LISTS _xkq_export_fragments)
  if(NOT _xkq_export_fragment MATCHES "^xkqConfig-[a-z0-9_-]+[.]cmake$")
    message(FATAL_ERROR "xkq: selected CMake export configuration is malformed")
  endif()
  list(APPEND _xkq_expected "lib/cmake/xkq/${_xkq_export_fragment}")
endforeach()
if(NOT _xkq_export_fragments)
  message(FATAL_ERROR "xkq: selected CMake export configuration is unknown")
endif()

if(NOT IS_DIRECTORY "${_xkq_prefix}" OR NOT IS_DIRECTORY "${_xkq_share}")
  message(FATAL_ERROR "xkq: installed package directories are missing")
endif()

execute_process(COMMAND git -C "${XKQ_PACKAGE_SOURCE_ROOT}" rev-parse HEAD
  RESULT_VARIABLE _xkq_git_result OUTPUT_VARIABLE _xkq_commit
  ERROR_VARIABLE _xkq_git_error OUTPUT_STRIP_TRAILING_WHITESPACE)
string(LENGTH "${_xkq_commit}" _xkq_commit_length)
if(NOT _xkq_git_result EQUAL 0 OR NOT _xkq_commit MATCHES "^[0-9a-f]+$" OR
   NOT _xkq_commit_length EQUAL 40)
  message(FATAL_ERROR "xkq: current source commit is unavailable")
endif()

execute_process(COMMAND /bin/bash "${XKQ_PACKAGE_SOURCE_ROOT}/scripts/tree-hash.sh"
  RESULT_VARIABLE _xkq_tree_result OUTPUT_VARIABLE _xkq_tree_line
  ERROR_VARIABLE _xkq_tree_error OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _xkq_tree_result EQUAL 0 OR
   NOT _xkq_tree_line MATCHES "^([0-9a-f]+) worktree=(clean|dirty)$")
  message(FATAL_ERROR "xkq: current source tree identity is unavailable")
endif()
set(_xkq_tree "${CMAKE_MATCH_1}")
set(_xkq_worktree "${CMAKE_MATCH_2}")
string(LENGTH "${_xkq_tree}" _xkq_tree_length)
string(LENGTH "${XKQ_PACKAGE_BUILD_ID}" _xkq_build_id_length)
if(NOT _xkq_tree_length EQUAL 64 OR NOT _xkq_build_id_length EQUAL 16 OR
   NOT XKQ_PACKAGE_BUILD_ID MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "xkq: current source/build identity is malformed")
endif()
string(SUBSTRING "${_xkq_tree}" 0 16 _xkq_tree_build_id)
if(NOT XKQ_PACKAGE_BUILD_ID STREQUAL _xkq_tree_build_id)
  message(FATAL_ERROR "xkq: compiled build id does not match the current source tree")
endif()
string(LENGTH "${XKQ_PACKAGE_FLAGS_SHA256}" _xkq_flags_length)
if(XKQ_PACKAGE_COMPILER STREQUAL "-" OR XKQ_PACKAGE_TARGET STREQUAL "-" OR
   XKQ_PACKAGE_CMAKE_VERSION STREQUAL "-" OR
   NOT _xkq_flags_length EQUAL 64 OR NOT XKQ_PACKAGE_FLAGS_SHA256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "xkq: compiler, target, or flags identity is unavailable")
endif()

set(_xkq_ledger "${XKQ_PACKAGE_SOURCE_ROOT}/fixtures/LEDGER.tsv")
if(NOT EXISTS "${_xkq_ledger}")
  message(FATAL_ERROR "xkq: source fixture ledger is unavailable")
endif()
file(SHA256 "${_xkq_ledger}" _xkq_ledger_sha256)
file(STRINGS "${_xkq_ledger}" _xkq_ledger_lines)
set(_xkq_fixture_content_sha256 "")
foreach(_xkq_line IN LISTS _xkq_ledger_lines)
  string(REPLACE "\t" ";" _xkq_fields "${_xkq_line}")
  list(LENGTH _xkq_fields _xkq_field_count)
  if(_xkq_field_count GREATER 3)
    list(GET _xkq_fields 0 _xkq_fixture_id)
    if(_xkq_fixture_id STREQUAL "s0-diag-pass")
      list(GET _xkq_fields 3 _xkq_fixture_content_sha256)
    endif()
  endif()
endforeach()
string(LENGTH "${_xkq_fixture_content_sha256}" _xkq_fixture_hash_length)
if(NOT _xkq_fixture_hash_length EQUAL 64 OR NOT _xkq_fixture_content_sha256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "xkq: source fixture ledger has no valid s0-diag-pass identity")
endif()

set(_xkq_profile "${_xkq_prefix}/share/xkq/profiles/s0-ntsc-lorom.profile")
if(NOT EXISTS "${_xkq_profile}" OR IS_SYMLINK "${_xkq_profile}")
  message(FATAL_ERROR "xkq: installed profile is missing or is a symlink")
endif()
file(SHA256 "${_xkq_profile}" _xkq_profile_sha256)
string(LENGTH "${_xkq_profile_sha256}" _xkq_profile_hash_length)
if(NOT _xkq_profile_hash_length EQUAL 64 OR NOT _xkq_profile_sha256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "xkq: installed profile hash is invalid")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef _xkq_nonce)
set(_xkq_identity_tmp "${_xkq_share}/.source-identity.${_xkq_nonce}.stage")
file(WRITE "${_xkq_identity_tmp}"
  "format=xkq-source-identity-v1\n"
  "source_commit=${_xkq_commit}\n"
  "source_tree_sha256=${_xkq_tree}\n"
  "worktree=${_xkq_worktree}\n"
  "build_id=${XKQ_PACKAGE_BUILD_ID}\n"
  "compiler=${XKQ_PACKAGE_COMPILER}\n"
  "target=${XKQ_PACKAGE_TARGET}\n"
  "cmake_version=${XKQ_PACKAGE_CMAKE_VERSION}\n"
  "flags_sha256=${XKQ_PACKAGE_FLAGS_SHA256}\n"
  "profile_sha256=${_xkq_profile_sha256}\n"
  "fixture_id=s0-diag-pass\n"
  "fixture_ledger_sha256=${_xkq_ledger_sha256}\n"
  "fixture_content_sha256=${_xkq_fixture_content_sha256}\n")
file(RENAME "${_xkq_identity_tmp}" "${_xkq_share}/source-identity.tsv")

list(SORT _xkq_expected)
file(GLOB_RECURSE _xkq_actual LIST_DIRECTORIES FALSE RELATIVE "${_xkq_prefix}" "${_xkq_prefix}/*")
list(SORT _xkq_actual)
if(NOT _xkq_actual STREQUAL _xkq_expected)
  message(FATAL_ERROR "xkq: installed payload inventory differs from the explicit package inventory")
endif()

set(_xkq_manifest_tmp "${_xkq_share}/.package.${_xkq_nonce}.stage")
file(WRITE "${_xkq_manifest_tmp}" "format=xkq-package-manifest-v1\n")
foreach(_xkq_relative IN LISTS _xkq_expected)
  set(_xkq_path "${_xkq_prefix}/${_xkq_relative}")
  if(IS_SYMLINK "${_xkq_path}" OR NOT EXISTS "${_xkq_path}")
    file(REMOVE "${_xkq_manifest_tmp}")
    message(FATAL_ERROR "xkq: package payload is missing or not a regular file: ${_xkq_relative}")
  endif()
  file(SHA256 "${_xkq_path}" _xkq_payload_sha256)
  string(LENGTH "${_xkq_payload_sha256}" _xkq_payload_hash_length)
  if(NOT _xkq_payload_hash_length EQUAL 64 OR NOT _xkq_payload_sha256 MATCHES "^[0-9a-f]+$")
    file(REMOVE "${_xkq_manifest_tmp}")
    message(FATAL_ERROR "xkq: package payload hash is invalid: ${_xkq_relative}")
  endif()
  file(APPEND "${_xkq_manifest_tmp}" "${_xkq_payload_sha256}\t${_xkq_relative}\n")
endforeach()
file(RENAME "${_xkq_manifest_tmp}" "${_xkq_share}/package.sha256")
