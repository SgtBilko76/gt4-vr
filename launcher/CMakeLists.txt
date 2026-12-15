cmake_minimum_required(VERSION 3.20)
project(GT4Launcher VERSION 0.1.0 LANGUAGES C CXX)

# GT4Launcher: settings window + updater for the GT4 Spec II PC build. Standalone: it needs only
# SDL2 (static on Windows) and the vendored Dear ImGui, not the game code.
#   Linux:   cmake -S launcher -B build/launcher-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
#   Windows: cmake -S launcher -B build/launcher-windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
#              -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86-64-ucrt.cmake -DCMAKE_PREFIX_PATH=<sdl2-mingw-install>

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GT4L_VERSION "${PROJECT_VERSION}" CACHE STRING "Version shown and compared by the updater")
set(GT4L_REPO "SgtBilko76/gt4-vr" CACHE STRING "GitHub repo whose releases the updater reads")
set(GT4L_TAG_PREFIX "pc-specii-v" CACHE STRING "Release tag prefix of the PC Spec II builds")
option(GT4L_GPU_RENDERER "The shipped ps2run has the WebGPU renderer (resolution choice)" OFF)

get_filename_component(GT4_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(IMGUI_DIR "${GT4_ROOT}/third_party/imgui")
set(FONT_DIR "${GT4_ROOT}/third_party/fonts/dejavu")

find_package(SDL2 REQUIRED CONFIG)

# Fonts compiled into the program (no files to lose next to the exe).
set(FONT_CPP "${CMAKE_CURRENT_BINARY_DIR}/fonts.cpp")
add_custom_command(
    OUTPUT "${FONT_CPP}"
    COMMAND "${CMAKE_COMMAND}" -DOUT=${FONT_CPP} -DREGULAR=${FONT_DIR}/DejaVuSans.ttf -DBOLD=${FONT_DIR}/DejaVuSans-Bold.ttf
            -DBANNER=${CMAKE_CURRENT_SOURCE_DIR}/banner.bmp
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_fonts.cmake"
    DEPENDS "${FONT_DIR}/DejaVuSans.ttf" "${FONT_DIR}/DejaVuSans-Bold.ttf" "${CMAKE_CURRENT_SOURCE_DIR}/banner.bmp" "${CMAKE_CURRENT_SOURCE_DIR}/embed_fonts.cmake"
    VERBATIM)

add_executable(GT4Launcher WIN32
    main.cpp settings.cpp updater.cpp platform.cpp game_setup.cpp
    "${GT4_ROOT}/host/hf8.cpp"
    "${FONT_CPP}"
    "${IMGUI_DIR}/imgui.cpp" "${IMGUI_DIR}/imgui_draw.cpp" "${IMGUI_DIR}/imgui_tables.cpp" "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp" "${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp"
    "${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp")
target_include_directories(GT4Launcher PRIVATE "${IMGUI_DIR}")
target_compile_definitions(GT4Launcher PRIVATE
    GT4L_VERSION="${GT4L_VERSION}" GT4L_REPO="${GT4L_REPO}" GT4L_TAG_PREFIX="${GT4L_TAG_PREFIX}"
    GT4L_GPU_RENDERER=$<BOOL:${GT4L_GPU_RENDERER}> IMGUI_DISABLE_DEMO_WINDOWS)

if(WIN32)
    if(TARGET SDL2::SDL2-static)
        target_link_libraries(GT4Launcher PRIVATE SDL2::SDL2main SDL2::SDL2-static)
    else()
        target_link_libraries(GT4Launcher PRIVATE SDL2::SDL2main SDL2::SDL2)
    endif()
    target_link_libraries(GT4Launcher PRIVATE comdlg32 shell32 ole32)
    target_link_options(GT4Launcher PRIVATE -static)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/launcher.rc")
        target_sources(GT4Launcher PRIVATE launcher.rc)
    endif()
else()
    target_link_libraries(GT4Launcher PRIVATE SDL2::SDL2)
endif()

# Updater test (no network: a fake release through file:// URLs).
add_executable(update_test tests/update_test.cpp updater.cpp platform.cpp)
add_executable(setup_test tests/setup_test.cpp game_setup.cpp platform.cpp)
if(WIN32)
    target_link_options(update_test PRIVATE -static)
    target_link_libraries(update_test PRIVATE comdlg32 shell32)
endif()
