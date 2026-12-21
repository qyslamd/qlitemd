# Extract pinned third-party source archives for md4c, litehtml and qlitehtml.
#
# Archives live in QLITEMD_THIRDPARTY_DIR and are extracted to the same stem
# under QLITEMD_THIRDPARTY_EXTRACT_ROOT (default: the archive directory, like
# qwidget-new-ui). Extraction is idempotent: a matching archive SHA256 marker
# skips work, a changed archive or FORCE re-extracts the directory.
include_guard(GLOBAL)

get_filename_component(_qlitemd_3rdparty_default
    "${CMAKE_CURRENT_LIST_DIR}/../3rdparty" ABSOLUTE)
set(QLITEMD_THIRDPARTY_DIR "${_qlitemd_3rdparty_default}" CACHE PATH
    "Directory containing qlitemd third-party source archives")
set(QLITEMD_THIRDPARTY_EXTRACT_ROOT "${QLITEMD_THIRDPARTY_DIR}" CACHE PATH
    "Directory where qlitemd third-party archives are extracted")

set(QLITEMD_MD4C_ARCHIVE
    "${QLITEMD_THIRDPARTY_DIR}/md4c-0.6.0.zip")
set(QLITEMD_LITEHTML_ARCHIVE
    "${QLITEMD_THIRDPARTY_DIR}/litehtml-0.10.tar.gz")
set(QLITEMD_QLITEHTML_ARCHIVE
    "${QLITEMD_THIRDPARTY_DIR}/qlitehtml-180e3eb.tar.gz")

set(QLITEMD_MD4C_DIR
    "${QLITEMD_THIRDPARTY_EXTRACT_ROOT}/md4c-0.6.0")
set(QLITEMD_LITEHTML_DIR
    "${QLITEMD_THIRDPARTY_EXTRACT_ROOT}/litehtml-0.10")
set(QLITEMD_QLITEHTML_DIR
    "${QLITEMD_THIRDPARTY_EXTRACT_ROOT}/qlitehtml-180e3eb")

function(qlitemd_extract_archive archive target_dir)
    cmake_parse_arguments(ARG "FORCE" "" "" ${ARGN})
    if(NOT EXISTS "${archive}")
        message(FATAL_ERROR "qlitemd: missing third-party archive: ${archive}")
    endif()

    file(SHA256 "${archive}" _archive_sha)
    set(_marker "${target_dir}/.qlitemd_archive_sha256")
    if(EXISTS "${_marker}" AND NOT ARG_FORCE)
        file(READ "${_marker}" _stored_sha)
        string(STRIP "${_stored_sha}" _stored_sha)
        if(_stored_sha STREQUAL _archive_sha)
            return()
        endif()
    endif()

    set(_tmp "${target_dir}.qlitemd-extracting")
    file(REMOVE_RECURSE "${_tmp}" "${target_dir}")
    file(MAKE_DIRECTORY "${_tmp}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar xf "${archive}"
        WORKING_DIRECTORY "${_tmp}"
        RESULT_VARIABLE _rc
        OUTPUT_QUIET
        ERROR_VARIABLE _err)
    if(NOT _rc EQUAL 0)
        file(REMOVE_RECURSE "${_tmp}")
        message(FATAL_ERROR
            "qlitemd: failed to extract ${archive}: ${_err}")
    endif()

    # Archives carry one top-level directory (md4c-0.6.0/, litehtml-0.10/,
    # qlitehtml-180e3eb/). Rename it to the requested target path so hidden
    # files survive without a wildcard copy.
    file(GLOB _children LIST_DIRECTORIES true "${_tmp}/*")
    list(LENGTH _children _child_count)
    if(_child_count EQUAL 1 AND IS_DIRECTORY "${_children}")
        file(MAKE_DIRECTORY "${QLITEMD_THIRDPARTY_EXTRACT_ROOT}")
        file(RENAME "${_children}" "${target_dir}")
        file(REMOVE_RECURSE "${_tmp}")
    else()
        file(MAKE_DIRECTORY "${QLITEMD_THIRDPARTY_EXTRACT_ROOT}")
        file(RENAME "${_tmp}" "${target_dir}")
    endif()
    file(WRITE "${_marker}" "${_archive_sha}\n")
    get_filename_component(_archive_name "${archive}" NAME)
    message(STATUS "qlitemd: extracted ${_archive_name} -> ${target_dir}")
endfunction()

qlitemd_extract_archive("${QLITEMD_MD4C_ARCHIVE}" "${QLITEMD_MD4C_DIR}")
qlitemd_extract_archive("${QLITEMD_LITEHTML_ARCHIVE}" "${QLITEMD_LITEHTML_DIR}")
qlitemd_extract_archive("${QLITEMD_QLITEHTML_ARCHIVE}" "${QLITEMD_QLITEHTML_DIR}")
