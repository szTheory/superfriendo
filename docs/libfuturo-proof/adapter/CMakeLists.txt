# SCRATCH, NON-QUALIFYING, NOT PART OF THE PRODUCT. Newly authored for Superfriendo Phase 5.
# Minimal out-of-tree build used by scripts/libfuturo-adapter-proof.sh. It compiles libfuturo's dispatcher source
# unmodified (read from the scratch clone, public entry points renamed by -D) with LF_WEB_BUILD so the
# network-fetched Nesturbator branches are excluded, and links the installed xkq CMake package.
cmake_minimum_required(VERSION 3.25)
project(xkq_lf_adapter_proof LANGUAGES C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
foreach(var LF_SRC XKQ_PREFIX XKQ_CONSUMER_SRC)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "${var} must be set")
  endif()
endforeach()
find_package(xkq CONFIG REQUIRED NO_DEFAULT_PATH PATHS "${XKQ_PREFIX}")
set(RENAMES lf_get_profile lf_get_capability lf_create lf_destroy lf_set_input lf_load lf_advance lf_copy_media
  lf_import_media lf_get_snapshot_size lf_capture_snapshot lf_restore_snapshot)
set(RENAME_DEFS "")
foreach(name IN LISTS RENAMES)
  string(REPLACE "lf_" "lf_base_" renamed "${name}")
  list(APPEND RENAME_DEFS "${name}=${renamed}")
endforeach()
add_library(lf_base STATIC "${LF_SRC}/src/synthetic.c")
target_include_directories(lf_base PRIVATE "${LF_SRC}/include" "${LF_SRC}/src")
target_compile_definitions(lf_base PRIVATE LF_WEB_BUILD=1 ${RENAME_DEFS})
add_executable(xkq_adapter_proof xkq_adapter.c xkq_dispatch.c xkq_adapter_proof.c "${XKQ_CONSUMER_SRC}/sha256.c")
target_include_directories(xkq_adapter_proof PRIVATE "${LF_SRC}/include" "${CMAKE_CURRENT_SOURCE_DIR}" "${XKQ_CONSUMER_SRC}")
target_link_libraries(xkq_adapter_proof PRIVATE lf_base xkq::xkq)
target_compile_options(xkq_adapter_proof PRIVATE -Wall -Wextra)
