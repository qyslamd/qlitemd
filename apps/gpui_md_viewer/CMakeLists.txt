cmake_minimum_required(VERSION 3.20)
project(litehtml_gpui_spike LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_subdirectory("${REPO_ROOT}/3rdparty/litehtml"
                 "${CMAKE_BINARY_DIR}/litehtml")

add_library(qlitemd_litehtml_c SHARED native/bridge.cpp)
target_include_directories(qlitemd_litehtml_c PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/native"
    "${REPO_ROOT}/3rdparty/litehtml/include")
target_link_libraries(qlitemd_litehtml_c PRIVATE litehtml)
if (MSVC)
    target_compile_options(qlitemd_litehtml_c PRIVATE /utf-8 /W3)
endif()
