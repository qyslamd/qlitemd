cmake_minimum_required(VERSION 3.19)

project(qlitemd VERSION 0.9.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(APP_TARGET_PREFIX qlitemd)

include(cmake/extract_dependencies.cmake)
include(cmake/patch_dependencies.cmake)

# qlitemd_mdhtml_c is a shared library that embeds the static core and its
# static dependencies, so every in-tree static target must be PIC on ELF.
# MSVC ignores this property.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# 原生 .so 与可执行文件放在同一目录（见 qlitemd_runtime_dlls），
# 用 $ORIGIN 让 Linux 加载器从可执行文件所在目录解析依赖
if(NOT WIN32)
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
    set(CMAKE_BUILD_RPATH "$ORIGIN")
endif()

if(MSVC)
    # Standalone builds default to /MD for Qt's release binaries. When
    # embedded with add_subdirectory(), leave the variable untouched so
    # qlitemd follows the host's value (including its Debug /MDd default).
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR
       AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    endif()
    add_compile_definitions(NOMINMAX)
    add_compile_options(/utf-8)
endif()

# Third-party projects do not ship install rules in this repository. CMake
# still emits include() lines for their build directories, so leave a small
# placeholder instead of failing during `cmake --install`.
function(qlitemd_skip_subdir_install build_subdir)
    set(_install_script
        "${PROJECT_BINARY_DIR}/${build_subdir}/cmake_install.cmake")
    if(NOT EXISTS "${_install_script}")
        file(WRITE "${_install_script}"
            "# qlitemd: third-party install rules are disabled\n")
    endif()
endfunction()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(QLITEMD_IS_TOP_LEVEL ON)
else()
    set(QLITEMD_IS_TOP_LEVEL OFF)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/mdhtml/CMakeLists.txt")
    set(_qlitemd_tests_default ${QLITEMD_IS_TOP_LEVEL})
else()
    set(_qlitemd_tests_default OFF)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/qt_md_viewer/CMakeLists.txt")
    set(_qlitemd_viewer_default ${QLITEMD_IS_TOP_LEVEL})
else()
    set(_qlitemd_viewer_default OFF)
endif()

option(QLITEMD_BUILD_TESTS "Build qlitemd tests" ${_qlitemd_tests_default})
option(QLITEMD_BUILD_SHELL_DEMOS
    "Build QWindowKit shell integration demos" OFF)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/qt_markdown_view/CMakeLists.txt")
    set(_qlitemd_qt_widget_default ON)
else()
    set(_qlitemd_qt_widget_default OFF)
endif()
option(QLITEMD_BUILD_QT_WIDGET
    "Build the Qt markdown_view component" ${_qlitemd_qt_widget_default})
option(QLITEMD_BUILD_QT_MD_VIEWER
    "Build the qt_md_viewer application" ${_qlitemd_viewer_default})
# 旧名兼容：早先的构建脚本与 CI 仍会传 QLITEMD_BUILD_MD_VIEWER
if(DEFINED QLITEMD_BUILD_MD_VIEWER)
    set(QLITEMD_BUILD_QT_MD_VIEWER ${QLITEMD_BUILD_MD_VIEWER})
endif()
option(QLITEMD_INSTALL
    "Install qlitemd targets" ${QLITEMD_IS_TOP_LEVEL})
option(QLITEMD_CORE_ONLY "Build only the Qt-free mdhtml core (no Qt)" OFF)
if(QLITEMD_CORE_ONLY)
    set(QLITEMD_BUILD_QT_WIDGET OFF CACHE BOOL
        "Build the Qt markdown_view component" FORCE)
    set(QLITEMD_BUILD_QT_MD_VIEWER OFF CACHE BOOL
        "Build the qt_md_viewer application" FORCE)
endif()
if(NOT QLITEMD_BUILD_QT_WIDGET)
    set(QLITEMD_BUILD_QT_MD_VIEWER OFF CACHE BOOL
        "Build the qt_md_viewer application" FORCE)
endif()

# 原生库目录按「平台-架构」组织：win-x64 / win-x86 / linux-x64 / linux-arm64
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _qlitemd_processor)
if(_qlitemd_processor MATCHES "^(aarch64|arm64)$")
    set(QLITEMD_ARCH arm64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(QLITEMD_ARCH x64)
else()
    set(QLITEMD_ARCH x86)
endif()
if(WIN32)
    set(QLITEMD_PLATFORM_DIR "win-${QLITEMD_ARCH}")
else()
    set(QLITEMD_PLATFORM_DIR "linux-${QLITEMD_ARCH}")
endif()

set(_qlitemd_resvg_dir "${PROJECT_SOURCE_DIR}/3rdparty/resvg")
set(_qlitemd_merman_dir "${PROJECT_SOURCE_DIR}/3rdparty/merman")
set(_qlitemd_ratex_dir "${PROJECT_SOURCE_DIR}/3rdparty/ratex")

# 本平台的原生产物文件名：Windows 是 <name>.dll，Linux 是 lib<name>.so
function(qlitemd_native_lib_name out_var lib_name)
    if(WIN32)
        set(${out_var} "${lib_name}.dll" PARENT_SCOPE)
    else()
        set(${out_var} "lib${lib_name}.so" PARENT_SCOPE)
    endif()
endfunction()
function(qlitemd_native_available out_var dir lib_name)
    qlitemd_native_lib_name(_file_name "${lib_name}")
    if(EXISTS "${dir}/bin/${QLITEMD_PLATFORM_DIR}/${_file_name}")
        set(${out_var} TRUE PARENT_SCOPE)
    else()
        set(${out_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

qlitemd_native_available(_qlitemd_has_resvg "${_qlitemd_resvg_dir}" resvg)
qlitemd_native_available(_qlitemd_has_merman "${_qlitemd_merman_dir}" merman_ffi)
qlitemd_native_available(_qlitemd_has_ratex "${_qlitemd_ratex_dir}" ratex_ffi)
if(NOT _qlitemd_has_merman OR NOT _qlitemd_has_ratex)
    message(FATAL_ERROR
        "缺少 ${QLITEMD_PLATFORM_DIR} 的 merman/ratex 预编库："
        "core 始终需要这两个原生后端")
endif()
if(NOT _qlitemd_has_resvg)
    message(STATUS
        "qlitemd: ${QLITEMD_PLATFORM_DIR} 未找到 resvg 预编库，按无 resvg 构建")
endif()

# QuickJS, RaTeX and merman are always part of the core; resvg is an
# optional public component. The renderer picks formula/Mermaid backends per
# render at runtime; SVG uses resvg when available and degrades to QtSvg in
# the Qt layer otherwise.
if(_qlitemd_has_resvg)
    set(_qlitemd_svg_desc "resvg+qtsvg (runtime switch, default resvg)")
else()
    set(_qlitemd_svg_desc "qtsvg-only")
endif()
message(STATUS
    "qlitemd backends: SVG=${_qlitemd_svg_desc}, "
    "Formula=ratex+quickjs (runtime switch), "
    "Mermaid=merman+quickjs (runtime switch), "
    "arch=${QLITEMD_ARCH}")

# Prebuilt native backends. Keep them as imported targets so the rest of the
# build never needs Rust; upgrade instructions live in their VERSION.md files.
# 平台有产物的原生库都导入并拷贝，运行时再选择是否使用。
set(_qlitemd_runtime_libs "")
set(_qlitemd_resvg_runtime_libs "")
if(_qlitemd_has_resvg)
    qlitemd_native_lib_name(_resvg_file resvg)
    add_library(qlitemd_resvg SHARED IMPORTED)
    set_target_properties(qlitemd_resvg PROPERTIES
        IMPORTED_LOCATION
            "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_resvg_file}"
        INTERFACE_INCLUDE_DIRECTORIES "${_qlitemd_resvg_dir}/include")
    if(WIN32)
        set_target_properties(qlitemd_resvg PROPERTIES
            IMPORTED_IMPLIB
                "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/resvg.dll.lib")
    endif()
    add_library(qlitemd::resvg ALIAS qlitemd_resvg)
    if(NOT WIN32)
        set_target_properties(qlitemd_resvg PROPERTIES IMPORTED_NO_SONAME TRUE)
    endif()
    list(APPEND _qlitemd_resvg_runtime_libs
        "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_resvg_file}")
endif()

qlitemd_native_lib_name(_merman_file merman_ffi)
add_library(qlitemd_merman SHARED IMPORTED)
set_target_properties(qlitemd_merman PROPERTIES
    IMPORTED_LOCATION
        "${_qlitemd_merman_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_merman_file}"
    INTERFACE_INCLUDE_DIRECTORIES "${_qlitemd_merman_dir}/include")
if(WIN32)
    set_target_properties(qlitemd_merman PROPERTIES
        IMPORTED_IMPLIB
            "${_qlitemd_merman_dir}/bin/${QLITEMD_PLATFORM_DIR}/merman_ffi.dll.lib")
endif()
add_library(qlitemd::merman ALIAS qlitemd_merman)
if(NOT WIN32)
    set_target_properties(qlitemd_merman PROPERTIES IMPORTED_NO_SONAME TRUE)
endif()
list(APPEND _qlitemd_runtime_libs
    "${_qlitemd_merman_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_merman_file}")

qlitemd_native_lib_name(_ratex_file ratex_ffi)
add_library(qlitemd_ratex SHARED IMPORTED)
set_target_properties(qlitemd_ratex PROPERTIES
    IMPORTED_LOCATION
        "${_qlitemd_ratex_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_ratex_file}"
    INTERFACE_INCLUDE_DIRECTORIES "${_qlitemd_ratex_dir}/include")
if(WIN32)
    set_target_properties(qlitemd_ratex PROPERTIES
        IMPORTED_IMPLIB
            "${_qlitemd_ratex_dir}/bin/${QLITEMD_PLATFORM_DIR}/ratex_ffi.dll.lib")
endif()
add_library(qlitemd::ratex ALIAS qlitemd_ratex)
if(NOT WIN32)
    set_target_properties(qlitemd_ratex PROPERTIES IMPORTED_NO_SONAME TRUE)
endif()
list(APPEND _qlitemd_runtime_libs
    "${_qlitemd_ratex_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_ratex_file}")

set_property(GLOBAL PROPERTY QLITEMD_RUNTIME_LIBS "${_qlitemd_runtime_libs}")
set_property(GLOBAL PROPERTY QLITEMD_RESVG_RUNTIME_LIBS
    "${_qlitemd_resvg_runtime_libs}")
list(APPEND _qlitemd_runtime_libs ${_qlitemd_resvg_runtime_libs})

# Tests and examples use different runtime directories; stage the selected
# native libraries next to each so ctest and qt_md_viewer start without a
# manually adjusted PATH/LD_LIBRARY_PATH.
if(_qlitemd_runtime_libs)
    add_custom_target(qlitemd_runtime_dlls ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/bin"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/bin/tests"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_qlitemd_runtime_libs} "${PROJECT_BINARY_DIR}/bin"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_qlitemd_runtime_libs} "${PROJECT_BINARY_DIR}/bin/tests"
        COMMENT "Stage native backend libraries"
        VERBATIM)
endif()

# Copy the native runtime backend libraries to a host target's output
# directory. Call after add_subdirectory(qlitemd) in the consuming project:
#   qlitemd_copy_runtime(my_app [RESVG|NO_RESVG])
function(qlitemd_copy_runtime target)
    if(NOT TARGET ${target})
        message(FATAL_ERROR
            "qlitemd_copy_runtime: target '${target}' does not exist")
    endif()
    set(_copy_resvg "")
    foreach(_arg IN LISTS ARGN)
        if(_arg STREQUAL "RESVG")
            set(_copy_resvg ON)
        elseif(_arg STREQUAL "NO_RESVG")
            set(_copy_resvg OFF)
        else()
            message(FATAL_ERROR
                "qlitemd_copy_runtime: unknown option '${_arg}'")
        endif()
    endforeach()
    if(_copy_resvg STREQUAL "")
        get_target_property(_link_libs ${target} LINK_LIBRARIES)
        if(_link_libs MATCHES "(^|;)qlitemd::resvg(;|$)")
            set(_copy_resvg ON)
        else()
            set(_copy_resvg OFF)
        endif()
    endif()
    get_property(_libs GLOBAL PROPERTY QLITEMD_RUNTIME_LIBS)
    if(_copy_resvg)
        get_property(_resvg_libs GLOBAL PROPERTY QLITEMD_RESVG_RUNTIME_LIBS)
        list(APPEND _libs ${_resvg_libs})
    endif()
    list(REMOVE_DUPLICATES _libs)
    if(NOT _libs)
        message(WARNING
            "qlitemd_copy_runtime: no native runtime libraries configured")
        return()
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_libs} "$<TARGET_FILE_DIR:${target}>"
        COMMENT "Copy qlitemd native runtime libraries to ${target}")
