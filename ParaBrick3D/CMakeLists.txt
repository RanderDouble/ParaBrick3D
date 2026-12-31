cmake_minimum_required(VERSION 3.24)
project(ParaBrick3D LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nlohmann_json 3.9 QUIET)
if(NOT TARGET nlohmann_json::nlohmann_json)
    include(FetchContent)
    FetchContent_Declare(nlohmann_json
        URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
        URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
    )
    FetchContent_MakeAvailable(nlohmann_json)
endif()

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
        set(SDL_ALSA OFF CACHE BOOL "Unused SDL2 ALSA backend" FORCE)
        set(SDL_CCACHE OFF CACHE BOOL "Use the project's compiler launcher" FORCE)
        FetchContent_Declare(SDL2
            URL https://www.libsdl.org/release/SDL2-2.32.4.tar.gz
            URL_HASH SHA256=f15b478253e1ff6dac62257ded225ff4e7d0c5230204ac3450f1144ee806f934
        )
        # glibc 的 C23 bsearch 保留 const，SDL 2.32.4 在此使用自带实现。
        set(HAVE_BSEARCH OFF)
        FetchContent_MakeAvailable(SDL2)
        unset(HAVE_BSEARCH)
        set(sdl_target SDL2::SDL2-static)
    endif()
endif()

add_library(parabrick_levels
    src/gameplay/LevelLoader.cpp
    src/scene/Nurbs.cpp
    src/scene/ObjIO.cpp
    src/scene/Particles.cpp
    src/scene/Workshop.cpp
    src/renderer/Primitives.cpp
    src/renderer/Screenshot.cpp
    src/renderer/Textures.cpp
)
target_link_libraries(parabrick_levels PUBLIC nlohmann_json::nlohmann_json)
target_compile_definitions(parabrick_levels PRIVATE PARABRICK_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_library(parabrick_font src/renderer/HudFont.cpp)

add_executable(parabrick3d
    src/app/main.cpp
    src/platform/Window.cpp
    src/renderer/Renderer.cpp
    src/renderer/Hud.cpp
)
target_compile_definitions(parabrick3d PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(parabrick3d PRIVATE parabrick_levels parabrick_font ${sdl_target} ${GLES_LIBRARY})

enable_testing()
add_executable(parabrick3d_tests tests/test_push_solver.cpp)
add_test(NAME push_solver COMMAND parabrick3d_tests)
add_test(NAME headless_smoke COMMAND parabrick3d --headless-smoke)
add_test(NAME render_smoke COMMAND parabrick3d --smoke-render)
set_tests_properties(render_smoke PROPERTIES ENVIRONMENT
    "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;MESA_GLES_VERSION_OVERRIDE=3.0")
add_executable(level_tests tests/test_levels.cpp)
target_link_libraries(level_tests PRIVATE parabrick_levels parabrick_font)
add_test(NAME levels COMMAND level_tests)
add_executable(test_primitives_and_workshop tests/test_primitives_and_workshop.cpp)
target_link_libraries(test_primitives_and_workshop PRIVATE parabrick_levels)
add_test(NAME primitives_and_workshop COMMAND test_primitives_and_workshop)
add_executable(test_particles tests/test_particles.cpp)
target_link_libraries(test_particles PRIVATE parabrick_levels)
add_test(NAME particles_and_colors COMMAND test_particles)
add_executable(test_io_and_replay tests/test_io_and_replay.cpp)
target_link_libraries(test_io_and_replay PRIVATE parabrick_levels)
add_test(NAME io_and_replay COMMAND test_io_and_replay)
add_executable(test_nurbs_and_shadows tests/test_nurbs_and_shadows.cpp)
target_link_libraries(test_nurbs_and_shadows PRIVATE parabrick_levels)
add_test(NAME nurbs_and_shadows COMMAND test_nurbs_and_shadows)

foreach(target IN ITEMS parabrick3d parabrick3d_tests parabrick_levels level_tests parabrick_font
                        test_primitives_and_workshop test_particles test_io_and_replay test_nurbs_and_shadows)
    target_include_directories(${target} PRIVATE src)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endforeach()
