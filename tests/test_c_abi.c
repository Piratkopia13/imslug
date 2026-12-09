// imslug C API — C11 compilation + ABI gate.
//
// This translation unit is compiled as C11 with strict warnings
// (-Wall -Wextra -Werror on GCC/Clang, /W4 /WX on MSVC) and includes only
// imslug_c.h: it proves the header is C11-clean, that the C struct layouts are
// exactly what binding authors compile against, and that the C symbols link.
// The behavioral mirror checks live in tests/test_c_api.cpp (C++).
//
// Layout changes here are ABI breaks: update the version (imslug.h /
// imslug_c.h) and the bindings when you have to touch an assertion.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "imslug_c.h"

// ---------------------------------------------------------------------------
// Struct layout (fixed-size PODs, `int` booleans — see imslug_c.h)
// ---------------------------------------------------------------------------
_Static_assert(sizeof(imslug_config) == 6 * sizeof(uint32_t), "imslug_config size changed (ABI break)");
_Static_assert(offsetof(imslug_config, EnableSlugForRegisteredFonts) == 0, "imslug_config layout changed");
_Static_assert(offsetof(imslug_config, DebugDrawBounds) == 4, "imslug_config layout changed");
_Static_assert(offsetof(imslug_config, EnableFineClipReconstruction) == 8, "imslug_config layout changed");
_Static_assert(offsetof(imslug_config, MaxInstancesPerFrame) == 12, "imslug_config layout changed");
_Static_assert(offsetof(imslug_config, MaxGlyphSlabs) == 16, "imslug_config layout changed");
_Static_assert(offsetof(imslug_config, EnableColorFonts) == 20, "imslug_config layout changed");
_Static_assert(sizeof(((imslug_config*)0)->EnableColorFonts) == sizeof(int), "booleans are int in the C ABI");

_Static_assert(sizeof(imslug_statistics) == 6 * sizeof(uint32_t), "imslug_statistics size changed (ABI break)");
_Static_assert(offsetof(imslug_statistics, GlyphSlabs) == 0, "imslug_statistics layout changed");
_Static_assert(offsetof(imslug_statistics, LiveBatches) == 4, "imslug_statistics layout changed");
_Static_assert(offsetof(imslug_statistics, Instances) == 8, "imslug_statistics layout changed");
_Static_assert(offsetof(imslug_statistics, DroppedRuns) == 12, "imslug_statistics layout changed");
_Static_assert(offsetof(imslug_statistics, BoundsMismatches) == 16, "imslug_statistics layout changed");
_Static_assert(offsetof(imslug_statistics, ColorLayers) == 20, "imslug_statistics layout changed");

_Static_assert(sizeof(imslug_batch) == 32, "imslug_batch size changed (ABI break)");
_Static_assert(offsetof(imslug_batch, Magic) == 0, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, FrameIndex) == 4, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, FirstInstance) == 8, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, InstanceCount) == 12, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, ClipMinX) == 16, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, ClipMinY) == 20, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, ClipMaxX) == 24, "imslug_batch layout changed");
_Static_assert(offsetof(imslug_batch, ClipMaxY) == 28, "imslug_batch layout changed");
_Static_assert(IMSLUG_BATCH_MAGIC == 0x494D5342u, "IMSLUG_BATCH_MAGIC changed (ABI break)");

#if defined(IMSLUG_C_VULKAN) && UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
// 64-bit layout (the Rust bindings assert the same values). On 32-bit targets
// the pointer fields shrink; the C struct remains the Vulkan ABI of that
// target, but these fixed offsets do not apply.
_Static_assert(sizeof(imslug_vulkan_init_info) == 120, "imslug_vulkan_init_info layout changed (ABI break)");
_Static_assert(offsetof(imslug_vulkan_init_info, MaxInstancesPerFrame) == 112,
               "imslug_vulkan_init_info layout changed");
_Static_assert(sizeof(imslug_vulkan_draw_info) == 120, "imslug_vulkan_draw_info layout changed (ABI break)");
_Static_assert(offsetof(imslug_vulkan_draw_info, MVP) == 28, "imslug_vulkan_draw_info layout changed");
_Static_assert(offsetof(imslug_vulkan_draw_info, Scissor) == 100, "imslug_vulkan_draw_info layout changed");
_Static_assert(offsetof(imslug_vulkan_draw_info, DebugFlags) == 116, "imslug_vulkan_draw_info layout changed");
#endif

// imslug_wchar must match the app's ImWchar: 16-bit without IMGUI_USE_WCHAR32
// (ImGui's default), 32-bit with it - this project's builds define it
// (IMSLUG_WCHAR32 in CMakeLists.txt, default ON) for non-BMP emoji.
#if defined(IMGUI_USE_WCHAR32) || defined(IMSLUG_WCHAR32)
_Static_assert(sizeof(imslug_wchar) == 4, "imslug_wchar must match a 32-bit ImWchar (IMGUI_USE_WCHAR32)");
#else
_Static_assert(sizeof(imslug_wchar) == 2, "imslug_wchar must match a 16-bit ImWchar (no IMGUI_USE_WCHAR32)");
#endif

// Version macros must be internally consistent (the runtime comparison with
// the library's own values happens in imslug_version_num()).
_Static_assert(IMSLUG_VERSION_NUM ==
                   ((IMSLUG_VERSION_MAJOR * 10000) + (IMSLUG_VERSION_MINOR * 100) + IMSLUG_VERSION_PATCH),
               "IMSLUG_VERSION_NUM is inconsistent with the version components");

