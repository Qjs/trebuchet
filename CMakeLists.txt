cmake_minimum_required(VERSION 3.25)

project(trebuchet VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TREB_BUILD_GAME "Build the SDL3/OpenGL game executable" ON)
option(TREB_WARNINGS_AS_ERRORS "Treat Trebuchet warnings as errors" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(TrebWarnings)
include(TrebEmbed)

set(MAPGENQ_BUILD_TESTS OFF CACHE BOOL "Disable libmapgenq tests" FORCE)
set(MAPGENQ_BUILD_SDL3 OFF CACHE BOOL "Disable libmapgenq SDL adapter" FORCE)
set(MAPGENQ_BUILD_EXAMPLES OFF CACHE BOOL "Disable libmapgenq examples" FORCE)
add_subdirectory(external/libmapgenq EXCLUDE_FROM_ALL SYSTEM)

# Pinned git submodule: Box3D v0.1.0. Samples/tests are only built when Box3D is top level.
add_subdirectory(external/box3d EXCLUDE_FROM_ALL SYSTEM)

add_library(treb_core STATIC
    src/core/rng.c
    src/physics/physics.c
    src/world/trebuchet.c
    src/world/castle.c
    src/world/castle_genome.c
    src/world/island.c
    src/world/placement.c
    src/world/scatter.c
    src/world/match.c
    src/world/shot_log.c
    src/world/cargo.c
    src/world/run.c
    src/world/settings.c
    src/world/range.c
    src/audio/synth.c
    src/audio/rig_sound.c
)
target_include_directories(treb_core PUBLIC src)
target_link_libraries(treb_core PUBLIC mapgenq box3d::box3d m)
treb_set_warnings(treb_core)

if(TREB_BUILD_GAME)
    add_library(treb_sdl INTERFACE)
    if(EMSCRIPTEN)
        target_compile_options(treb_sdl INTERFACE --use-port=sdl3)
        target_link_options(treb_sdl INTERFACE --use-port=sdl3)
    else()
        find_package(SDL3 CONFIG REQUIRED)
        find_package(OpenGL REQUIRED)
        target_link_libraries(treb_sdl INTERFACE SDL3::SDL3 OpenGL::GL)
    endif()

    set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/cimgui/imgui)
    set(IMPLOT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/cimplot/implot)
    # ImGui + ImPlot (C++ sources from the cimgui/cimplot submodules; the C bindings are not compiled).
    add_library(treb_imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
        ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
        ${IMPLOT_DIR}/implot.cpp
        ${IMPLOT_DIR}/implot_items.cpp
    )
    target_include_directories(treb_imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMPLOT_DIR})
    target_compile_definitions(treb_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS=1)
    if(EMSCRIPTEN)
        target_compile_definitions(treb_imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
    endif()
    target_link_libraries(treb_imgui PUBLIC treb_sdl)

    set(TREB_FONT_DIR ${IMGUI_DIR}/misc/fonts)
    set(TREB_FONTS_C ${CMAKE_CURRENT_BINARY_DIR}/generated)
    treb_embed_file(${TREB_FONT_DIR}/Roboto-Medium.ttf treb_font_roboto ${TREB_FONTS_C}/font_roboto.c)
    treb_embed_file(${TREB_FONT_DIR}/Karla-Regular.ttf treb_font_karla ${TREB_FONTS_C}/font_karla.c)
    treb_embed_file(${TREB_FONT_DIR}/Cousine-Regular.ttf treb_font_cousine ${TREB_FONTS_C}/font_cousine.c)

    add_executable(trebuchet
        src/main.c
        src/app.c
        src/render/gl.c
        src/render/renderer.c
        src/render/meshgen.c
        src/render/camera.c
        src/render/capture.c
        src/render/minimap.c
        src/platform/input.c
        src/platform/storage.c
        src/platform/audio.c
        src/ui/hud.cpp
        ${TREB_FONTS_C}/font_roboto.c
        ${TREB_FONTS_C}/font_karla.c
        ${TREB_FONTS_C}/font_cousine.c
    )
    target_include_directories(trebuchet PRIVATE src)
    target_link_libraries(trebuchet PRIVATE treb_core treb_imgui treb_sdl)
    treb_set_warnings(trebuchet)

    if(EMSCRIPTEN)
        set(TREB_SHELL ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
        set_target_properties(trebuchet PROPERTIES SUFFIX ".html" LINK_DEPENDS ${TREB_SHELL})
        target_link_options(trebuchet PRIVATE
            "-sMAX_WEBGL_VERSION=2"
            "-sMIN_WEBGL_VERSION=2"
            "-sALLOW_MEMORY_GROWTH=1"
            "-sSTACK_SIZE=4MB"
            "--shell-file=${TREB_SHELL}"
        )
    endif()
endif()

if(NOT EMSCRIPTEN)
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(external/Unity EXCLUDE_FROM_ALL SYSTEM)
        add_subdirectory(tests)
    endif()
endif()
