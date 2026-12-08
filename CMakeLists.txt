cmake_minimum_required(VERSION 3.24)
project(Optika VERSION 1.0 LANGUAGES CXX)

find_package(SDL2 2.0.18 CONFIG QUIET)
if(NOT TARGET SDL2::SDL2 AND NOT TARGET SDL2::SDL2-static)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "Build SDL as a shared library")
    set(SDL_STATIC ON CACHE BOOL "Build SDL as a static library")
    set(SDL_TEST OFF CACHE BOOL "Build SDL tests")
    set(SDL_TESTS OFF CACHE BOOL "Build SDL test executables")
    FetchContent_Declare(SDL2
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.32.4/SDL2-2.32.4.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(SDL2)
endif()

add_executable(optika src/main.cpp src/screen.cpp src/image.cpp)
target_compile_features(optika PRIVATE cxx_std_17)
target_compile_definitions(optika PRIVATE SDL_MAIN_HANDLED)
if(TARGET SDL2::SDL2-static)
    target_link_libraries(optika PRIVATE SDL2::SDL2-static)
else()
    target_link_libraries(optika PRIVATE SDL2::SDL2)
endif()
if(MSVC)
    target_compile_options(optika PRIVATE /utf-8 /W4)
else()
    target_compile_options(optika PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_custom_command(TARGET optika POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/font.bin"
        "$<TARGET_FILE_DIR:optika>"
    VERBATIM)
if(WIN32 AND TARGET SDL2::SDL2 AND NOT TARGET SDL2::SDL2-static)
    get_target_property(sdl_kind SDL2::SDL2 TYPE)
    if(sdl_kind STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET optika POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:SDL2::SDL2>" "$<TARGET_FILE_DIR:optika>"
            VERBATIM)
    endif()
endif()

enable_testing()
add_test(NAME model_check COMMAND optika --check)
