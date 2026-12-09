// imslug — implementation.
//
// imslug_c_vulkan.cpp — Vulkan C API: the C entry points declared by
// imslug_c.h when Vulkan headers are visible. Two layers:
//
//   * the standalone core mirror (imslug_vulkan_*) over the ImGui-free
//     ImSlugVulkan* functions — for non-C++ renderers, no ImGui adapter;
//   * the ImGui adapter mirror (imslug_impl_vulkan_*) over
//     ImSlug_ImplVulkan_* through the additive InitFromVulkanInfo path, so the
//     C API never touches an ImGui_ImplVulkan_InitInfo.
//
// Lives in backends/ (invariant 7: the core stays backend-independent).

#include <vulkan/vulkan.h>

#include "imslug_c.h"  // after vulkan.h: the Vulkan declarations are visible

#include "imslug.h"
#include "imslug_impl_vulkan.h"

namespace
{
    ImSlug::ImSlugVulkanInitInfo ToCppInitInfo(const imslug_vulkan_init_info& info)
    {
        ImSlug::ImSlugVulkanInitInfo cpp;
        cpp.PhysicalDevice = info.PhysicalDevice;
        cpp.Device = info.Device;
        cpp.Queue = info.Queue;
        cpp.QueueFamily = info.QueueFamily;
        cpp.Allocator = info.Allocator;
        cpp.ImageCount = info.ImageCount;
        cpp.MSAASamples = info.MSAASamples;
        cpp.PipelineCache = info.PipelineCache;
        cpp.RenderPass = info.RenderPass;
        cpp.Subpass = info.Subpass;
        cpp.UseDynamicRendering = info.UseDynamicRendering != 0;
        cpp.PipelineRenderingCreateInfo = info.PipelineRenderingCreateInfo;
        cpp.MaxInstancesPerFrame = info.MaxInstancesPerFrame;
        return cpp;
    }
}  // namespace

// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------
imslug_vulkan_init_info imslug_vulkan_init_info_default(void)
{
    // Default-constructed ImSlugVulkanInitInfo is the source of the defaults
    // (zeroed handles, MSAASamples = VK_SAMPLE_COUNT_1_BIT).
    const ImSlug::ImSlugVulkanInitInfo cpp;
    imslug_vulkan_init_info info;
    info.PhysicalDevice = cpp.PhysicalDevice;
    info.Device = cpp.Device;
    info.Queue = cpp.Queue;
    info.QueueFamily = cpp.QueueFamily;
    info.Allocator = cpp.Allocator;
    info.ImageCount = cpp.ImageCount;
    info.MSAASamples = cpp.MSAASamples;
    info.PipelineCache = cpp.PipelineCache;
    info.RenderPass = cpp.RenderPass;
    info.Subpass = cpp.Subpass;
    info.UseDynamicRendering = cpp.UseDynamicRendering ? 1 : 0;
    info.PipelineRenderingCreateInfo = cpp.PipelineRenderingCreateInfo;
    info.MaxInstancesPerFrame = cpp.MaxInstancesPerFrame;
    return info;
}

// ---------------------------------------------------------------------------
// Standalone core (ImGui-free; no render interface registration)
// ---------------------------------------------------------------------------
int imslug_vulkan_init(const imslug_vulkan_init_info* init_info)
{
    if (init_info == nullptr)
        return 0;
    const ImSlug::ImSlugVulkanInitInfo cpp = ToCppInitInfo(*init_info);
    return ImSlug::ImSlugVulkanInit(&cpp) ? 1 : 0;
}

void imslug_vulkan_shutdown(void)
{
    ImSlug::ImSlugVulkanShutdown();
}

int imslug_vulkan_upload_pools(VkCommandBuffer cmd, imslug_pools* pools, uint32_t frame_index)
{
    return ImSlug::ImSlugVulkanUploadPools(cmd, (ImSlug::ImSlugPools*)pools, frame_index) ? 1 : 0;
}

uint32_t imslug_vulkan_get_frames_in_flight(void)
{
    return ImSlug::ImSlugVulkanGetFramesInFlight();
}

uint32_t imslug_vulkan_get_instance_capacity(void)
{
    return ImSlug::ImSlugVulkanGetInstanceCapacity();
}

imslug_glyph_instance* imslug_vulkan_get_instance_data(uint32_t frame_index)
{
    return (imslug_glyph_instance*)ImSlug::ImSlugVulkanGetInstanceData(frame_index);
}

imslug_glyph_instance* imslug_vulkan_reserve_instances(uint32_t count, uint32_t* out_first_instance)
{
    return (imslug_glyph_instance*)ImSlug::ImSlugVulkanReserveInstances(count, out_first_instance);
}

