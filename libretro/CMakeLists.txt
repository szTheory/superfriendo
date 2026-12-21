cmake_minimum_required(VERSION 3.25)
project(superfriendo_libretro C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# macOS arm64 remains the qualified host. A Linux x86_64 preview build is also supported:
# the same sources, the same pinned 25-symbol export list (via a GNU ld version script),
# and the same installed-package consumer. The Linux module is smoke-qualified only; it is
# not a hardware, compatibility or accuracy claim.
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
  message(FATAL_ERROR "superfriendo_libretro requires CMAKE_OSX_ARCHITECTURES=arm64 on macOS")
endif()
if(APPLE)
  set(SUPERFRIENDO_LIBRETRO_SUFFIX ".dylib")
else()
  set(SUPERFRIENDO_LIBRETRO_SUFFIX ".so")
  # glibc in strict -std=c17 hides O_NOFOLLOW, lstat, fchmod and realpath, which macOS
  # exposes by default. _GNU_SOURCE enables the declarations without changing the standard.
  add_compile_definitions(_GNU_SOURCE)
endif()
if(NOT DEFINED SUPERFRIENDO_PREFIX OR SUPERFRIENDO_PREFIX STREQUAL "")
  message(FATAL_ERROR "Set SUPERFRIENDO_PREFIX to a relocated superfriendo install prefix")
endif()

# This must remain a separate installed-package consumer. The probe uses the exact same public
# import and link path as the eventual product, while proving that every resolved input stays in
# the moved prefix rather than finding a source-tree or cached alternate copy.
find_package(superfriendo CONFIG REQUIRED NO_DEFAULT_PATH PATHS "${SUPERFRIENDO_PREFIX}/lib/cmake/superfriendo")

get_filename_component(_superfriendo_prefix_real "${SUPERFRIENDO_PREFIX}" REALPATH)
get_filename_component(_superfriendo_config_real "${superfriendo_DIR}/superfriendoConfig.cmake" REALPATH)
if(NOT IS_DIRECTORY "${_superfriendo_prefix_real}" OR NOT EXISTS "${_superfriendo_config_real}")
  message(FATAL_ERROR "superfriendo package did not resolve from an installed prefix")
endif()

function(superfriendo_assert_under_prefix label input_path output_name)
  get_filename_component(_resolved "${input_path}" REALPATH)
  string(FIND "${_resolved}" "${_superfriendo_prefix_real}/" _prefix_position)
  if(NOT _prefix_position EQUAL 0)
    message(FATAL_ERROR "${label} resolves outside SUPERFRIENDO_PREFIX: ${_resolved}")
  endif()
  string(FIND "${_resolved}" "${CMAKE_SOURCE_DIR}/" _source_position)
  if(_source_position EQUAL 0)
    message(FATAL_ERROR "${label} resolves into the source tree: ${_resolved}")
  endif()
  set(${output_name} "${_resolved}" PARENT_SCOPE)
endfunction()

superfriendo_assert_under_prefix("superfriendo config" "${_superfriendo_config_real}" _superfriendo_config_checked)
get_target_property(_superfriendo_includes superfriendo::superfriendo INTERFACE_INCLUDE_DIRECTORIES)
if(NOT _superfriendo_includes)
  message(FATAL_ERROR "superfriendo::superfriendo has no public include directory")
endif()
list(GET _superfriendo_includes 0 _superfriendo_include)
superfriendo_assert_under_prefix("superfriendo public include" "${_superfriendo_include}" _superfriendo_include_checked)
if(NOT EXISTS "${_superfriendo_include_checked}/superfriendo/superfriendo.h")
  message(FATAL_ERROR "superfriendo public header is missing from the resolved include directory")
endif()

get_target_property(_superfriendo_imported_configs superfriendo::superfriendo IMPORTED_CONFIGURATIONS)
if(NOT _superfriendo_imported_configs)
  set(_superfriendo_imported_configs NOCONFIG)
endif()
set(_superfriendo_archive "")
foreach(_superfriendo_config IN LISTS _superfriendo_imported_configs)
  get_target_property(_superfriendo_candidate superfriendo::superfriendo "IMPORTED_LOCATION_${_superfriendo_config}")
  if(_superfriendo_candidate AND EXISTS "${_superfriendo_candidate}")
    set(_superfriendo_archive "${_superfriendo_candidate}")
    break()
  endif()
endforeach()
if(NOT _superfriendo_archive)
  get_target_property(_superfriendo_archive superfriendo::superfriendo IMPORTED_LOCATION)
endif()
if(NOT _superfriendo_archive OR NOT EXISTS "${_superfriendo_archive}")
  message(FATAL_ERROR "superfriendo::superfriendo has no existing imported archive")
endif()
superfriendo_assert_under_prefix("superfriendo imported archive" "${_superfriendo_archive}" _superfriendo_archive_checked)

file(WRITE "${CMAKE_BINARY_DIR}/package-evidence.txt"
  "config=${_superfriendo_config_checked}\narchive=${_superfriendo_archive_checked}\ninclude=${_superfriendo_include_checked}\n")

option(SUPERFRIENDO_LIBRETRO_PROBE_ONLY "Build only the installed-package module-link probe" OFF)
if(SUPERFRIENDO_LIBRETRO_PROBE_ONLY)
  add_library(superfriendo_libretro_link_probe MODULE tests/link_probe.c)
  target_include_directories(superfriendo_libretro_link_probe PRIVATE third_party)
  target_link_libraries(superfriendo_libretro_link_probe PRIVATE superfriendo::superfriendo)
  target_compile_options(superfriendo_libretro_link_probe PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
  set_target_properties(superfriendo_libretro_link_probe PROPERTIES
    OUTPUT_NAME superfriendo_libretro_link_probe
    PREFIX ""
    SUFFIX "${SUPERFRIENDO_LIBRETRO_SUFFIX}"
  )

  # This loader deliberately has no superfriendo::superfriendo dependency. It loads the MODULE with RTLD_NOW and
  # calls the probe entry point, so the archive is checked at both link and load time.
  add_executable(superfriendo_link_probe_loader tests/link_probe.c)
  target_include_directories(superfriendo_link_probe_loader PRIVATE third_party)
  target_compile_definitions(superfriendo_link_probe_loader PRIVATE SUPERFRIENDO_LINK_PROBE_LOADER=1)
  target_compile_options(superfriendo_link_probe_loader PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
else()
  option(SUPERFRIENDO_LIBRETRO_BUILD_TESTS "Build the dynamically loaded mock frontend" OFF)

  # The pinned export set lives in exactly one tracked file. Its comment header is ignored
  # by the REGEX; the Mach-O spelling (leading underscore) is stripped for the ELF version
  # script below. Fail closed if the list is absent or drifts from the approved 25.
  set(_superfriendo_libretro_exports_file "${CMAKE_CURRENT_SOURCE_DIR}/../checks/libretro-exports.expected")
  if(NOT EXISTS "${_superfriendo_libretro_exports_file}")
    message(FATAL_ERROR "superfriendo_libretro export list is missing: ${_superfriendo_libretro_exports_file}")
  endif()
  file(STRINGS "${_superfriendo_libretro_exports_file}" _superfriendo_libretro_exports REGEX "^_retro_")
  list(LENGTH _superfriendo_libretro_exports _superfriendo_libretro_export_count)
  if(NOT _superfriendo_libretro_export_count EQUAL 25)
    message(FATAL_ERROR "superfriendo_libretro export list must contain exactly 25 _retro_ symbols, found ${_superfriendo_libretro_export_count}")
  endif()
  set(_superfriendo_libretro_export_list "${CMAKE_CURRENT_BINARY_DIR}/superfriendo_libretro.exports")
  file(WRITE "${_superfriendo_libretro_export_list}" "")
  foreach(_superfriendo_export IN LISTS _superfriendo_libretro_exports)
    file(APPEND "${_superfriendo_libretro_export_list}" "${_superfriendo_export}\n")
  endforeach()

  add_library(superfriendo_libretro MODULE superfriendo_libretro.c)
  target_include_directories(superfriendo_libretro PRIVATE third_party)
  target_link_libraries(superfriendo_libretro PRIVATE superfriendo::superfriendo)
  target_compile_options(superfriendo_libretro PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
  if(APPLE)
    target_link_options(superfriendo_libretro PRIVATE "-Wl,-exported_symbols_list,${_superfriendo_libretro_export_list}")
  else()
    # GNU ld version script generated from the same pinned list. The list is Mach-O
    # spelling (_retro_api_version); ELF has no leading underscore.
    set(_superfriendo_libretro_version_script "${CMAKE_CURRENT_BINARY_DIR}/superfriendo_libretro.map")
    file(WRITE "${_superfriendo_libretro_version_script}" "{ global:\n")
    foreach(_superfriendo_export IN LISTS _superfriendo_libretro_exports)
      string(REGEX REPLACE "^_" "" _superfriendo_elf_export "${_superfriendo_export}")
      file(APPEND "${_superfriendo_libretro_version_script}" "  ${_superfriendo_elf_export};\n")
    endforeach()
    file(APPEND "${_superfriendo_libretro_version_script}" "local: *; };\n")
    # --no-undefined-version fails the link if the version script names a symbol that does
    # not exist (a rename or typo), instead of silently localizing it; -z defs rejects any
    # unresolved reference at link time.
    target_link_options(superfriendo_libretro PRIVATE
      "-Wl,--version-script,${_superfriendo_libretro_version_script}"
      "-Wl,--no-undefined-version"
      "-Wl,-z,defs")
  endif()
  set_target_properties(superfriendo_libretro PROPERTIES
    OUTPUT_NAME superfriendo_libretro
    PREFIX ""
    SUFFIX "${SUPERFRIENDO_LIBRETRO_SUFFIX}"
    C_VISIBILITY_PRESET hidden
  )

  if(SUPERFRIENDO_LIBRETRO_BUILD_TESTS)
    add_executable(superfriendo_libretro_mock tests/mock_frontend.c)
    target_include_directories(superfriendo_libretro_mock PRIVATE third_party)
    target_link_libraries(superfriendo_libretro_mock PRIVATE superfriendo::superfriendo ${CMAKE_DL_LIBS})
    target_compile_options(superfriendo_libretro_mock PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)

    # Deliberately separate module with private allocator/test hooks. The product module above
    # remains linked against its pinned 25-symbol export list and has no fault-control surface.
    add_library(superfriendo_libretro_fault MODULE superfriendo_libretro.c)
    target_include_directories(superfriendo_libretro_fault PRIVATE third_party)
    target_compile_definitions(superfriendo_libretro_fault PRIVATE SUPERFRIENDO_LIBRETRO_TESTING=1)
    target_link_libraries(superfriendo_libretro_fault PRIVATE superfriendo::superfriendo)
    target_compile_options(superfriendo_libretro_fault PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
    set_target_properties(superfriendo_libretro_fault PROPERTIES
      OUTPUT_NAME superfriendo_libretro_fault
      PREFIX ""
      SUFFIX "${SUPERFRIENDO_LIBRETRO_SUFFIX}"
      C_VISIBILITY_PRESET hidden
    )
    add_dependencies(superfriendo_libretro_mock superfriendo_libretro_fault)
  endif()
endif()
