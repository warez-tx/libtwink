cmake_minimum_required(VERSION 3.16)
project(libtwink VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(twink STATIC
    src/audio.c
    src/gpu.c
    src/io.c
)

add_library(twink::twink ALIAS twink)

target_include_directories(twink
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_options(twink PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
)

if(UNIX AND NOT APPLE)
    target_link_libraries(twink PUBLIC m)
endif()

option(TWINK_BUILD_TESTS "Build libtwink unit tests" ON)
if(TWINK_BUILD_TESTS)
    include(CTest)
    if(BUILD_TESTING)
        add_executable(test_twink tests/test_twink.c)
        target_link_libraries(test_twink PRIVATE twink::twink)
        add_test(NAME test_twink COMMAND test_twink)
    endif()
endif()
