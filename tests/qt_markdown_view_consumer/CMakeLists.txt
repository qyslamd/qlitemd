cmake_minimum_required(VERSION 3.19)
project(qlitemd_qt_markdown_view_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT QLITEMD_QT_SOURCE_DIR)
    set(QLITEMD_QT_SOURCE_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../src/qt_markdown_view")
endif()
get_filename_component(QLITEMD_QT_SOURCE_DIR
    "${QLITEMD_QT_SOURCE_DIR}" ABSOLUTE)

set(QLITEMD_QT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
if(QLITEMD_SOURCE_DIR AND EXISTS "${QLITEMD_SOURCE_DIR}/CMakeLists.txt")
    # Source-package smoke path: build the core and widget together from the
    # full source tree (used by the release source-package validation job).
    set(QLITEMD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(QLITEMD_BUILD_QT_MD_VIEWER OFF CACHE BOOL "" FORCE)
    set(QLITEMD_BUILD_QT_WIDGET ON CACHE BOOL "" FORCE)
    set(QLITEMD_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${QLITEMD_SOURCE_DIR}" qlitemd)
else()
    add_subdirectory("${QLITEMD_QT_SOURCE_DIR}" qlitemd_qt_markdown_view)
endif()

add_executable(qlitemd_qt_markdown_view_consumer main.cpp)
target_link_libraries(qlitemd_qt_markdown_view_consumer PRIVATE
    qlitemd::qt_markdown_view)
qlitemd_copy_runtime(qlitemd_qt_markdown_view_consumer)

if(WIN32)
    target_link_libraries(qlitemd_qt_markdown_view_consumer PRIVATE psapi)
endif()
