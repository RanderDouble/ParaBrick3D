cmake_minimum_required(VERSION 3.24)
project(ParaBrick3D LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_library(GLES_LIBRARY NAMES GLESv2 REQUIRED)
find_package(SDL2 QUIET)
if(TARGET SDL2::SDL2)
    set(sdl_target SDL2::SDL2)
elseif(TARGET SDL2::SDL2-static)
    set(sdl_target SDL2::SDL2-static)
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
    endif()
    if(TARGET PkgConfig::SDL2)
        set(sdl_target PkgConfig::SDL2)
    else()
        include(FetchContent)
        set(SDL_TEST OFF CACHE BOOL "Build SDL2 tests" FORCE)
        set(SDL_TESTS OFF CACHE BOOL "Build SDL2 test programs" FORCE)
        set(SDL_SHARED OFF CACHE BOOL "Build SDL2 shared library" FORCE)
        set(SDL_STATIC ON CACHE BOOL "Build SDL2 static library" FORCE)
        FetchContent_Declare(SDL2
            URL https://www.libsdl.org/release/SDL2-2.32.4.tar.gz
            URL_HASH SHA256=f15b478253e1ff6dac62257ded225ff4e7d0c5230204ac3450f1144ee806f934
        )
        FetchContent_MakeAvailable(SDL2)
        set(sdl_target SDL2::SDL2-static)
    endif()
endif()

add_executable(parabrick3d
    src/app/main.cpp
    src/platform/Window.cpp
    src/renderer/Renderer.cpp
)
target_compile_definitions(parabrick3d PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(parabrick3d PRIVATE ${sdl_target} ${GLES_LIBRARY})

enable_testing()
add_executable(parabrick3d_tests tests/test_push_solver.cpp)
add_test(NAME push_solver COMMAND parabrick3d_tests)
add_test(NAME headless_smoke COMMAND parabrick3d --headless-smoke)

foreach(target IN ITEMS parabrick3d parabrick3d_tests)
    target_include_directories(${target} PRIVATE src)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endforeach()