endfunction()

if(QLITEMD_BUILD_QT_WIDGET OR QLITEMD_BUILD_QT_MD_VIEWER)
    if(NOT DEFINED QLITEMD_QT_MAJOR)
        if(TARGET Qt6::Core)
            set(_qlitemd_qt_default 6)
        elseif(TARGET Qt5::Core)
            set(_qlitemd_qt_default 5)
        else()
            set(_qlitemd_qt_default 5)
        endif()
        set(QLITEMD_QT_MAJOR ${_qlitemd_qt_default} CACHE STRING
            "Qt major version (5 or 6)")
    endif()
    set(QT_VERSION_MAJOR ${QLITEMD_QT_MAJOR})
    set(_qlitemd_qt_components Core Gui Widgets Svg PrintSupport)
    if(QLITEMD_BUILD_TESTS)
        list(APPEND _qlitemd_qt_components Test)
    endif()
    if(QLITEMD_QT_MAJOR EQUAL 6)
        find_package(Qt6 REQUIRED COMPONENTS ${_qlitemd_qt_components})
    else()
        find_package(Qt5 5.12 REQUIRED COMPONENTS ${_qlitemd_qt_components})
    endif()

    include(cmake/run_app.cmake)
endif()

if(QLITEMD_BUILD_QT_WIDGET)
    # ------------------------------------------------------------ litehtml
    set(CMAKE_SKIP_INSTALL_RULES TRUE)
    add_subdirectory("${QLITEMD_LITEHTML_DIR}" "${PROJECT_BINARY_DIR}/litehtml")
    unset(CMAKE_SKIP_INSTALL_RULES)
    qlitemd_skip_subdir_install(litehtml)
    target_include_directories(litehtml SYSTEM INTERFACE
        "${QLITEMD_LITEHTML_DIR}/include"
        "${QLITEMD_LITEHTML_DIR}/src")

    # ----------------------------------------------------------- qlitehtml
    set(QLITEHTML_LIBRARY_TYPE STATIC)
    set(CMAKE_SKIP_INSTALL_RULES TRUE)
    add_subdirectory("${QLITEMD_QLITEHTML_DIR}/src"
                     "${PROJECT_BINARY_DIR}/qlitehtml")
    unset(CMAKE_SKIP_INSTALL_RULES)
    qlitemd_skip_subdir_install(qlitehtml)
    set_target_properties(qlitehtml PROPERTIES AUTOMOC ON)
