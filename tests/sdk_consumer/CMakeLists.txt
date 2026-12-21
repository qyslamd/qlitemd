cmake_minimum_required(VERSION 3.19)
project(qlitemd_sdk_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(qlitemd CONFIG REQUIRED)

add_executable(qlitemd_sdk_consumer main.cpp)
target_link_libraries(qlitemd_sdk_consumer PRIVATE qlitemd::mdhtml_c)
if(TARGET qlitemd::resvg)
    target_link_libraries(qlitemd_sdk_consumer PRIVATE qlitemd::resvg)
    target_compile_definitions(qlitemd_sdk_consumer PRIVATE
        QLITEMD_SDK_CONSUMER_HAS_RESVG=1)
endif()
if(MSVC)
    target_compile_options(qlitemd_sdk_consumer PRIVATE /utf-8)
endif()
qlitemd_copy_runtime(qlitemd_sdk_consumer)
