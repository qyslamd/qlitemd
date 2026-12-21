# Apply local patches to extracted third-party sources.
#
# Patches live in QLITEMD_THIRDPARTY_DIR/patches/<name>/*.patch and are
# applied in filename order with git apply. A combined state file records
# the archive SHA256 and patch contents; a changed archive or patch set
# re-extracts the source tree before replaying patches.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/extract_dependencies.cmake")

set(QLITEMD_PATCHES_DIR "${QLITEMD_THIRDPARTY_DIR}/patches")
find_program(GIT_EXECUTABLE NAMES git)
if(NOT GIT_EXECUTABLE)
    message(FATAL_ERROR
        "qlitemd: third-party patches require git, but git was not found in PATH")
endif()

function(qlitemd_apply_dependency_patches name archive source_dir)
    file(GLOB _patches "${QLITEMD_PATCHES_DIR}/${name}/*.patch")
    list(SORT _patches)
    file(SHA256 "${archive}" _archive_sha)
    set(_state "${name}|${_archive_sha}")
    foreach(_patch IN LISTS _patches)
        get_filename_component(_patch_name "${_patch}" NAME)
        file(SHA256 "${_patch}" _patch_sha)
        string(APPEND _state "|${_patch_name}:${_patch_sha}")
    endforeach()
    set(_state_file "${source_dir}/.qlitemd_patch_state")
    if(EXISTS "${_state_file}")
        file(READ "${_state_file}" _stored_state)
        if(_stored_state STREQUAL "${_state}\n")
            message(STATUS "qlitemd: ${name} patches already applied")
            return()
        endif()
    endif()

    # A previous partially patched or differently patched tree must be reset
    # from the clean archive before applying the current patch set.
    file(GLOB _applied_markers "${source_dir}/.patch_applied_*")
    set(_archive_marker "${source_dir}/.qlitemd_archive_sha256")
    if(NOT EXISTS "${source_dir}" OR _applied_markers OR NOT EXISTS "${_archive_marker}")
        qlitemd_extract_archive("${archive}" "${source_dir}" FORCE)
    else()
        file(READ "${_archive_marker}" _stored_archive_sha)
        string(STRIP "${_stored_archive_sha}" _stored_archive_sha)
        if(NOT "${_stored_archive_sha}" STREQUAL "${_archive_sha}")
            qlitemd_extract_archive("${archive}" "${source_dir}" FORCE)
        endif()
    endif()

    foreach(_patch IN LISTS _patches)
        get_filename_component(_patch_name "${_patch}" NAME)
        string(REGEX REPLACE "\\.patch$" "" _stem "${_patch_name}")
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env
                "GIT_CEILING_DIRECTORIES=${QLITEMD_THIRDPARTY_EXTRACT_ROOT}"
                "${GIT_EXECUTABLE}" -c core.autocrlf=false
                apply --ignore-whitespace -p1 "${_patch}"
            WORKING_DIRECTORY "${source_dir}"
            RESULT_VARIABLE _rc
            OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR
                "qlitemd: failed to apply ${name}/${_stem} to ${source_dir}:\n"
                "${_out}${_err}")
        endif()
        file(TOUCH "${source_dir}/.patch_applied_${_stem}")
        message(STATUS "qlitemd: applied ${name}/${_stem}")
    endforeach()
    file(WRITE "${_state_file}" "${_state}\n")
endfunction()

qlitemd_apply_dependency_patches(
    md4c "${QLITEMD_MD4C_ARCHIVE}" "${QLITEMD_MD4C_DIR}")
qlitemd_apply_dependency_patches(
    litehtml "${QLITEMD_LITEHTML_ARCHIVE}" "${QLITEMD_LITEHTML_DIR}")
qlitemd_apply_dependency_patches(
    qlitehtml "${QLITEMD_QLITEHTML_ARCHIVE}" "${QLITEMD_QLITEHTML_DIR}")