endif()

# --------------------------------------------------------------- md4c
add_library(md4c STATIC
    "${QLITEMD_MD4C_DIR}/src/md4c.c"
    "${QLITEMD_MD4C_DIR}/src/md4c-html.c"
    "${QLITEMD_MD4C_DIR}/src/entity.c")
target_include_directories(md4c PUBLIC
    "${QLITEMD_MD4C_DIR}/src")
set_target_properties(md4c PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# ------------------------------------------------------------- QuickJS
# Mermaid 的 mermaid.js 回退与 MathJax 公式都依赖它，始终编入。
set(QJS_ENABLE_INSTALL OFF CACHE BOOL "Do not install QuickJS" FORCE)
add_subdirectory(3rdparty/quickjs-ng)
qlitemd_skip_subdir_install(3rdparty/quickjs-ng)

# ---------------------------------------------------- Qt-free mdhtml core
# Needs the QuickJS/qjsc targets above, so it comes after the vendored
# dependencies.
add_subdirectory(src/mdhtml)

# ------------------------------------------------------ viewer UI deps
if(QLITEMD_BUILD_QT_MD_VIEWER)
set(QWINDOWKIT_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_WIDGETS ON CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_QUICK OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_DOCUMENTATIONS OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(3rdparty/qwindowkit)
qlitemd_skip_subdir_install(3rdparty/qwindowkit)
if(NOT TARGET QWindowKit::Widgets)
    message(FATAL_ERROR "QWindowKit::Widgets target is missing")
endif()
endif()

# -------------------------------------------------------- FluentUI
if(QLITEMD_BUILD_QT_MD_VIEWER)
set(BUILD_PLUGIN OFF CACHE BOOL "" FORCE)
set(BUILD_LIBRARY ON CACHE BOOL "" FORCE)
set(BUILD_FRAMELESS ON CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_QTCREATOR_PLUGIN OFF CACHE BOOL "" FORCE)
# 只编 qt_md_viewer 用到的 ExWidgets；频谱控件依赖 kissfft，整块裁掉
set(EXWIDGETS_MINIMAL ON CACHE BOOL "" FORCE)
set(EXWIDGETS_ENABLE_SPECTRUM OFF CACHE BOOL "" FORCE)
set(CMAKE_SKIP_INSTALL_RULES TRUE)
add_subdirectory(3rdparty/fluentui)
qlitemd_skip_subdir_install(3rdparty/fluentui)
unset(CMAKE_SKIP_INSTALL_RULES)
endif()

# ------------------------------------------------------------ modules
if(QLITEMD_BUILD_QT_WIDGET)
    add_subdirectory(src/qt_markdown_view)
endif()

# ------------------------------------------------------- core SDK install
# The installed SDK is the Qt-free mdhtml core. The Qt markdown view is
# consumed from source (see tests/qt_markdown_view_consumer), not as a prebuilt
# binary component.
if(QLITEMD_INSTALL)
install(TARGETS qlitemd_mdhtml_c
    RUNTIME DESTINATION bin COMPONENT Development
    LIBRARY DESTINATION lib COMPONENT Development
    ARCHIVE DESTINATION lib COMPONENT Development)
# qt_md_viewer loads the shared C ABI library at runtime, so the viewer's
# Runtime component must ship it as well.
install(TARGETS qlitemd_mdhtml_c
    RUNTIME DESTINATION bin COMPONENT Runtime
    LIBRARY DESTINATION lib COMPONENT Runtime)

# Only the stable C ABI header ships in the SDK. C++ core headers stay in the
# repository for internal use.
install(FILES src/mdhtml/mdhtml_c.h
    DESTINATION include/qlitemd
    COMPONENT Development)
if(_qlitemd_has_resvg)
    install(FILES 3rdparty/resvg/include/resvg.h
        DESTINATION include/qlitemd
        COMPONENT Development)
endif()

include(CMakePackageConfigHelpers)
set(QLITEMD_CMAKE_INSTALL_DIR lib/cmake/qlitemd)
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/qlitemdConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/qlitemdConfig.cmake"
    INSTALL_DESTINATION ${QLITEMD_CMAKE_INSTALL_DIR})
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/qlitemdConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/qlitemdConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/qlitemdConfigVersion.cmake"
    DESTINATION ${QLITEMD_CMAKE_INSTALL_DIR}
    COMPONENT Development)

