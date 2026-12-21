cmake_minimum_required(VERSION 3.19)
project(qlitemd_qt_markdown_view LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(TARGET_NAME qlitemd_qt_markdown_view)
get_filename_component(QLITEMD_QT_REPO_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

if(TARGET qlitemd::mdhtml_c)
    set(QLITEMD_QT_IN_TREE ON)
else()
    set(QLITEMD_QT_IN_TREE OFF)
    find_package(qlitemd CONFIG REQUIRED)
endif()

if(NOT DEFINED QT_VERSION_MAJOR)
    if(DEFINED QLITEMD_QT_MAJOR)
        set(QT_VERSION_MAJOR ${QLITEMD_QT_MAJOR})
    else()
        set(QT_VERSION_MAJOR 5)
    endif()
endif()
if(NOT TARGET Qt${QT_VERSION_MAJOR}::Widgets)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS
        Core Gui Widgets Svg PrintSupport)
endif()

# Standalone sub-package builds extract and patch litehtml/qlitehtml themselves.
if(NOT TARGET litehtml)
    include("${QLITEMD_QT_REPO_ROOT}/cmake/patch_dependencies.cmake")
    set(CMAKE_SKIP_INSTALL_RULES TRUE)
    add_subdirectory("${QLITEMD_LITEHTML_DIR}" "${CMAKE_BINARY_DIR}/litehtml")
    unset(CMAKE_SKIP_INSTALL_RULES)
    if(COMMAND qlitemd_skip_subdir_install)
        qlitemd_skip_subdir_install(litehtml)
    endif()
    target_include_directories(litehtml SYSTEM INTERFACE
        "${QLITEMD_LITEHTML_DIR}/include"
        "${QLITEMD_LITEHTML_DIR}/src")
    set(QLITEHTML_LIBRARY_TYPE STATIC)
    set(CMAKE_SKIP_INSTALL_RULES TRUE)
    add_subdirectory("${QLITEMD_QLITEHTML_DIR}/src" "${CMAKE_BINARY_DIR}/qlitehtml")
    unset(CMAKE_SKIP_INSTALL_RULES)
    if(COMMAND qlitemd_skip_subdir_install)
        qlitemd_skip_subdir_install(qlitehtml)
    endif()
    set_target_properties(qlitehtml PROPERTIES AUTOMOC ON)
endif()

set(TARGET_SRCS
    html_escape.cpp
    html_escape.h
    markdown_render_context.cpp
    markdown_render_context.h
    markdown_render_context_internal.h
    markdown_theme.cpp
    markdown_theme.h
    markdown_types.h
    qt_markdown_view.cpp
    qt_markdown_view.h
    mdhtml_c_client.cpp
    mdhtml_c_client.h
    mermaid_svg_cleanup.cpp
    mermaid_svg_cleanup.h
    qt_md_font_metrics.cpp
    qt_md_font_metrics.h
    render_cache.cpp
    render_cache.h
    render_diagnostics.cpp
    render_diagnostics.h
    render_keys.cpp
    render_keys.h
    svg_rasterizer.cpp
    svg_rasterizer.h
)

if(NOT TARGET Qt${QT_VERSION_MAJOR}::Svg)
    message(FATAL_ERROR
        "Qt Svg not found: SVG fallback and compatibility rendering need QSvgRenderer")
endif()

set(MARKDOWN_RESOURCES markdown_res.qrc)
if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_resources(MARKDOWN_RESOURCES_CPP ${MARKDOWN_RESOURCES})
else()
    qt5_add_resources(MARKDOWN_RESOURCES_CPP ${MARKDOWN_RESOURCES})
endif()

add_library(${TARGET_NAME} STATIC
    ${TARGET_SRCS}
    ${MARKDOWN_RESOURCES_CPP})
add_library(qlitemd::qt_markdown_view ALIAS ${TARGET_NAME})

set_target_properties(${TARGET_NAME} PROPERTIES
    CXX_STANDARD 17
    C_STANDARD 11
    AUTOMOC ON
    AUTOUIC ON
)

option(QLITEMD_QT_ENABLE_RESVG
    "Use the optional resvg SVG rasterizer when available" ON)
set(QLITEMD_QT_HAS_RESVG OFF)
if(QLITEMD_QT_ENABLE_RESVG AND TARGET qlitemd::resvg)
    set(QLITEMD_QT_HAS_RESVG ON)
else()
    message(STATUS
        "qlitemd: qt_markdown_view builds without resvg; SVG uses QtSvg")
endif()

set(_qlitemd_qt_private_libs
    qlitehtml
    qlitemd::mdhtml_c
    Qt${QT_VERSION_MAJOR}::Svg)
if(QLITEMD_QT_HAS_RESVG)
    list(APPEND _qlitemd_qt_private_libs qlitemd::resvg)
endif()
target_link_libraries(${TARGET_NAME}
    PUBLIC
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Core
    PRIVATE
    ${_qlitemd_qt_private_libs}
)

target_include_directories(${TARGET_NAME} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
if(QLITEMD_QT_IN_TREE)
    # In-tree development build: mdhtml_c.h lives in src/mdhtml; the installed
    # SDK exposes it through the imported target's include directory.
    target_include_directories(${TARGET_NAME} PRIVATE
        ${QLITEMD_QT_REPO_ROOT}/src/mdhtml
    )
endif()
if(QLITEMD_QT_HAS_RESVG)
    target_compile_definitions(${TARGET_NAME} PRIVATE QLITEMD_QT_HAS_RESVG=1)
endif()
if(TARGET qlitemd_runtime_dlls)
    add_dependencies(${TARGET_NAME} qlitemd_runtime_dlls)
endif()

if(MSVC)
    target_compile_options(${TARGET_NAME} PUBLIC /utf-8)
    target_compile_options(${TARGET_NAME} PRIVATE /W4 /WX- /EHsc)
    target_link_options(${TARGET_NAME} INTERFACE "/STACK:33554432")
endif()

option(QLITEMD_QT_BUILD_TESTS
    "Build QtMarkdownView tests (standalone sub-package mode)" OFF)
if(QLITEMD_QT_BUILD_TESTS)
    if(NOT TARGET gtest)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        add_subdirectory(
            "${QLITEMD_QT_REPO_ROOT}/3rdparty/googletest"
            "${CMAKE_BINARY_DIR}/googletest"
            EXCLUDE_FROM_ALL)
        include("${QLITEMD_QT_REPO_ROOT}/cmake/test_helpers.cmake")
    endif()
    add_subdirectory(tests)
endif()
