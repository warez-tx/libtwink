cmake_minimum_required(VERSION 3.16)
project(libtwink VERSION 0.3.0 LANGUAGES C)

include(GNUInstallDirs)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(twink STATIC
    src/audio.c
    src/gpu.c
    src/io.c
    src/dvd.c
    src/movie.c
    src/cli.c
)

add_library(twink::twink ALIAS twink)

target_include_directories(twink
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_options(twink PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
)

if(UNIX AND NOT APPLE)
    target_link_libraries(twink PUBLIC m)
endif()

option(TWINKLE_ENABLE_FFMPEG "Enable FFmpeg MPEG-1 VCD/DVD video decoding if available" ON)
if(TWINKLE_ENABLE_FFMPEG)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(FFMPEG QUIET IMPORTED_TARGET libavformat libavcodec libavutil libswscale)
        if(FFMPEG_FOUND)
            target_compile_definitions(twink PRIVATE TWINKLE_WITH_FFMPEG)
            target_link_libraries(twink PUBLIC PkgConfig::FFMPEG)
        endif()
    endif()
endif()

option(TWINKLE_BUILD_DESKTOP "Build optional SDL3 desktop shell target (twink::desktop)" OFF)
set(TWINKLE_INSTALL_TARGETS twink)
if(TWINKLE_BUILD_DESKTOP)
    find_package(SDL3 REQUIRED)
    add_library(twink_desktop STATIC
        src/display.c
        src/desktop.c
    )
    add_library(twink::desktop ALIAS twink_desktop)
    target_link_libraries(twink_desktop PUBLIC twink::twink SDL3::SDL3)
    find_package(Freetype QUIET)
    if(Freetype_FOUND)
        target_compile_definitions(twink_desktop PRIVATE TWINKLE_WITH_FREETYPE)
        target_link_libraries(twink_desktop PUBLIC Freetype::Freetype)
    endif()
    target_compile_options(twink_desktop PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
    )
    list(APPEND TWINKLE_INSTALL_TARGETS twink_desktop)
endif()

set(PREFIX "${CMAKE_INSTALL_PREFIX}")
set(LIBDIR "${CMAKE_INSTALL_FULL_LIBDIR}")
set(INCLUDEDIR "${CMAKE_INSTALL_FULL_INCLUDEDIR}")
set(VERSION "${PROJECT_VERSION}")
configure_file(libtwink.pc.in "${CMAKE_CURRENT_BINARY_DIR}/libtwink.pc" @ONLY)

install(TARGETS ${TWINKLE_INSTALL_TARGETS}
    EXPORT twinkTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
)
install(DIRECTORY include/twinkle DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libtwink.pc"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig"
)
install(EXPORT twinkTargets
    NAMESPACE twink::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libtwink"
)

option(TWINKLE_BUILD_TESTS "Build libtwink unit tests" ON)
if(TWINKLE_BUILD_TESTS)
    include(CTest)
    if(BUILD_TESTING)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/build")
        add_executable(test_twinkle tests/test_twinkle.c)
        target_link_libraries(test_twinkle PRIVATE twink::twink)
        add_test(NAME test_twinkle COMMAND test_twinkle)
        if(TWINKLE_BUILD_DESKTOP AND Freetype_FOUND)
            add_executable(test_inspector tests/test_inspector.c)
            target_compile_definitions(test_inspector PRIVATE TWINKLE_WITH_FREETYPE)
            target_link_libraries(test_inspector PRIVATE twink::desktop)
            add_test(NAME test_inspector COMMAND test_inspector)
            set_tests_properties(test_inspector PROPERTIES
                ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
        endif()
    endif()
endif()
