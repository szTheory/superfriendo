# Configured as the final install script by CMakeLists.txt. Metadata and the package manifest are
# generated from actual install bytes; neither record contains the source, build, or prefix path.
set(SUPERFRIENDO_PACKAGE_SOURCE_ROOT "@CMAKE_SOURCE_DIR@")
set(SUPERFRIENDO_PACKAGE_BUILD_ID "@SUPERFRIENDO_BUILD_ID@")
set(SUPERFRIENDO_PACKAGE_COMPILER "@SUPERFRIENDO_PACKAGE_COMPILER@")
set(SUPERFRIENDO_PACKAGE_TARGET "@SUPERFRIENDO_PACKAGE_TARGET@")
set(SUPERFRIENDO_PACKAGE_CMAKE_VERSION "@SUPERFRIENDO_PACKAGE_CMAKE_VERSION@")
set(SUPERFRIENDO_PACKAGE_FLAGS_SHA256 "@SUPERFRIENDO_PACKAGE_FLAGS_SHA256@")

set(_superfriendo_prefix "${CMAKE_INSTALL_PREFIX}")
set(_superfriendo_share "${_superfriendo_prefix}/share/superfriendo")
set(_superfriendo_export_fragments "")
if(CMAKE_INSTALL_CONFIG_NAME)
  string(TOLOWER "${CMAKE_INSTALL_CONFIG_NAME}" _superfriendo_install_config_lower)
  list(APPEND _superfriendo_export_fragments "superfriendoConfig-${_superfriendo_install_config_lower}.cmake")
else()
  list(APPEND _superfriendo_export_fragments "superfriendoConfig-noconfig.cmake")
endif()
set(_superfriendo_expected
  "bin/sha256.vectors"
  "bin/superfriendo-run"
  "include/superfriendo/superfriendo.h"
  "lib/cmake/superfriendo/superfriendoConfig.cmake"
  "lib/libsuperfriendo.a"
  "share/superfriendo/docs/decisions/G4-profile-revision-apu-labels.md"
  "share/superfriendo/profiles/s0-ntsc-lorom.profile"
  "share/superfriendo/source-identity.tsv")
foreach(_superfriendo_export_fragment IN LISTS _superfriendo_export_fragments)
  if(NOT _superfriendo_export_fragment MATCHES "^superfriendoConfig-[a-z0-9_-]+[.]cmake$")
    message(FATAL_ERROR "superfriendo: selected CMake export configuration is malformed")
  endif()
  list(APPEND _superfriendo_expected "lib/cmake/superfriendo/${_superfriendo_export_fragment}")
endforeach()
if(NOT _superfriendo_export_fragments)
  message(FATAL_ERROR "superfriendo: selected CMake export configuration is unknown")
endif()

if(NOT IS_DIRECTORY "${_superfriendo_prefix}" OR NOT IS_DIRECTORY "${_superfriendo_share}")
  message(FATAL_ERROR "superfriendo: installed package directories are missing")
endif()

execute_process(COMMAND git -C "${SUPERFRIENDO_PACKAGE_SOURCE_ROOT}" rev-parse HEAD
  RESULT_VARIABLE _superfriendo_git_result OUTPUT_VARIABLE _superfriendo_commit
  ERROR_VARIABLE _superfriendo_git_error OUTPUT_STRIP_TRAILING_WHITESPACE)
string(LENGTH "${_superfriendo_commit}" _superfriendo_commit_length)
if(NOT _superfriendo_git_result EQUAL 0 OR NOT _superfriendo_commit MATCHES "^[0-9a-f]+$" OR
   NOT _superfriendo_commit_length EQUAL 40)
  message(FATAL_ERROR "superfriendo: current source commit is unavailable")
endif()

execute_process(COMMAND /bin/bash "${SUPERFRIENDO_PACKAGE_SOURCE_ROOT}/scripts/tree-hash.sh"
  RESULT_VARIABLE _superfriendo_tree_result OUTPUT_VARIABLE _superfriendo_tree_line
  ERROR_VARIABLE _superfriendo_tree_error OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _superfriendo_tree_result EQUAL 0 OR
   NOT _superfriendo_tree_line MATCHES "^([0-9a-f]+) worktree=(clean|dirty)$")
  message(FATAL_ERROR "superfriendo: current source tree identity is unavailable")
endif()
set(_superfriendo_tree "${CMAKE_MATCH_1}")
set(_superfriendo_worktree "${CMAKE_MATCH_2}")
string(LENGTH "${_superfriendo_tree}" _superfriendo_tree_length)
string(LENGTH "${SUPERFRIENDO_PACKAGE_BUILD_ID}" _superfriendo_build_id_length)
if(NOT _superfriendo_tree_length EQUAL 64 OR NOT _superfriendo_build_id_length EQUAL 16 OR
   NOT SUPERFRIENDO_PACKAGE_BUILD_ID MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "superfriendo: current source/build identity is malformed")
endif()
string(SUBSTRING "${_superfriendo_tree}" 0 16 _superfriendo_tree_build_id)
if(NOT SUPERFRIENDO_PACKAGE_BUILD_ID STREQUAL _superfriendo_tree_build_id)
  message(FATAL_ERROR "superfriendo: compiled build id does not match the current source tree")
endif()
string(LENGTH "${SUPERFRIENDO_PACKAGE_FLAGS_SHA256}" _superfriendo_flags_length)
if(SUPERFRIENDO_PACKAGE_COMPILER STREQUAL "-" OR SUPERFRIENDO_PACKAGE_TARGET STREQUAL "-" OR
   SUPERFRIENDO_PACKAGE_CMAKE_VERSION STREQUAL "-" OR
   NOT _superfriendo_flags_length EQUAL 64 OR NOT SUPERFRIENDO_PACKAGE_FLAGS_SHA256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "superfriendo: compiler, target, or flags identity is unavailable")
