# imslug — Slug-based GPU text rendering for Dear ImGui.
#
# Entry points for humans, CI and agents are scripts/build.* and scripts/test.*
# (see AGENTS.md); do not bypass them with ad-hoc cmake invocations.
#
# Style contract: public headers compile as C++11 and contain no STL;
# our implementation is C++17 without exceptions; third-party targets keep
# their own settings.

cmake_minimum_required(VERSION 3.21)

project(imslug
    VERSION 0.1.0
    DESCRIPTION "Slug-based GPU text rendering for Dear ImGui"
    LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(IMSLUG_BACKEND_VULKAN "Build the Vulkan backend module (standalone renderer core; reused by the ImGui adapter)" ON)

if(EMSCRIPTEN)
    set(IMSLUG_BACKEND_OPENGL3_DEFAULT OFF)
else()
    set(IMSLUG_BACKEND_OPENGL3_DEFAULT ON)
endif()
option(IMSLUG_BACKEND_OPENGL3 "Build the OpenGL 3.2+ backend module (standalone renderer core; reused by the ImGui adapter)" ${IMSLUG_BACKEND_OPENGL3_DEFAULT})
unset(IMSLUG_BACKEND_OPENGL3_DEFAULT)

option(IMSLUG_BUILD_TESTS    "Build unit tests and enable ctest" ON)
option(IMSLUG_BUILD_EXAMPLES "Build the example applications" OFF)
option(IMSLUG_BUILD_C_EXAMPLE "Build the C example (example/c: CPU smoke always, headless Vulkan frame when Vulkan is found)" ON)
option(IMSLUG_BUILD_TOOLS    "Build the offline tools (imslug_gen)" ON)
option(IMSLUG_TTF_PARSER     "Build the runtime TTF outline parser (stb_truetype; OFF = packed .imslug assets only)" ON)
option(IMSLUG_WCHAR32        "Define IMGUI_USE_WCHAR32 across the build (32-bit ImWchar; required for non-BMP emoji)" ON)
option(IMSLUG_STATIC_CRT     "MSVC only: link the C runtime statically (/MT) so executables run without the VC++ redistributable" OFF)
option(IMSLUG_IMGUI_HEADERS_ONLY
    "Compile against an externally built Dear ImGui: use IMSLUG_IMGUI_DIR headers only and do not build imslug_imgui" OFF)
option(IMSLUG_VULKAN_IMGUI_BACKEND
    "Build the stock imgui_impl_vulkan adapter and the ImGui-facing Vulkan C API (imslug_impl_vulkan_*)" ON)
set(IMSLUG_IMGUI_EXTRA_DEFINES "" CACHE STRING
    "Extra semicolon-separated defines for every imslug/Dear ImGui compile (e.g. IMGUI_DISABLE_OBSOLETE_FUNCTIONS=1)")

# Headers-only builds leave the Dear ImGui symbols to an external target, so
# imslug's own executables cannot link. Disable them instead of failing at
# link time (a bindings build only needs the libraries).
if(IMSLUG_IMGUI_HEADERS_ONLY)
    if(IMSLUG_BUILD_TESTS OR IMSLUG_BUILD_EXAMPLES OR IMSLUG_BUILD_C_EXAMPLE OR IMSLUG_BUILD_TOOLS)
        message(STATUS
            "imslug: headers-only mode disables tests/examples/C example/tools "
            "(the external Dear ImGui build owns the symbols)")
        set(IMSLUG_BUILD_TESTS OFF)
        set(IMSLUG_BUILD_EXAMPLES OFF)
        set(IMSLUG_BUILD_C_EXAMPLE OFF)
        set(IMSLUG_BUILD_TOOLS OFF)
    endif()
endif()

# WebGPU backend module (browser builds: Emscripten's --use-port=emdawnwebgpu
# provides <webgpu/webgpu.h>). Default ON under Emscripten, OFF elsewhere: a
# native build needs a desktop WebGPU implementation, which this repo does not
# bundle. Built by scripts/build_web.*; see the imslug-webgpu-backend skill.
if(EMSCRIPTEN)
    set(IMSLUG_BACKEND_WEBGPU_DEFAULT ON)
else()
    set(IMSLUG_BACKEND_WEBGPU_DEFAULT OFF)
endif()
option(IMSLUG_BACKEND_WEBGPU "Build the WebGPU backend module (browser/Emscripten builds)" ${IMSLUG_BACKEND_WEBGPU_DEFAULT})
unset(IMSLUG_BACKEND_WEBGPU_DEFAULT)

set(IMSLUG_CJK_EMBED_HEADER "" CACHE FILEPATH
    "Web example: generated header embedding the CJK subset (scripts/build_web.*; empty = not embedded)")
set(IMSLUG_EMOJI_EMBED_HEADER "" CACHE FILEPATH
    "Web example: generated header embedding the color-emoji subset (scripts/build_web.*; empty = not embedded)")

# Mirror the MSVC runtime build-wide: our targets, the Dear ImGui sources and
# GLFW (below) all end up in one binary, which must never mix /MD and /MT.
# Off by default; a static-CRT build makes the example a single file that
# needs no VC++ redistributable next to it.
if(MSVC AND IMSLUG_STATIC_CRT)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(IMSLUG_IMGUI_DIR "" CACHE PATH
    "Use an existing Dear ImGui checkout instead of fetching it (-DIMSLUG_IMGUI_DIR=...)")
set(IMSLUG_IMGUI_TAG "v1.92.9b" CACHE STRING
    "Dear ImGui release tag fetched with FetchContent")

# Dear ImGui versions the shared-build adapter is verified against. The
# standalone build fetches IMSLUG_IMGUI_TAG; a headers-only consumer such as
# dear-imgui-sys may vendor a different commit whose IMGUI_VERSION reports one
# of these values. Keep this list in sync with the adapter's
# IMGUI_VERSION_NUM branches and docs/INTEGRATION.md when adding a release.
set(IMSLUG_IMGUI_VERIFIED_VERSIONS "1.92.9b;1.93.1 WIP")

set(IMSLUG_GLFW_DIR "" CACHE PATH
    "Use an existing GLFW checkout instead of fetching it (-DIMSLUG_GLFW_DIR=...)")
set(IMSLUG_GLFW_TAG "3.4" CACHE STRING
    "GLFW release tag fetched with FetchContent")

enable_testing()

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------
# The MSVC toolchain injects /EHsc into CMAKE_CXX_FLAGS by default. Drop it:
# our targets use /EHs-c- (no exceptions in our code, AGENTS.md invariant 4) and
# emit a D9025 "overriding /EHs" warning for every file otherwise. A future
# third-party target that needs exception handling re-adds /EHsc explicitly.
if(MSVC)
    string(REGEX REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

# Warnings plus the "no exceptions in our code" rule. Applies to imslug targets
# only, never to third-party code.
function(imslug_target_defaults target)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /EHs-c-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions)
    endif()
endfunction()

# ---------------------------------------------------------------------------
# Dear ImGui (pinned dependency)
#
# Resolution order:
#   1. -DIMSLUG_IMGUI_DIR=<dir> for a local checkout (offline builds),
#   2. find_package(imgui) exposing a target named imgui::imgui or imgui,
#   3. FetchContent at the pinned tag IMSLUG_IMGUI_TAG (default v1.92.9b).
#
# Upstream Dear ImGui ships no CMakeLists.txt, so FetchContent only populates
# the source tree; we compile the subset we need (imgui.cpp, imgui_draw.cpp,
# imgui_tables.cpp, imgui_widgets.cpp) into `imslug_imgui_lib` when we own the
# sources. The imslug core needs Dear ImGui (imslug.h includes
# imgui.h and the pre-pass walks ImDrawData), so a checkout is mandatory.
# ---------------------------------------------------------------------------
set(IMSLUG_IMGUI_SOURCE_DIR "")
set(IMSLUG_IMGUI_LINK_TARGET "")

if(IMSLUG_IMGUI_DIR)
    if(NOT EXISTS "${IMSLUG_IMGUI_DIR}/imgui.h")
        message(FATAL_ERROR
            "IMSLUG_IMGUI_DIR='${IMSLUG_IMGUI_DIR}' does not look like a Dear ImGui checkout (imgui.h not found)")
    endif()
    set(IMSLUG_IMGUI_SOURCE_DIR "${IMSLUG_IMGUI_DIR}")
    message(STATUS "imslug: using Dear ImGui from IMSLUG_IMGUI_DIR=${IMSLUG_IMGUI_DIR}")
else()
    find_package(imgui QUIET CONFIG)
    if(TARGET imgui::imgui)
        set(IMSLUG_IMGUI_LINK_TARGET imgui::imgui)
    elseif(TARGET imgui)
        set(IMSLUG_IMGUI_LINK_TARGET imgui)
    endif()

    if(IMSLUG_IMGUI_LINK_TARGET)
        message(STATUS "imslug: using Dear ImGui via find_package(imgui) -> ${IMSLUG_IMGUI_LINK_TARGET}")
        if(MSVC AND IMSLUG_STATIC_CRT)
            message(AUTHOR_WARNING
                "IMSLUG_STATIC_CRT=ON with a caller-provided imgui target: its MSVC runtime is outside this "
                "project's control - make sure it is also /MT or the binary mixes runtimes.")
        endif()
        if(IMSLUG_WCHAR32)
            message(AUTHOR_WARNING
                "IMSLUG_WCHAR32=ON cannot define IMGUI_USE_WCHAR32 on the caller-provided imgui target "
                "(${IMSLUG_IMGUI_LINK_TARGET}): make sure that target defines it consistently, or non-BMP text "
                "(e.g. the example's snail emoji) will not render.")
        endif()
    else()
        include(FetchContent)
        FetchContent_Declare(imgui
            GIT_REPOSITORY https://github.com/ocornut/imgui.git
            GIT_TAG        ${IMSLUG_IMGUI_TAG}
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(imgui)
        set(IMSLUG_IMGUI_SOURCE_DIR "${imgui_SOURCE_DIR}")
        message(STATUS "imslug: fetched Dear ImGui ${IMSLUG_IMGUI_TAG} -> ${IMSLUG_IMGUI_SOURCE_DIR}")
    endif()
endif()

# Dear ImGui as a link target: the provided package target when available, or
# our own target compiled from the checkout with third-party warning settings.
# IMSLUG_IMGUI_TARGET is what every imslug target links.
#
# IMSLUG_IMGUI_HEADERS_ONLY skips compiling the archive: an external build (for
# example dear-imgui-sys in a Rust binary) owns the Dear ImGui symbols, and
# imslug only compiles against the matching headers. Extra defines from that
# build (DEP_DEAR_IMGUI_DEFINE_*) ride in through IMSLUG_IMGUI_EXTRA_DEFINES so
# every translation unit sees the same ABI.
set(IMSLUG_IMGUI_TARGET "")
if(IMSLUG_IMGUI_HEADERS_ONLY)
    if(IMSLUG_IMGUI_LINK_TARGET)
        message(FATAL_ERROR
            "IMSLUG_IMGUI_HEADERS_ONLY=ON cannot use find_package(imgui) (${IMSLUG_IMGUI_LINK_TARGET}): "
            "set IMSLUG_IMGUI_DIR to the exact Dear ImGui headers the external build compiled.")
    endif()
    if(NOT IMSLUG_IMGUI_SOURCE_DIR)
        message(FATAL_ERROR "IMSLUG_IMGUI_HEADERS_ONLY=ON requires IMSLUG_IMGUI_DIR=<Dear ImGui checkout>.")
    endif()
    add_library(imslug_imgui_headers INTERFACE)
    target_include_directories(imslug_imgui_headers SYSTEM INTERFACE
        "${IMSLUG_IMGUI_SOURCE_DIR}"
        "${IMSLUG_IMGUI_SOURCE_DIR}/backends"
        "${IMSLUG_IMGUI_SOURCE_DIR}/misc/cpp")
    if(IMSLUG_WCHAR32)
        target_compile_definitions(imslug_imgui_headers INTERFACE IMGUI_USE_WCHAR32)
    endif()
    if(IMSLUG_IMGUI_EXTRA_DEFINES)
        target_compile_definitions(imslug_imgui_headers INTERFACE ${IMSLUG_IMGUI_EXTRA_DEFINES})
    endif()
    set(IMSLUG_IMGUI_TARGET imslug_imgui_headers)
    message(STATUS "imslug: Dear ImGui headers-only mode (external build owns the symbols)")
elseif(IMSLUG_IMGUI_LINK_TARGET)
    set(IMSLUG_IMGUI_TARGET ${IMSLUG_IMGUI_LINK_TARGET})
elseif(IMSLUG_IMGUI_SOURCE_DIR)
    add_library(imslug_imgui STATIC
        "${IMSLUG_IMGUI_SOURCE_DIR}/imgui.cpp"
        "${IMSLUG_IMGUI_SOURCE_DIR}/imgui_draw.cpp"
        "${IMSLUG_IMGUI_SOURCE_DIR}/imgui_tables.cpp"
        "${IMSLUG_IMGUI_SOURCE_DIR}/imgui_widgets.cpp")
    set_target_properties(imslug_imgui PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    target_include_directories(imslug_imgui SYSTEM PUBLIC
        "${IMSLUG_IMGUI_SOURCE_DIR}"
        "${IMSLUG_IMGUI_SOURCE_DIR}/backends"
        "${IMSLUG_IMGUI_SOURCE_DIR}/misc/cpp")
    if(MSVC)
        target_compile_options(imslug_imgui PRIVATE /w)  # third-party: no warnings
    else()
        target_compile_options(imslug_imgui PRIVATE -w)
    endif()
    if(IMSLUG_WCHAR32)
        # 32-bit ImWchar must hold across the whole binary (ImFontGlyph::
        # Codepoint, the ImGui-facing callbacks, the C API's imslug_wchar, ...):
        # the 16-bit default cannot address non-BMP codepoints, which is most
        # of the emoji (the example's snail/shell mascot). PUBLIC so every
        # target linking Dear ImGui here - and a consumer linking imslug -
        # uses the same width.
        target_compile_definitions(imslug_imgui PUBLIC IMGUI_USE_WCHAR32)
    endif()
    if(IMSLUG_IMGUI_EXTRA_DEFINES)
        target_compile_definitions(imslug_imgui PUBLIC ${IMSLUG_IMGUI_EXTRA_DEFINES})
    endif()
    set(IMSLUG_IMGUI_TARGET imslug_imgui)
else()
    message(FATAL_ERROR
        "imslug: Dear ImGui sources not found. Set IMSLUG_IMGUI_DIR=<checkout>, provide a find_package(imgui) "
        "target, or allow FetchContent (network). See CMakeLists.txt.")
endif()

# Dear ImGui renderer/platform backends are built inside the examples section
# below (they need GLFW and Vulkan headers and are only used there).

# ---------------------------------------------------------------------------
# stb (vendored, third-party) — its own target so our warning settings never
# apply to third-party code (AGENTS.md invariant 2). The no-parser
# build (IMSLUG_TTF_PARSER=OFF) excludes it entirely.
# ---------------------------------------------------------------------------
if(IMSLUG_TTF_PARSER)
    add_library(imslug_stb STATIC imslug_stb.cpp)
    target_include_directories(imslug_stb PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")
    if(MSVC)
        target_compile_options(imslug_stb PRIVATE /w)
    else()
        target_compile_options(imslug_stb PRIVATE -w)
    endif()
endif()

# ---------------------------------------------------------------------------
# Core library (includes the ImGui-facing core + adapter; the backend
# modules stay in backends/ — AGENTS.md invariants 4 and 7)
#
# imslug_font.cpp (font-kind dispatch + shared record builder) and
# imslug_packed.cpp (the `.imslug` container v1 loader) are always compiled;
# imslug_glyphgen.cpp (the stb_truetype outline path) only with the parser.
# ---------------------------------------------------------------------------
set(IMSLUG_CORE_SOURCES
    imslug.cpp
    imslug.h
    imslug_c.cpp
    imslug_c.h
    imslug_core.cpp
    imslug_core.h
    imslug_internal.h
    imslug_font.h
    imslug_font.cpp
    imslug_packed.h
    imslug_packed.cpp
    imslug_glyphgen.h
    imslug_packer.h
    imslug_packer.cpp
    imslug_refraster.h
    imslug_refraster.cpp
    imslug_colr.h
    imslug_colr.cpp
    imslug_imgui_adapter.h
    imslug_imgui_adapter.cpp)
if(IMSLUG_TTF_PARSER)
    list(APPEND IMSLUG_CORE_SOURCES imslug_glyphgen.cpp)
endif()

add_library(imslug STATIC ${IMSLUG_CORE_SOURCES})
set_target_properties(imslug PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
imslug_target_defaults(imslug)
target_include_directories(imslug PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb>"
    "$<INSTALL_INTERFACE:include>")
if(IMSLUG_TTF_PARSER)
    target_link_libraries(imslug PRIVATE imslug_stb)
else()
    target_compile_definitions(imslug PUBLIC IMSLUG_NO_STBTT=1)
    message(STATUS "imslug: TTF parser disabled (IMSLUG_TTF_PARSER=OFF) - packed .imslug assets only")
endif()
if(IMSLUG_IMGUI_EXTRA_DEFINES)
    target_compile_definitions(imslug PUBLIC ${IMSLUG_IMGUI_EXTRA_DEFINES})
endif()
target_link_libraries(imslug PUBLIC ${IMSLUG_IMGUI_TARGET})

# ---------------------------------------------------------------------------
# Vulkan (backend module, golden tests, example)
# ---------------------------------------------------------------------------
find_package(Vulkan QUIET)
set(IMSLUG_HAVE_VULKAN OFF)
if(Vulkan_FOUND)
    set(IMSLUG_HAVE_VULKAN ON)
    message(STATUS "imslug: Vulkan found - backend module, golden tests and example enabled")
else()
    message(STATUS "imslug: Vulkan not found - backend module, golden tests and example disabled")
endif()

# ---------------------------------------------------------------------------
# Optional targets — created only when the corresponding option is ON.
# ---------------------------------------------------------------------------
if(IMSLUG_BACKEND_VULKAN)
    if(IMSLUG_HAVE_VULKAN)
        if(IMSLUG_VULKAN_IMGUI_BACKEND)
            # Dear ImGui's Vulkan renderer backend (third-party): the ImGui
            # adapter in imslug_vulkan calls ImGui_ImplVulkan_RenderDrawData, so
            # it is linked together with the module (and reused by the examples).
            add_library(imslug_imgui_vulkan_backend STATIC
                "${IMSLUG_IMGUI_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp")
            set_target_properties(imslug_imgui_vulkan_backend PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
            target_link_libraries(imslug_imgui_vulkan_backend PUBLIC ${IMSLUG_IMGUI_TARGET})
            if(TARGET Vulkan::Vulkan)
                target_link_libraries(imslug_imgui_vulkan_backend PUBLIC Vulkan::Vulkan)
            else()
                target_include_directories(imslug_imgui_vulkan_backend PUBLIC ${Vulkan_INCLUDE_DIRS})
            endif()
            if(MSVC)
                target_compile_options(imslug_imgui_vulkan_backend PRIVATE /w)
            else()
                target_compile_options(imslug_imgui_vulkan_backend PRIVATE -w)
            endif()
        else()
            message(STATUS
                "imslug: Vulkan ImGui adapter disabled (IMSLUG_VULKAN_IMGUI_BACKEND=OFF); "
                "standalone imslug_vulkan_* only")
        endif()

        # Standalone Vulkan rendering core + optional ImGui adapter + the C
        # Vulkan mirror: reused by the examples, the golden harness and the
        # integration tests.
        add_library(imslug_vulkan STATIC
            backends/imslug_impl_vulkan.cpp
            backends/imslug_impl_vulkan.h
            backends/imslug_c_vulkan.cpp)
        set_target_properties(imslug_vulkan PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        imslug_target_defaults(imslug_vulkan)
        target_include_directories(imslug_vulkan PUBLIC
            "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/backends>"
            PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
        if(TARGET Vulkan::Vulkan)
            target_link_libraries(imslug_vulkan PUBLIC Vulkan::Vulkan)
        else()
            target_include_directories(imslug_vulkan PUBLIC ${Vulkan_INCLUDE_DIRS})
        endif()
        if(IMSLUG_VULKAN_IMGUI_BACKEND)
            target_link_libraries(imslug_vulkan PUBLIC imslug imslug_imgui_vulkan_backend)
        else()
            target_compile_definitions(imslug_vulkan PUBLIC IMSLUG_NO_IMGUI_VULKAN_BACKEND=1)
            target_link_libraries(imslug_vulkan PUBLIC imslug)
        endif()
    else()
        add_library(imslug_vulkan INTERFACE)
        target_link_libraries(imslug_vulkan INTERFACE imslug)
        message(STATUS "imslug: imslug_vulkan placeholder target (Vulkan not found)")
    endif()
endif()

# ---------------------------------------------------------------------------
# WebGPU (backend module; browser/Emscripten). The ImGui adapter shares the
# pass with the stock imgui_impl_wgpu backend, so the third-party renderer is
# built here too (mirroring the Vulkan pair).
# ---------------------------------------------------------------------------
if(IMSLUG_BACKEND_WEBGPU)
    if(NOT EMSCRIPTEN)
        message(FATAL_ERROR
            "IMSLUG_BACKEND_WEBGPU=ON outside Emscripten: provide a <webgpu/webgpu.h> implementation and the "
            "matching flags yourself, or leave the option OFF (the default outside Emscripten).")
    endif()

    add_library(imslug_imgui_wgpu_backend STATIC
        "${IMSLUG_IMGUI_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp")
    set_target_properties(imslug_imgui_wgpu_backend PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(imslug_imgui_wgpu_backend PUBLIC ${IMSLUG_IMGUI_TARGET})
    # PUBLIC: every consumer compiles against the same port-provided webgpu.h.
    target_compile_options(imslug_imgui_wgpu_backend PUBLIC --use-port=emdawnwebgpu)
    if(MSVC)
        target_compile_options(imslug_imgui_wgpu_backend PRIVATE /w)
    else()
        target_compile_options(imslug_imgui_wgpu_backend PRIVATE -w)
    endif()

    add_library(imslug_webgpu STATIC
        backends/imslug_impl_webgpu.cpp
        backends/imslug_impl_webgpu.h)
    set_target_properties(imslug_webgpu PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    imslug_target_defaults(imslug_webgpu)
    target_include_directories(imslug_webgpu PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/backends>"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    target_compile_options(imslug_webgpu PUBLIC --use-port=emdawnwebgpu)
    target_link_libraries(imslug_webgpu PUBLIC imslug imslug_imgui_wgpu_backend)
    message(STATUS "imslug: WebGPU backend module enabled")
endif()

# ---------------------------------------------------------------------------
# OpenGL 3.2+ (backend module: standalone renderer core + ImGui adapter)
# ---------------------------------------------------------------------------
if(IMSLUG_BACKEND_OPENGL3)
    add_library(imslug_imgui_opengl3_backend STATIC
        "${IMSLUG_IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp")
    set_target_properties(imslug_imgui_opengl3_backend PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(imslug_imgui_opengl3_backend PUBLIC ${IMSLUG_IMGUI_TARGET})
    if(MSVC)
        target_compile_options(imslug_imgui_opengl3_backend PRIVATE /w)
    else()
        target_compile_options(imslug_imgui_opengl3_backend PRIVATE -w)
    endif()

    add_library(imslug_opengl3 STATIC
        backends/imslug_impl_opengl3.cpp
        backends/imslug_impl_opengl3.h
        backends/imslug_c_opengl3.cpp)
    set_target_properties(imslug_opengl3 PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    imslug_target_defaults(imslug_opengl3)
    target_compile_definitions(imslug_opengl3 PUBLIC IMSLUG_C_OPENGL3=1)
    target_include_directories(imslug_opengl3 PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/backends>"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    target_link_libraries(imslug_opengl3 PUBLIC imslug imslug_imgui_opengl3_backend)
    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
        target_link_libraries(imslug_opengl3 PRIVATE ${CMAKE_DL_LIBS})
    endif()
    message(STATUS "imslug: OpenGL 3.2+ backend module enabled")
endif()

# ---------------------------------------------------------------------------
# GLFW (desktop examples and OpenGL golden tests)
# ---------------------------------------------------------------------------
if((IMSLUG_BUILD_EXAMPLES OR (IMSLUG_BUILD_TESTS AND IMSLUG_BACKEND_OPENGL3)) AND NOT EMSCRIPTEN)
    if(MSVC)
        if(IMSLUG_STATIC_CRT)
            set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "Use MSVC runtime library DLL" FORCE)
        else()
            set(USE_MSVC_RUNTIME_LIBRARY_DLL ON CACHE BOOL "Use MSVC runtime library DLL" FORCE)
        endif()
    endif()
    set(_imslug_glfw_owned FALSE)
    if(IMSLUG_GLFW_DIR)
        if(NOT EXISTS "${IMSLUG_GLFW_DIR}/include/GLFW/glfw3.h")
            message(FATAL_ERROR "IMSLUG_GLFW_DIR='${IMSLUG_GLFW_DIR}' does not look like a GLFW checkout")
        endif()
        add_subdirectory("${IMSLUG_GLFW_DIR}" "${CMAKE_BINARY_DIR}/_deps/glfw-local" EXCLUDE_FROM_ALL)
        set(_imslug_glfw_owned TRUE)
    elseif(NOT TARGET glfw)
        include(FetchContent)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        if(UNIX AND NOT APPLE AND NOT DEFINED GLFW_BUILD_WAYLAND)
            find_program(_imslug_wayland_scanner NAMES wayland-scanner)
            if(NOT _imslug_wayland_scanner)
                set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "Build support for Wayland" FORCE)
            endif()
        endif()
        FetchContent_Declare(glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG        ${IMSLUG_GLFW_TAG}
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(glfw)
        set(_imslug_glfw_owned TRUE)
    endif()
    if(MSVC AND IMSLUG_STATIC_CRT AND NOT _imslug_glfw_owned)
        message(AUTHOR_WARNING
            "IMSLUG_STATIC_CRT=ON with a caller-provided 'glfw' target: its MSVC runtime is outside this "
            "project's control - make sure it is also /MT or the example mixes runtimes.")
    endif()

    if(IMSLUG_BUILD_EXAMPLES)
        # Dear ImGui platform backend (third-party; examples only).
        add_library(imslug_imgui_backends STATIC
            "${IMSLUG_IMGUI_SOURCE_DIR}/backends/imgui_impl_glfw.cpp")
        set_target_properties(imslug_imgui_backends PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        target_link_libraries(imslug_imgui_backends PUBLIC ${IMSLUG_IMGUI_TARGET} glfw)
        if(MSVC)
            target_compile_options(imslug_imgui_backends PRIVATE /w)
        else()
            target_compile_options(imslug_imgui_backends PRIVATE -w)
        endif()

        # Dear ImGui's demo window lives in its own TU (third-party settings).
        add_library(imslug_imgui_demo STATIC "${IMSLUG_IMGUI_SOURCE_DIR}/imgui_demo.cpp")
        set_target_properties(imslug_imgui_demo PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        target_link_libraries(imslug_imgui_demo PUBLIC ${IMSLUG_IMGUI_TARGET})
        if(MSVC)
            target_compile_options(imslug_imgui_demo PRIVATE /w)
        else()
            target_compile_options(imslug_imgui_demo PRIVATE -w)
        endif()

        if(IMSLUG_HAVE_VULKAN AND IMSLUG_BACKEND_VULKAN AND IMSLUG_VULKAN_IMGUI_BACKEND)
            add_executable(imslug_example_glfw_vulkan
                example/common/example_app.cpp
                example/common/example_app.h
                example/glfw_vulkan/main.cpp
                example/common/imslug_example_asset.h
                example/common/imslug_example_font.h)
            set_target_properties(imslug_example_glfw_vulkan PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
            imslug_target_defaults(imslug_example_glfw_vulkan)
            target_link_libraries(imslug_example_glfw_vulkan PRIVATE imslug imslug_vulkan glfw imslug_imgui_backends imslug_imgui_demo)
            target_include_directories(imslug_example_glfw_vulkan PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/example/common")
            target_compile_definitions(imslug_example_glfw_vulkan PRIVATE
                IMSLUG_PACKED_TEST_ASSET="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/Roboto-ASCII.imslug"
                IMSLUG_CJK_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fonts/cjk/NotoSansSC-subset.ttf"
                IMSLUG_EMOJI_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fonts/emoji/NotoColorEmoji-Regular.ttf"
                $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
        endif()

        if(IMSLUG_BACKEND_OPENGL3)
            add_executable(imslug_example_glfw_opengl3
                example/common/example_app.cpp
                example/common/example_app.h
                example/glfw_opengl3/main.cpp
                example/common/imslug_example_asset.h
                example/common/imslug_example_font.h)
            set_target_properties(imslug_example_glfw_opengl3 PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
            imslug_target_defaults(imslug_example_glfw_opengl3)
            target_link_libraries(imslug_example_glfw_opengl3 PRIVATE imslug imslug_opengl3 glfw imslug_imgui_backends imslug_imgui_demo)
            target_include_directories(imslug_example_glfw_opengl3 PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/example/common")
            target_compile_definitions(imslug_example_glfw_opengl3 PRIVATE
                IMSLUG_PACKED_TEST_ASSET="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/Roboto-ASCII.imslug"
                IMSLUG_CJK_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fonts/cjk/NotoSansSC-subset.ttf"
                IMSLUG_EMOJI_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fonts/emoji/NotoColorEmoji-Regular.ttf"
                $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Web example (Emscripten + WebGPU): the browser shell around the shared
# example app. Built by scripts/build_web.*, which also embeds the fetched CJK
# subset (IMSLUG_CJK_EMBED_HEADER) and assembles the GitHub Pages site under
# <build>/site/. OUTPUT_NAME/SUFFIX make Emscripten emit index.html + index.js
# + index.wasm directly into that directory.
# ---------------------------------------------------------------------------
if(IMSLUG_BUILD_EXAMPLES AND EMSCRIPTEN)
    if(NOT TARGET imslug_webgpu)
        message(STATUS "imslug: web example skipped (IMSLUG_BACKEND_WEBGPU=OFF)")
    else()
        # Dear ImGui's GLFW platform backend (third-party; the contrib.glfw3
        # port provides GLFW itself) and its demo window TU - separate targets
        # because the desktop ones only exist in Vulkan builds.
        add_library(imslug_imgui_glfw_web STATIC
            "${IMSLUG_IMGUI_SOURCE_DIR}/backends/imgui_impl_glfw.cpp")
        set_target_properties(imslug_imgui_glfw_web PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        target_link_libraries(imslug_imgui_glfw_web PUBLIC ${IMSLUG_IMGUI_TARGET})
        target_compile_options(imslug_imgui_glfw_web PUBLIC --use-port=contrib.glfw3)
        if(MSVC)
            target_compile_options(imslug_imgui_glfw_web PRIVATE /w)
        else()
            target_compile_options(imslug_imgui_glfw_web PRIVATE -w)
        endif()

        add_library(imslug_imgui_demo_web STATIC "${IMSLUG_IMGUI_SOURCE_DIR}/imgui_demo.cpp")
        set_target_properties(imslug_imgui_demo_web PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        target_link_libraries(imslug_imgui_demo_web PUBLIC ${IMSLUG_IMGUI_TARGET})
        if(MSVC)
            target_compile_options(imslug_imgui_demo_web PRIVATE /w)
        else()
            target_compile_options(imslug_imgui_demo_web PRIVATE -w)
        endif()

        add_executable(imslug_example_web
            example/web/main.cpp
            example/common/example_app.cpp
            example/common/example_app.h
            example/common/imslug_example_asset.h
            example/common/imslug_example_font.h)
        set_target_properties(imslug_example_web PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            OUTPUT_NAME "index"
            SUFFIX ".html"
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
        imslug_target_defaults(imslug_example_web)
        target_link_libraries(imslug_example_web PRIVATE
            imslug imslug_webgpu imslug_imgui_glfw_web imslug_imgui_demo_web)
        target_include_directories(imslug_example_web PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/example/common"
            "${IMSLUG_IMGUI_SOURCE_DIR}/examples/libs/emscripten")
        # Mirrors the pinned Dear ImGui Emscripten example: ASYNCIFY drives the
        # rAF main loop, no filesystem (all fonts are embedded), assertions
        # off for the release page, and a 1 MB stack for the font build.
        target_compile_options(imslug_example_web PRIVATE
            --use-port=emdawnwebgpu
            --use-port=contrib.glfw3
            -sDISABLE_EXCEPTION_CATCHING=1
            # EM_ASM(...)'s $0 bound variable is the documented Emscripten
            # pattern; clang warns at the '$' token unless told otherwise.
            -Wno-dollar-in-identifier-extension)
        target_link_options(imslug_example_web PRIVATE
            --use-port=emdawnwebgpu
            --use-port=contrib.glfw3
            -sWASM=1
            -sASYNCIFY=1
            -sALLOW_MEMORY_GROWTH=1
            -sNO_EXIT_RUNTIME=1
            -sDISABLE_EXCEPTION_CATCHING=1
            -sNO_FILESYSTEM=1
            -sASSERTIONS=0
            -sSTACK_SIZE=1048576
            "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/example/web/shell.html")
        # The web shell always uses the embedded fonts (no filesystem): no
        # IMSLUG_PACKED_TEST_ASSET / *_TEST_FONT paths and no --font override.
        if(IMSLUG_CJK_EMBED_HEADER)
            if(NOT EXISTS "${IMSLUG_CJK_EMBED_HEADER}")
                message(FATAL_ERROR
                    "IMSLUG_CJK_EMBED_HEADER='${IMSLUG_CJK_EMBED_HEADER}' does not exist. Generate it with "
                    "scripts/build_web.* (imslug_gen embed) or clear the cache entry.")
            endif()
            get_filename_component(_imslug_cjk_embed_dir "${IMSLUG_CJK_EMBED_HEADER}" DIRECTORY)
            target_include_directories(imslug_example_web PRIVATE "${_imslug_cjk_embed_dir}")
            target_compile_definitions(imslug_example_web PRIVATE IMSLUG_EXAMPLE_CJK_EMBED=1)
        endif()
        if(IMSLUG_EMOJI_EMBED_HEADER)
            if(NOT EXISTS "${IMSLUG_EMOJI_EMBED_HEADER}")
                message(FATAL_ERROR
                    "IMSLUG_EMOJI_EMBED_HEADER='${IMSLUG_EMOJI_EMBED_HEADER}' does not exist. Generate it with "
                    "scripts/build_web.* (subset_emoji_for_web.py + imslug_gen embed) or clear the cache entry.")
            endif()
            get_filename_component(_imslug_emoji_embed_dir "${IMSLUG_EMOJI_EMBED_HEADER}" DIRECTORY)
            target_include_directories(imslug_example_web PRIVATE "${_imslug_emoji_embed_dir}")
            target_compile_definitions(imslug_example_web PRIVATE IMSLUG_EXAMPLE_EMOJI_EMBED=1)
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Offline tools: the `.imslug` asset writer + the imslug_gen CLI.
# The writer consumes the same runtime core code as the renderer (font handle,
# band construction, packer), so generated assets cannot diverge from runtime
# generation. It needs the TTF parser; a no-parser build has no generator.
# ---------------------------------------------------------------------------
if(IMSLUG_TTF_PARSER)
    # The writer is a small static library so tests (the round-trip suite) can
    # generate assets in-process; the CLI is a thin argument/file wrapper.
    add_library(imslug_gen_core STATIC
        tools/imslug_gen/imslug_gen_writer.h
        tools/imslug_gen/imslug_gen_writer.cpp)
    set_target_properties(imslug_gen_core PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    imslug_target_defaults(imslug_gen_core)
    target_link_libraries(imslug_gen_core PUBLIC imslug)

    if(IMSLUG_BUILD_TOOLS)
        add_executable(imslug_gen tools/imslug_gen/imslug_gen_main.cpp)
        set_target_properties(imslug_gen PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        imslug_target_defaults(imslug_gen)
        target_link_libraries(imslug_gen PRIVATE imslug_gen_core)
        target_compile_definitions(imslug_gen PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
        message(STATUS "imslug: imslug_gen offline tool enabled")
    endif()
else()
    message(STATUS "imslug: imslug_gen skipped (IMSLUG_TTF_PARSER=OFF)")
endif()

# ---------------------------------------------------------------------------
# C example: a pure-C11 consumer of imslug_c.h. The CPU smoke (context,
# init, add font, one headless frame, shutdown) builds and runs everywhere;
# when Vulkan is available the headless offscreen frame is compiled in too
# (`--vulkan`, exit 77 without a device). CI: the default build on Windows +
# Linux; `imslug_c_example` in ctest; `--vulkan` in the lavapipe golden job.
# ---------------------------------------------------------------------------
if(IMSLUG_BUILD_C_EXAMPLE)
    if(NOT IMSLUG_TTF_PARSER)
        message(STATUS "imslug: C example skipped (IMSLUG_TTF_PARSER=OFF; it registers a TTF font)")
    else()
        add_executable(imslug_example_c
            example/c/main.c
            example/c/imgui_c_shim.h
            example/c/imgui_c_shim.cpp)
        set_target_properties(imslug_example_c PROPERTIES
            C_STANDARD 11
            C_STANDARD_REQUIRED ON
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON)
        if(MSVC)
            target_compile_options(imslug_example_c PRIVATE /W4)
            target_compile_options(imslug_example_c PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHs-c- /permissive->)
        else()
            target_compile_options(imslug_example_c PRIVATE -Wall -Wextra -Wpedantic)
            target_compile_options(imslug_example_c PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
        endif()
        target_link_libraries(imslug_example_c PRIVATE imslug)
        target_compile_definitions(imslug_example_c PRIVATE
            IMSLUG_C_EXAMPLE_FONT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fonts/Roboto-Regular.ttf"
            $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
        if(IMSLUG_HAVE_VULKAN AND IMSLUG_BACKEND_VULKAN)
            target_link_libraries(imslug_example_c PRIVATE imslug_vulkan)
            target_compile_definitions(imslug_example_c PRIVATE IMSLUG_C_EXAMPLE_VULKAN=1)
        endif()
        add_test(NAME imslug_c_example COMMAND imslug_example_c)
        if(IMSLUG_HAVE_VULKAN AND IMSLUG_BACKEND_VULKAN)
            # Full offscreen frames; skip (77) without a usable Vulkan device.
            # --vulkan uses the stock ImGui backend + adapter (when built);
            # --vulkan-standalone drives imslug_vulkan_* + imslug_set_render_io.
            add_test(NAME imslug_c_example_vulkan_standalone COMMAND imslug_example_c --vulkan-standalone)
            set_tests_properties(imslug_c_example_vulkan_standalone PROPERTIES SKIP_RETURN_CODE 77)
            if(IMSLUG_VULKAN_IMGUI_BACKEND)
                add_test(NAME imslug_c_example_vulkan COMMAND imslug_example_c --vulkan)
                set_tests_properties(imslug_c_example_vulkan PROPERTIES SKIP_RETURN_CODE 77)
            endif()
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(IMSLUG_BUILD_TESTS)
    add_subdirectory(tests)
endif()