install(FILES LICENSE NOTICE README.md README.zh-CN.md
    DESTINATION .
    COMPONENT Licenses)
function(qlitemd_install_license_if_exists file)
    if(IS_ABSOLUTE "${file}" OR EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
        install(FILES "${file}"
            DESTINATION ${ARGN} COMPONENT Licenses)
    endif()
endfunction()
qlitemd_install_license_if_exists(
    "${QLITEMD_LITEHTML_DIR}/LICENSE" licenses/litehtml)
qlitemd_install_license_if_exists(
    "${QLITEMD_LITEHTML_DIR}/src/gumbo/LICENSE" licenses/gumbo)
qlitemd_install_license_if_exists(
    "${QLITEMD_MD4C_DIR}/LICENSE.md" licenses/md4c)
qlitemd_install_license_if_exists(3rdparty/quickjs-ng/LICENSE licenses/quickjs)
qlitemd_install_license_if_exists(3rdparty/qwindowkit/LICENSE licenses/qwindowkit)
qlitemd_install_license_if_exists(3rdparty/qmsetup/LICENSE licenses/qmsetup)
qlitemd_install_license_if_exists(3rdparty/fluentui/LICENSE licenses/fluentui)
qlitemd_install_license_if_exists(3rdparty/fluentui/THIRD_PARTY_NOTICES.md licenses/fluentui)
if(IS_DIRECTORY "${QLITEMD_QLITEHTML_DIR}/LICENSES")
    install(DIRECTORY "${QLITEMD_QLITEHTML_DIR}/LICENSES"
        DESTINATION licenses/qlitehtml COMPONENT Licenses)
endif()
if(_qlitemd_has_resvg)
    install(FILES 3rdparty/resvg/LICENSE-APACHE 3rdparty/resvg/LICENSE-MIT
        3rdparty/resvg/VERSION.md
        DESTINATION licenses/resvg COMPONENT Licenses)
endif()
install(FILES 3rdparty/merman/LICENSE-APACHE 3rdparty/merman/LICENSE-MIT
    3rdparty/merman/THIRD_PARTY_NOTICES.md 3rdparty/merman/VERSION.md
    DESTINATION licenses/merman COMPONENT Licenses)
install(FILES 3rdparty/ratex/LICENSE 3rdparty/ratex/VERSION.md
    DESTINATION licenses/ratex COMPONENT Licenses)
# Native runtime files: required ratex/merman plus optional resvg.
if(_qlitemd_runtime_libs)
    if(WIN32)
        install(FILES ${_qlitemd_runtime_libs}
            DESTINATION bin COMPONENT Runtime)
        install(FILES ${_qlitemd_runtime_libs}
            DESTINATION bin COMPONENT Development)
    else()
        install(FILES ${_qlitemd_runtime_libs}
            DESTINATION lib COMPONENT Runtime)
        install(FILES ${_qlitemd_runtime_libs}
            DESTINATION lib COMPONENT Development)
    endif()
endif()
if(WIN32 AND _qlitemd_has_resvg)
    install(FILES
        "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/resvg.dll.lib"
        DESTINATION lib COMPONENT Development)
endif()
qlitemd_install_license_if_exists(resources/licenses/mathjax/LICENSE licenses/mathjax)
qlitemd_install_license_if_exists(resources/licenses/mermaid/LICENSE licenses/mermaid)
qlitemd_install_license_if_exists(resources/licenses/mermaidx/LICENSE licenses/mermaidx)
endif()  # QLITEMD_INSTALL

# --------------------------------------------------------------- tests
if(QLITEMD_BUILD_TESTS)
    enable_testing()
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory(3rdparty/googletest)
    qlitemd_skip_subdir_install(3rdparty/googletest)
    include(cmake/test_helpers.cmake)
    add_subdirectory(tests/mdhtml)
    qlitemd_skip_subdir_install(tests/mdhtml)
    if(QLITEMD_BUILD_QT_WIDGET)
        add_subdirectory(src/qt_markdown_view/tests)
        qlitemd_skip_subdir_install(src/qt_markdown_view/tests)
    endif()
    if(QLITEMD_BUILD_QT_WIDGET
       AND EXISTS "${PROJECT_SOURCE_DIR}/apps/qt_md_viewer/CMakeLists.txt")
        add_subdirectory(tests/qt_md_viewer)
        qlitemd_skip_subdir_install(tests/qt_md_viewer)
    endif()
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND
       AND EXISTS "${PROJECT_SOURCE_DIR}/tests/packaging/package_core_sdk_test.py")
        add_test(
            NAME test_packaging
            COMMAND ${Python3_EXECUTABLE} -I -m unittest discover
                    -s "${PROJECT_SOURCE_DIR}/tests/packaging"
                    -p "*_test.py")
        set_tests_properties(test_packaging PROPERTIES LABELS MARKDOWN)
    endif()
endif()

# ------------------------------------------------------------- viewer
if(QLITEMD_BUILD_QT_MD_VIEWER)
    add_subdirectory(apps/qt_md_viewer)
    if(QLITEMD_BUILD_SHELL_DEMOS)
        add_subdirectory(demo/shell)
    endif()
endif()