endif()

set(_superfriendo_ledger "${SUPERFRIENDO_PACKAGE_SOURCE_ROOT}/fixtures/LEDGER.tsv")
if(NOT EXISTS "${_superfriendo_ledger}")
  message(FATAL_ERROR "superfriendo: source fixture ledger is unavailable")
endif()
file(SHA256 "${_superfriendo_ledger}" _superfriendo_ledger_sha256)
file(STRINGS "${_superfriendo_ledger}" _superfriendo_ledger_lines)
set(_superfriendo_fixture_content_sha256 "")
foreach(_superfriendo_line IN LISTS _superfriendo_ledger_lines)
  string(REPLACE "\t" ";" _superfriendo_fields "${_superfriendo_line}")
  list(LENGTH _superfriendo_fields _superfriendo_field_count)
  if(_superfriendo_field_count GREATER 3)
    list(GET _superfriendo_fields 0 _superfriendo_fixture_id)
    if(_superfriendo_fixture_id STREQUAL "s0-diag-pass")
      list(GET _superfriendo_fields 3 _superfriendo_fixture_content_sha256)
    endif()
  endif()
endforeach()
string(LENGTH "${_superfriendo_fixture_content_sha256}" _superfriendo_fixture_hash_length)
if(NOT _superfriendo_fixture_hash_length EQUAL 64 OR NOT _superfriendo_fixture_content_sha256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "superfriendo: source fixture ledger has no valid s0-diag-pass identity")
endif()

set(_superfriendo_profile "${_superfriendo_prefix}/share/superfriendo/profiles/s0-ntsc-lorom.profile")
if(NOT EXISTS "${_superfriendo_profile}" OR IS_SYMLINK "${_superfriendo_profile}")
  message(FATAL_ERROR "superfriendo: installed profile is missing or is a symlink")
endif()
file(SHA256 "${_superfriendo_profile}" _superfriendo_profile_sha256)
string(LENGTH "${_superfriendo_profile_sha256}" _superfriendo_profile_hash_length)
if(NOT _superfriendo_profile_hash_length EQUAL 64 OR NOT _superfriendo_profile_sha256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "superfriendo: installed profile hash is invalid")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef _superfriendo_nonce)
set(_superfriendo_identity_tmp "${_superfriendo_share}/.source-identity.${_superfriendo_nonce}.stage")
file(WRITE "${_superfriendo_identity_tmp}"
  "format=superfriendo-source-identity-v1\n"
  "source_commit=${_superfriendo_commit}\n"
  "source_tree_sha256=${_superfriendo_tree}\n"
  "worktree=${_superfriendo_worktree}\n"
  "build_id=${SUPERFRIENDO_PACKAGE_BUILD_ID}\n"
  "compiler=${SUPERFRIENDO_PACKAGE_COMPILER}\n"
  "target=${SUPERFRIENDO_PACKAGE_TARGET}\n"
  "cmake_version=${SUPERFRIENDO_PACKAGE_CMAKE_VERSION}\n"
  "flags_sha256=${SUPERFRIENDO_PACKAGE_FLAGS_SHA256}\n"
  "profile_sha256=${_superfriendo_profile_sha256}\n"
  "fixture_id=s0-diag-pass\n"
  "fixture_ledger_sha256=${_superfriendo_ledger_sha256}\n"
  "fixture_content_sha256=${_superfriendo_fixture_content_sha256}\n")
file(RENAME "${_superfriendo_identity_tmp}" "${_superfriendo_share}/source-identity.tsv")

list(SORT _superfriendo_expected)
file(GLOB_RECURSE _superfriendo_actual LIST_DIRECTORIES FALSE RELATIVE "${_superfriendo_prefix}" "${_superfriendo_prefix}/*")
list(SORT _superfriendo_actual)
if(NOT _superfriendo_actual STREQUAL _superfriendo_expected)
  message(FATAL_ERROR "superfriendo: installed payload inventory differs from the explicit package inventory")
endif()

set(_superfriendo_manifest_tmp "${_superfriendo_share}/.package.${_superfriendo_nonce}.stage")
file(WRITE "${_superfriendo_manifest_tmp}" "format=superfriendo-package-manifest-v1\n")
foreach(_superfriendo_relative IN LISTS _superfriendo_expected)
  set(_superfriendo_path "${_superfriendo_prefix}/${_superfriendo_relative}")
  if(IS_SYMLINK "${_superfriendo_path}" OR NOT EXISTS "${_superfriendo_path}")
    file(REMOVE "${_superfriendo_manifest_tmp}")
    message(FATAL_ERROR "superfriendo: package payload is missing or not a regular file: ${_superfriendo_relative}")
  endif()
  file(SHA256 "${_superfriendo_path}" _superfriendo_payload_sha256)
  string(LENGTH "${_superfriendo_payload_sha256}" _superfriendo_payload_hash_length)
  if(NOT _superfriendo_payload_hash_length EQUAL 64 OR NOT _superfriendo_payload_sha256 MATCHES "^[0-9a-f]+$")
    file(REMOVE "${_superfriendo_manifest_tmp}")
    message(FATAL_ERROR "superfriendo: package payload hash is invalid: ${_superfriendo_relative}")
  endif()
  file(APPEND "${_superfriendo_manifest_tmp}" "${_superfriendo_payload_sha256}\t${_superfriendo_relative}\n")
endforeach()
file(RENAME "${_superfriendo_manifest_tmp}" "${_superfriendo_share}/package.sha256")