imslug_vulkan_draw_info imslug_vulkan_draw_info_default(void)
{
    const ImSlug::ImSlugVulkanDrawInfo cpp;
    imslug_vulkan_draw_info info = {};
    info.FrameIndex = cpp.FrameIndex;
    info.RenderPass = cpp.RenderPass;
    info.Subpass = cpp.Subpass;
    info.FirstInstance = cpp.FirstInstance;
    info.InstanceCount = cpp.InstanceCount;
    // MVP has no null state in the C struct: the caller fills all 16 values.
    info.ViewportWidth = cpp.ViewportWidth;
    info.ViewportHeight = cpp.ViewportHeight;
    info.Scissor = cpp.Scissor;
    info.DebugFlags = cpp.DebugFlags;
    return info;
}

void imslug_vulkan_draw(VkCommandBuffer cmd, const imslug_vulkan_draw_info* draw_info)
{
    if (draw_info == nullptr)
        return;
    ImSlug::ImSlugVulkanDrawInfo cpp = {};
    cpp.FrameIndex = draw_info->FrameIndex;
    cpp.RenderPass = draw_info->RenderPass;
    cpp.Subpass = draw_info->Subpass;
    cpp.FirstInstance = draw_info->FirstInstance;
    cpp.InstanceCount = draw_info->InstanceCount;
    cpp.MVP = draw_info->MVP;
    cpp.ViewportWidth = draw_info->ViewportWidth;
    cpp.ViewportHeight = draw_info->ViewportHeight;
    cpp.Scissor = draw_info->Scissor;
    cpp.DebugFlags = draw_info->DebugFlags;
    ImSlug::ImSlugVulkanDraw(cmd, &cpp);
}

void imslug_vulkan_build_ortho_mvp(float display_pos_x, float display_pos_y, float display_width, float display_height,
                                   float out_mvp[16])
{
    if (out_mvp == nullptr || !(display_width > 0.0f) || !(display_height > 0.0f))
        return;

    const float sx = 2.0f / display_width;
    const float sy = 2.0f / display_height;
    out_mvp[0] = sx;
    out_mvp[1] = 0.0f;
    out_mvp[2] = 0.0f;
    out_mvp[3] = -1.0f - 2.0f * display_pos_x / display_width;  // row 0
    out_mvp[4] = 0.0f;
    out_mvp[5] = sy;
    out_mvp[6] = 0.0f;
    out_mvp[7] = -1.0f - 2.0f * display_pos_y / display_height;  // row 1
    out_mvp[8] = 0.0f;
    out_mvp[9] = 0.0f;
    out_mvp[10] = 0.0f;
    out_mvp[11] = 0.0f;  // row 2
    out_mvp[12] = 0.0f;
    out_mvp[13] = 0.0f;
    out_mvp[14] = 0.0f;
    out_mvp[15] = 1.0f;  // row 3
}

// ---------------------------------------------------------------------------
// Dear ImGui adapter (stock ImGui Vulkan backend)
// ---------------------------------------------------------------------------
#if !defined(IMSLUG_NO_IMGUI_VULKAN_BACKEND)

int imslug_impl_vulkan_init(imslug_vulkan_init_info init_info)
{
    const ImSlug::ImSlugVulkanInitInfo cpp = ToCppInitInfo(init_info);
    return ImSlug::ImSlug_ImplVulkan_InitFromVulkanInfo(&cpp) ? 1 : 0;
}

void imslug_impl_vulkan_shutdown(void)
{
    ImSlug::ImSlug_ImplVulkan_Shutdown();
}

// ---------------------------------------------------------------------------
// Per-frame
// ---------------------------------------------------------------------------
void imslug_impl_vulkan_upload_pools(VkCommandBuffer cmd)
{
    ImSlug::ImSlug_ImplVulkan_UploadPools(cmd);
}

void imslug_impl_vulkan_render_draw_data(ImDrawData* draw_data, VkCommandBuffer cmd, VkPipeline main_pipeline)
{
    ImSlug::ImSlug_ImplVulkan_RenderDrawData(draw_data, cmd, main_pipeline);
}

// ---------------------------------------------------------------------------
// Debug overlay
// ---------------------------------------------------------------------------
void imslug_impl_vulkan_set_debug_overlay(uint32_t overlay_flags)
{
    ImSlug::ImSlug_ImplVulkan_SetDebugOverlay(overlay_flags);
}

uint32_t imslug_impl_vulkan_get_debug_overlay(void)
{
    return ImSlug::ImSlug_ImplVulkan_GetDebugOverlay();
}

#endif  // !defined(IMSLUG_NO_IMGUI_VULKAN_BACKEND)
