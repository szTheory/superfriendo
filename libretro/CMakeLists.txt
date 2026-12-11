cmake_minimum_required(VERSION 3.25)
project(xkq_libretro C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# macOS arm64 remains the qualified host. A Linux x86_64 preview build is also supported:
# the same sources, the same pinned 25-symbol export list (via a GNU ld version script),
# and the same installed-package consumer. The Linux module is smoke-qualified only; it is
# not a hardware, compatibility or accuracy claim.
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
  message(FATAL_ERROR "xkq_libretro requires CMAKE_OSX_ARCHITECTURES=arm64 on macOS")
endif()
if(APPLE)
  set(XKQ_LIBRETRO_SUFFIX ".dylib")
else()
  set(XKQ_LIBRETRO_SUFFIX ".so")
  # glibc in strict -std=c17 hides O_NOFOLLOW, lstat, fchmod and realpath, which macOS
  # exposes by default. _GNU_SOURCE enables the declarations without changing the standard.
  add_compile_definitions(_GNU_SOURCE)
endif()
if(NOT DEFINED XKQ_PREFIX OR XKQ_PREFIX STREQUAL "")
  message(FATAL_ERROR "Set XKQ_PREFIX to a relocated xkq install prefix")
endif()

# This must remain a separate installed-package consumer. The probe uses the exact same public
# import and link path as the eventual product, while proving that every resolved input stays in
# the moved prefix rather than finding a source-tree or cached alternate copy.
find_package(xkq CONFIG REQUIRED NO_DEFAULT_PATH PATHS "${XKQ_PREFIX}/lib/cmake/xkq")

get_filename_component(_xkq_prefix_real "${XKQ_PREFIX}" REALPATH)
get_filename_component(_xkq_config_real "${xkq_DIR}/xkqConfig.cmake" REALPATH)
if(NOT IS_DIRECTORY "${_xkq_prefix_real}" OR NOT EXISTS "${_xkq_config_real}")
  message(FATAL_ERROR "xkq package did not resolve from an installed prefix")
endif()

function(xkq_assert_under_prefix label input_path output_name)
  get_filename_component(_resolved "${input_path}" REALPATH)
  string(FIND "${_resolved}" "${_xkq_prefix_real}/" _prefix_position)
  if(NOT _prefix_position EQUAL 0)
    message(FATAL_ERROR "${label} resolves outside XKQ_PREFIX: ${_resolved}")
  endif()
  string(FIND "${_resolved}" "${CMAKE_SOURCE_DIR}/" _source_position)
  if(_source_position EQUAL 0)
    message(FATAL_ERROR "${label} resolves into the source tree: ${_resolved}")
  endif()
  set(${output_name} "${_resolved}" PARENT_SCOPE)
endfunction()

xkq_assert_under_prefix("xkq config" "${_xkq_config_real}" _xkq_config_checked)
get_target_property(_xkq_includes xkq::xkq INTERFACE_INCLUDE_DIRECTORIES)
if(NOT _xkq_includes)
  message(FATAL_ERROR "xkq::xkq has no public include directory")
endif()
list(GET _xkq_includes 0 _xkq_include)
xkq_assert_under_prefix("xkq public include" "${_xkq_include}" _xkq_include_checked)
if(NOT EXISTS "${_xkq_include_checked}/xkq/xkq.h")
  message(FATAL_ERROR "xkq public header is missing from the resolved include directory")
endif()

get_target_property(_xkq_imported_configs xkq::xkq IMPORTED_CONFIGURATIONS)
if(NOT _xkq_imported_configs)
  set(_xkq_imported_configs NOCONFIG)
endif()
set(_xkq_archive "")
foreach(_xkq_config IN LISTS _xkq_imported_configs)
  get_target_property(_xkq_candidate xkq::xkq "IMPORTED_LOCATION_${_xkq_config}")
  if(_xkq_candidate AND EXISTS "${_xkq_candidate}")
    set(_xkq_archive "${_xkq_candidate}")
    break()
  endif()
endforeach()
if(NOT _xkq_archive)
  get_target_property(_xkq_archive xkq::xkq IMPORTED_LOCATION)
endif()
if(NOT _xkq_archive OR NOT EXISTS "${_xkq_archive}")
  message(FATAL_ERROR "xkq::xkq has no existing imported archive")
endif()
xkq_assert_under_prefix("xkq imported archive" "${_xkq_archive}" _xkq_archive_checked)

file(WRITE "${CMAKE_BINARY_DIR}/package-evidence.txt"
  "config=${_xkq_config_checked}\narchive=${_xkq_archive_checked}\ninclude=${_xkq_include_checked}\n")

option(XKQ_LIBRETRO_PROBE_ONLY "Build only the installed-package module-link probe" OFF)
if(XKQ_LIBRETRO_PROBE_ONLY)
  add_library(xkq_libretro_link_probe MODULE tests/link_probe.c)
  target_include_directories(xkq_libretro_link_probe PRIVATE third_party)
  target_link_libraries(xkq_libretro_link_probe PRIVATE xkq::xkq)
  target_compile_options(xkq_libretro_link_probe PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
  set_target_properties(xkq_libretro_link_probe PROPERTIES
    OUTPUT_NAME xkq_libretro_link_probe
    PREFIX ""
    SUFFIX "${XKQ_LIBRETRO_SUFFIX}"
  )

  # This loader deliberately has no xkq::xkq dependency. It loads the MODULE with RTLD_NOW and
  # calls the probe entry point, so the archive is checked at both link and load time.
  add_executable(xkq_link_probe_loader tests/link_probe.c)
  target_include_directories(xkq_link_probe_loader PRIVATE third_party)
  target_compile_definitions(xkq_link_probe_loader PRIVATE XKQ_LINK_PROBE_LOADER=1)
  target_compile_options(xkq_link_probe_loader PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
else()
  option(XKQ_LIBRETRO_BUILD_TESTS "Build the dynamically loaded mock frontend" OFF)

  set(_xkq_libretro_exports
    _retro_api_version
    _retro_set_environment
    _retro_set_video_refresh
    _retro_set_audio_sample
    _retro_set_audio_sample_batch
    _retro_set_input_poll
    _retro_set_input_state
    _retro_init
    _retro_deinit
    _retro_get_system_info
    _retro_get_system_av_info
    _retro_set_controller_port_device
    _retro_reset
    _retro_run
    _retro_serialize_size
    _retro_serialize
    _retro_unserialize
    _retro_cheat_reset
    _retro_cheat_set
    _retro_load_game
    _retro_load_game_special
    _retro_unload_game
    _retro_get_region
    _retro_get_memory_data
    _retro_get_memory_size
  )
  set(_xkq_libretro_export_list "${CMAKE_CURRENT_BINARY_DIR}/xkq_libretro.exports")
  file(WRITE "${_xkq_libretro_export_list}" "")
  foreach(_xkq_export IN LISTS _xkq_libretro_exports)
    file(APPEND "${_xkq_libretro_export_list}" "${_xkq_export}\n")
  endforeach()

  add_library(xkq_libretro MODULE xkq_libretro.c)
  target_include_directories(xkq_libretro PRIVATE third_party)
  target_link_libraries(xkq_libretro PRIVATE xkq::xkq)
  target_compile_options(xkq_libretro PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
  if(APPLE)
    target_link_options(xkq_libretro PRIVATE "-Wl,-exported_symbols_list,${_xkq_libretro_export_list}")
  else()
    # GNU ld version script generated from the same pinned list. The list is Mach-O
    # spelling (_retro_api_version); ELF has no leading underscore.
    set(_xkq_libretro_version_script "${CMAKE_CURRENT_BINARY_DIR}/xkq_libretro.map")
    file(WRITE "${_xkq_libretro_version_script}" "{ global:\n")
    foreach(_xkq_export IN LISTS _xkq_libretro_exports)
      string(REGEX REPLACE "^_" "" _xkq_elf_export "${_xkq_export}")
      file(APPEND "${_xkq_libretro_version_script}" "  ${_xkq_elf_export};\n")
    endforeach()
    file(APPEND "${_xkq_libretro_version_script}" "local: *; };\n")
    target_link_options(xkq_libretro PRIVATE "-Wl,--version-script,${_xkq_libretro_version_script}")
  endif()
  set_target_properties(xkq_libretro PROPERTIES
    OUTPUT_NAME xkq_libretro
    PREFIX ""
    SUFFIX "${XKQ_LIBRETRO_SUFFIX}"
    C_VISIBILITY_PRESET hidden
  )

  if(XKQ_LIBRETRO_BUILD_TESTS)
    add_executable(xkq_libretro_mock tests/mock_frontend.c)
    target_include_directories(xkq_libretro_mock PRIVATE third_party)
    target_link_libraries(xkq_libretro_mock PRIVATE xkq::xkq ${CMAKE_DL_LIBS})
    target_compile_options(xkq_libretro_mock PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)

    # Deliberately separate module with private allocator/test hooks. The product module above
    # remains linked against its pinned 25-symbol export list and has no fault-control surface.
    add_library(xkq_libretro_fault MODULE xkq_libretro.c)
    target_include_directories(xkq_libretro_fault PRIVATE third_party)
    target_compile_definitions(xkq_libretro_fault PRIVATE XKQ_LIBRETRO_TESTING=1)
    target_link_libraries(xkq_libretro_fault PRIVATE xkq::xkq)
    target_compile_options(xkq_libretro_fault PRIVATE -Wall -Wextra -Wconversion -Wshadow -fwrapv)
    set_target_properties(xkq_libretro_fault PROPERTIES
      OUTPUT_NAME xkq_libretro_fault
      PREFIX ""
      SUFFIX "${XKQ_LIBRETRO_SUFFIX}"
      C_VISIBILITY_PRESET hidden
    )
    add_dependencies(xkq_libretro_mock xkq_libretro_fault)
  endif()
endif()