int main(void)
{
    // Callable without an ImGui context / module: pure queries and no-ops.
    const char* version = imslug_version_string();
    if (version == NULL || version[0] == '\0')
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_version_string() returned nothing\n");
        return 1;
    }
    if (imslug_version_num() != IMSLUG_VERSION_NUM)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_version_num() != IMSLUG_VERSION_NUM\n");
        return 1;
    }

    const imslug_config config = imslug_config_default();
    if (!config.EnableSlugForRegisteredFonts || config.DebugDrawBounds || !config.EnableFineClipReconstruction ||
        config.MaxInstancesPerFrame != 0 || config.MaxGlyphSlabs != 0 || !config.EnableColorFonts)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_config_default() is not the documented default\n");
        return 1;
    }

    imslug_get_statistics(NULL);  // documented no-op
    imslug_new_frame();           // no module: early-out
    imslug_shutdown();            // idempotent, no module
    if (imslug_is_registered(NULL) != 0)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_is_registered(NULL) != 0\n");
        return 1;
    }

    // Core renderer hooks: no pools before init; invalid registrations are
    // rejected without touching a previous one; NULL unregisters.
    if (imslug_get_pools() != NULL)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_get_pools() != NULL before init\n");
        return 1;
    }
    {
        imslug_render_io partial = { 0 };
        partial.Name = "partial";
        if (imslug_set_render_io(&partial) != 0)
        {
            fprintf(stderr, "imslug_c_abi: FAIL: imslug_set_render_io accepted an incomplete struct\n");
            return 1;
        }
        if (imslug_set_render_io(NULL) != 1)
        {
            fprintf(stderr, "imslug_c_abi: FAIL: imslug_set_render_io(NULL) did not unregister\n");
            return 1;
        }
    }
    if (imslug_get_font_loader() == NULL)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_get_font_loader() returned NULL\n");
        return 1;
    }
    imslug_prepare_font_config(NULL);  // documented no-op

#ifdef IMSLUG_C_VULKAN
    // Vulkan declarations are visible (this TU was compiled with
    // IMSLUG_C_VULKAN); check the default info structs and the uninitialized
    // standalone queries (all safe without a device).
    const imslug_vulkan_init_info vulkan_info = imslug_vulkan_init_info_default();
    if (vulkan_info.MSAASamples != VK_SAMPLE_COUNT_1_BIT || vulkan_info.MaxInstancesPerFrame != 0 ||
        vulkan_info.UseDynamicRendering != 0 || vulkan_info.PhysicalDevice != VK_NULL_HANDLE)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_vulkan_init_info_default() is not zeroed + 1x MSAA\n");
        return 1;
    }
    const imslug_vulkan_draw_info draw_info = imslug_vulkan_draw_info_default();
    if (draw_info.FrameIndex != 0 || draw_info.RenderPass != VK_NULL_HANDLE || draw_info.Subpass != 0 ||
        draw_info.FirstInstance != 0 || draw_info.InstanceCount != 0 || draw_info.ViewportWidth != 0.0f ||
        draw_info.DebugFlags != IMSLUG_VULKAN_DEBUG_OVERLAY_NONE)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_vulkan_draw_info_default() is not zeroed\n");
        return 1;
    }
    if (imslug_vulkan_get_frames_in_flight() != 0 || imslug_vulkan_get_instance_capacity() != 0)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: standalone Vulkan queries are nonzero before init\n");
        return 1;
    }
    imslug_vulkan_draw(VK_NULL_HANDLE, NULL);             // documented no-op
    imslug_vulkan_upload_pools(VK_NULL_HANDLE, NULL, 0);  // returns 0 without a backend
    {
        float mvp[16];
        imslug_vulkan_build_ortho_mvp(0.0f, 0.0f, 800.0f, 600.0f, mvp);
        if (mvp[0] != 2.0f / 800.0f || mvp[5] != 2.0f / 600.0f || mvp[3] != -1.0f || mvp[7] != -1.0f || mvp[15] != 1.0f)
        {
            fprintf(stderr, "imslug_c_abi: FAIL: imslug_vulkan_build_ortho_mvp origin matrix\n");
            return 1;
        }
        imslug_vulkan_build_ortho_mvp(10.0f, 20.0f, 800.0f, 600.0f, mvp);
        if (mvp[3] != -1.0f - 2.0f * 10.0f / 800.0f || mvp[7] != -1.0f - 2.0f * 20.0f / 600.0f)
        {
            fprintf(stderr, "imslug_c_abi: FAIL: imslug_vulkan_build_ortho_mvp display origin\n");
            return 1;
        }
        imslug_vulkan_build_ortho_mvp(0.0f, 0.0f, 0.0f, 0.0f, mvp);  // documented no-op
    }
#if !defined(IMSLUG_NO_IMGUI_VULKAN_BACKEND)
    if (imslug_impl_vulkan_get_debug_overlay() != IMSLUG_VULKAN_DEBUG_OVERLAY_NONE)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: debug overlay is not NONE before init\n");
        return 1;
    }
#endif
#endif

#ifdef IMSLUG_C_OPENGL3
    // OpenGL declarations are visible (this TU was compiled with
    // IMSLUG_C_OPENGL3); check the default init info and the uninitialized
    // overlay query (both are safe without a context).
    const imslug_opengl3_init_info gl_info = imslug_opengl3_init_info_default();
    if (gl_info.MaxInstancesPerFrame != 0)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: imslug_opengl3_init_info_default() is not zeroed\n");
        return 1;
    }
    if (imslug_impl_opengl3_get_debug_overlay() != IMSLUG_OPENGL3_DEBUG_OVERLAY_NONE)
    {
        fprintf(stderr, "imslug_c_abi: FAIL: OpenGL debug overlay is not NONE before init\n");
        return 1;
    }
#endif

    printf("imslug_c_abi: OK (C11, version %s)\n", version);
    return 0;
}
