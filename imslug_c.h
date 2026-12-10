// imslug — Slug-based GPU text rendering for Dear ImGui.
//
// imslug_c.h — C API: an extern "C" mirror of the public C++ API
// (imslug.h) plus the ImGui-facing Vulkan entry points
// (backends/imslug_impl_vulkan.h), following cimgui-style conventions.
//
// The C++ API is canonical: this header is a mirror and receives additions
// only. It is C11-clean (no namespaces, no default arguments, no bools in the
// ABI — see "ABI conventions" below) and compiles standalone; the Vulkan entry
// points are declared when Vulkan headers are visible (include <vulkan/
// vulkan.h> first, or define IMSLUG_C_VULKAN before this header to have it
// included here).
//
// Binding authors: docs/BINDINGS.md (repo root) has the conventions, the
// ownership/threading rules and the binding status (cimgui/Rust).
//
// ---------------------------------------------------------------------------
// Integration shape (identical to the C++ API; see imslug.h for the rationale)
// ---------------------------------------------------------------------------
//   igCreateContext(NULL);                       // live context first (cimgui)
//   ImGui_ImplVulkan_Init(&init_info);           // stock backend, unchanged
//   imslug_init(imslug_config_default());        // core: pools + registry
//   imslug_impl_vulkan_init(vulkan_info);        // imslug backend module
//   ImFont* font = imslug_add_font_from_file_ttf("Inter.ttf", 18.0f, NULL, NULL);
//   // ... per frame ...
//   igRender();
//   imslug_impl_vulkan_upload_pools(cmd);        // before the render pass
//   imslug_impl_vulkan_render_draw_data(igGetDrawData(), cmd, pipeline);
//
// `ImFont`, `ImFontConfig`, `ImDrawData`, `ImDrawList` and `ImDrawCmd` are
// forward-declared here and must come from the app's Dear ImGui C binding
// (cimgui for C apps, imgui-sys/bindgen for Rust). `NULL` font configs and
// glyph ranges select Dear ImGui's defaults.
//
// ---------------------------------------------------------------------------
// ABI conventions (binding authors: read this)
// ---------------------------------------------------------------------------
//   * Every function has C linkage and takes/returns only C types: fixed-size
//     POD structs, pointers to opaque handles, `int` (0/1) for booleans,
//     `uint32_t`/`float`/`double` nowhere. No C++ construct leaks.
//   * Handles (`ImFont*`, `ImDrawData*`, ...) are owned by Dear ImGui, not by
//     imslug; imslug never allocates or frees them.
//   * Structs are passed and returned by value; they contain no pointers with
//     allocation semantics. Fields are only appended in future versions, and
//     a struct layout change is an ABI break that bumps IMSLUG_VERSION (0.x
//     policy: additions land as new entry points first).
//   * `imslug_wchar` must match the width of the app's ImWchar (16-bit by
//     default, 32-bit with IMGUI_USE_WCHAR32 — required for non-BMP
//     codepoints, e.g. color emoji). Define IMGUI_USE_WCHAR32 (or
//     IMSLUG_WCHAR32) before including this header in that configuration.
//   * Threading: like Dear ImGui itself, imslug is single-threaded. Every
//     entry point must be called from the thread that owns the ImGui context;
//     there is no internal synchronization. The per-frame sequence
//     (init -> add fonts -> frame -> upload -> render -> shutdown) is the only
//     supported order.
//
// ---------------------------------------------------------------------------
// Ownership notes (mirror imslug.h)
// ---------------------------------------------------------------------------
//   * Fonts returned by imslug_add_font_from_* are ordinary ImFont objects
//     owned by the ImGui atlas (ImGui::GetIO().Fonts). Removing/destroying the
//     atlas (or ImGui::DestroyContext) releases them; imslug_shutdown() first
//     invalidates their Slug data.
//   * imslug_add_font_from_memory_ttf: ownership of `data` transfers to the
//     ImGui atlas by default (Dear ImGui frees it; set
//     ImFontConfig::FontDataOwnedByAtlas = false to keep ownership). imslug
//     reads the bytes before returning and keeps its own copy of the outline
//     data; the caller must keep the data alive until the atlas is built (the
//     same contract as stock Dear ImGui).
//   * imslug_add_font_from_file_ttf reads and copies the file (Dear ImGui and
//     imslug each keep their own copy for the atlas' lifetime).
//   * imslug_shutdown() is idempotent and invalidates Slug fonts without
//     touching the atlas.
//
// ---------------------------------------------------------------------------
// Versioning
// ---------------------------------------------------------------------------
// The numeric version mirrors imslug.h (IMSLUG_VERSION_*); the values are
// checked against the library at runtime by imslug_version_string()/
// imslug_version_num().

#pragma once

#include <stddef.h>
#include <stdint.h>

// The non-ImGui core text API (fonts, metrics, glyph instances) is a
// standalone header so it can be consumed without any ImGui-facing declaration.
// It defines imslug_glyph_instance; the backend entry points below use it.
#include "imslug_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

// ---------------------------------------------------------------------------
// Version (kept in sync with imslug.h; verified by tests/test_c_api.cpp)
// ---------------------------------------------------------------------------
#ifndef IMSLUG_VERSION_MAJOR
#define IMSLUG_VERSION_MAJOR 0
#endif
#ifndef IMSLUG_VERSION_MINOR
#define IMSLUG_VERSION_MINOR 1
#endif
#ifndef IMSLUG_VERSION_PATCH
#define IMSLUG_VERSION_PATCH 0
#endif

// Numeric version for compile-time comparisons, e.g. 0.1.0 -> 100.
#ifndef IMSLUG_VERSION_NUM
#define IMSLUG_VERSION_NUM ((IMSLUG_VERSION_MAJOR * 10000) + (IMSLUG_VERSION_MINOR * 100) + (IMSLUG_VERSION_PATCH))
#endif

// Version string of the library ("major.minor.patch").
#ifndef IMSLUG_VERSION
#define IMSLUG_VERSION "0.1.0"
#endif

// Export/visibility decoration hook. Empty for the static library; a future
// shared-library or C API build may redefine it (same as imslug.h).
#ifndef IMSLUG_C_API
#define IMSLUG_C_API
#endif

    // ---------------------------------------------------------------------------
    // Opaque Dear ImGui handles (definitions come from the app's ImGui binding)
    // ---------------------------------------------------------------------------
    typedef struct ImFont ImFont;
    typedef struct ImFontConfig ImFontConfig;
    typedef struct ImFontLoader ImFontLoader;
    typedef struct ImDrawData ImDrawData;
    typedef struct ImDrawList ImDrawList;
    typedef struct ImDrawCmd ImDrawCmd;

    // Opaque imslug handles (shared by every backend: Vulkan, OpenGL, custom
    // RenderIO backends). The definitions live in imslug_internal.h and are
    // never needed by a binding. imslug_glyph_instance is defined by
    // imslug_core.h (its frozen layout is needed to build instances directly).
    typedef struct imslug_pools imslug_pools;

// Matches ImWchar of the ImGui build: 16-bit by default, 32-bit with
// IMGUI_USE_WCHAR32 (or IMSLUG_WCHAR32) — see "ABI conventions" above.
#if defined(IMGUI_USE_WCHAR32) || defined(IMSLUG_WCHAR32)
    typedef uint32_t imslug_wchar;
#else
typedef uint16_t imslug_wchar;
#endif

    // ---------------------------------------------------------------------------
    // Configuration (mirror of ImSlug::Config; `int` booleans, 0 = false)
    // ---------------------------------------------------------------------------
    typedef struct imslug_config
    {
        // Master switch: when 0, fonts can still be registered but the pre-pass
        // leaves the draw data untouched (pure stock rendering).
        int EnableSlugForRegisteredFonts;

        // Debug aid: validate the reconstructed placement of every text glyph and
        // report (debug assert + Statistics.BoundsMismatches) when an instance
        // does not cover its source quad. On the Vulkan backend it also seeds the
        // glyph-bounds debug overlay.
        int DebugDrawBounds;

        // Fine-clip reconstruction (default on): rebuild a clipped glyph's
        // unclipped placement from the corner fractions ImGui's CPU fine clip left
        // in the UVs. When 0, clipped glyphs are compressed into the quad ImGui
        // drew instead. Unclipped glyphs are placed identically either way.
        int EnableFineClipReconstruction;

        // Instance ring sizing per frame; 0 selects the backend default (16384)
        // and lets the ring grow when a frame overflows (one-time stderr
        // warning on the first drop; the next frame's ring is larger). A
        // nonzero value is a fixed hard cap: overflowing runs keep dropping
        // (warning + Statistics.DroppedRuns) until the app raises it.
        uint32_t MaxInstancesPerFrame;

        // Upper bound of live glyph slabs (one per baked visible glyph); 0 selects
        // the default (65536). Values above 65536 are clamped to the decoder's
        // slot cap; glyphs beyond the cap fall back to ImGui's fallback glyph.
        uint32_t MaxGlyphSlabs;

        // Render COLR color glyphs (one Slug instance per layer, gradients
        // evaluated in the fragment shader); 0 draws color glyphs through the
        // monochrome path. Read when a glyph is first baked, so it must be set at
        // imslug_init / before the atlas bakes the glyph.
        int EnableColorFonts;
    } imslug_config;

    // The default configuration (same values as ImSlug::Config's defaults).
    IMSLUG_C_API imslug_config imslug_config_default(void);

    // Creates the pools, the glyph registry and the per-frame arena. Requires a
    // live ImGui context (create it before this call) and, for rendering, the
    // stock renderer backend initialized first (it sets
    // ImGuiBackendFlags_RendererHasTextures, which imslug requires). Returns 1 on
    // success, 0 when it cannot work on this context.
    IMSLUG_C_API int imslug_init(imslug_config config);

    // Idempotent. Invalidates imslug fonts: their ImFont objects stay owned by the
    // ImGui atlas, but they stop being Slug-rendered.
    IMSLUG_C_API void imslug_shutdown(void);

    // Optional: resets the per-frame arena. The pre-pass calls it automatically
    // when it observes a new ImGui::GetFrameCount().
    IMSLUG_C_API void imslug_new_frame(void);

    // ---------------------------------------------------------------------------
    // Font registration (mirrors ImFontAtlas::AddFontFrom*)
    // ---------------------------------------------------------------------------
    // Adds a font whose glyphs are rendered by Slug. The returned ImFont is a
    // normal ImFont (layout metrics identical to the stock stb loader); its glyphs
    // are rect-less — the atlas never rasterizes or packs them, and their UVs are
    // imslug's glyph handles.
    //
    // Both functions accept TTF/OTF bytes and `.imslug` packed assets; the
    // kind is auto-detected by content (see imslug_is_packed_font_data and
    // docs/PACKED_FORMAT.md). The function names are kept for source
    // compatibility (additions-only policy); packed assets skip outline parsing
    // and work in builds without the TTF parser.
    //
    // `font_config` may be NULL (defaults); overrides that would change the baked
    // metrics (Oversample*, PixelSnapH, RasterizerDensity, GlyphOffset,
    // ExtraSizeScale, MergeMode, GlyphMinAdvanceX) are ignored with an assert.
    // `glyph_ranges` is an ImWchar array terminated by 0 (NULL = ImGui default);
    // the array must stay alive until the atlas is built. Returns NULL on failure.
    IMSLUG_C_API ImFont* imslug_add_font_from_file_ttf(const char* path, float size_pixels,
                                                       const ImFontConfig* font_config,
                                                       const imslug_wchar* glyph_ranges);
    IMSLUG_C_API ImFont* imslug_add_font_from_memory_ttf(const void* data, int data_size, float size_pixels,
                                                         const ImFontConfig* font_config,
                                                         const imslug_wchar* glyph_ranges);

    // 1 when `font` has at least one Slug source (i.e. was created by
    // imslug_add_font_from_*); 0 otherwise (including NULL).
    IMSLUG_C_API int imslug_is_registered(const ImFont* font);

    // ---------------------------------------------------------------------------
    // Packed assets (additions only)
    // ---------------------------------------------------------------------------
    // imslug_add_font_from_{file,memory}_ttf accept both TTF/OTF bytes and
    // `.imslug` packed assets: the kind is auto-detected by content (the
    // container magic), not by file extension. A packed asset skips outline
    // parsing entirely and works in builds without the TTF parser
    // (IMSLUG_TTF_PARSER=OFF). Format: docs/PACKED_FORMAT.md; generate assets
    // with the imslug_gen CLI.
    //
    // 1 when `data` starts with the `.imslug` container magic; cheap content
    // sniff, no parsing (0 for NULL/too-short input).
    IMSLUG_C_API int imslug_is_packed_font_data(const void* data, int data_size);

    // Full structural validation of a `.imslug` v1 asset. Returns 1 when the
    // asset is valid; 0 otherwise, writing a human-readable reason (when
    // `error_message` is non-NULL) into `error_message` truncated to
    // `error_message_capacity` bytes. Never crashes on corrupt input.
    IMSLUG_C_API int imslug_validate_packed_font_data(const void* data, int data_size, char* error_message,
                                                      int error_message_capacity);

    // ---------------------------------------------------------------------------
    // Custom renderer registration (backend-facing, additions only)
    // ---------------------------------------------------------------------------
    // A non-C++ renderer (Rust, Zig, ...) registers this struct to receive the
    // per-frame callbacks the pre-pass needs. Backend modules built by imslug
    // (imslug_impl_vulkan_init, imslug_impl_opengl3_init) register their own;
    // a custom renderer that drives the standalone backend core (for example
    // imslug_vulkan_init) registers itself instead and MUST NOT also call the
    // imslug_impl_* init entry points (one RenderIO per process: the last
    // registration wins).
    //
    // Every callback runs on the thread that owns the ImGui context, inside
    // imslug_preprocess_draw_data (GetFrameIndex, ReserveInstances) or
    // imslug_draw_callback (DrawBatch). They must not unwind into C, and must
    // not re-enter imslug_preprocess_draw_data, imslug_init or
    // imslug_shutdown.
    typedef struct imslug_batch
    {
        uint32_t Magic;          // IMSLUG_BATCH_MAGIC ('IMSB')
        uint32_t FrameIndex;     // backend ring slot from GetFrameIndex
        uint32_t FirstInstance;  // slot-relative first instance
        uint32_t InstanceCount;  // instances to draw (0 = skip)
        float ClipMinX;          // ImGui display coordinates (logical px)
        float ClipMinY;
        float ClipMaxX;
        float ClipMaxY;
    } imslug_batch;

// IMSLUG_BATCH_MAGIC sanity value; a binding may check it before using a
// batch received through DrawBatch.
#define IMSLUG_BATCH_MAGIC 0x494D5342u

    typedef struct imslug_render_io
    {
        // Diagnostic label; copied on registration. Must be non-NULL.
        const char* Name;
        // Caller-owned pointer passed verbatim to every callback. It must stay
        // valid until imslug_set_render_io(NULL) (or imslug_shutdown).
        void* UserData;
        // Ring slot the backend is currently filling (advanced once per frame,
        // before the pre-pass). Must match the slot passed to the backend's
        // frame start / upload call.
        uint32_t (*GetFrameIndex)(void* user_data);
        // Reserves `count` contiguous instance records in that slot. Return the
        // slot-relative base and write the first instance to
        // `out_first_instance`; return NULL when the frame's capacity is
        // exhausted (the pre-pass drops that run).
        imslug_glyph_instance* (*ReserveInstances)(void* user_data, uint32_t count, uint32_t* out_first_instance);
        // Records one Slug draw into the active command buffer. The clip rect
        // is in ImGui display coordinates; the batch's FrameIndex/FirstInstance
        // select the ring slot.
        void (*DrawBatch)(void* user_data, const imslug_batch* batch);
    } imslug_render_io;

    // Returns the core-owned glyph/paint pools; NULL before imslug_init() or
    // after imslug_shutdown(). Pass it to the backend's pool-upload entry point.
    IMSLUG_C_API imslug_pools* imslug_get_pools(void);

    // Registers (non-NULL) or unregisters (NULL) a custom renderer. Returns 1
    // on success; returns 0 (leaving a prior registration untouched) when
    // render_io != NULL and its Name, GetFrameIndex, ReserveInstances or
    // DrawBatch is NULL.
    IMSLUG_C_API int imslug_set_render_io(const imslug_render_io* render_io);

    // ---------------------------------------------------------------------------
    // Context-free draw-command extraction (detached/engine renderers)
    // ---------------------------------------------------------------------------
    // A C-layout mirror of ImDrawVert (20 bytes: pos.xy, uv.xy, col RGBA8).
    typedef struct imslug_draw_vert
    {
        float PosX, PosY;
        float UvX, UvY;
        uint32_t Col;
    } imslug_draw_vert;

    typedef enum imslug_extracted_op_kind
    {
        IMSLUG_OP_GEOMETRY = 0,
        IMSLUG_OP_SLUG_BATCH = 1,
    } imslug_extracted_op_kind;

    // One piece of a source draw command, in emission order.
    typedef struct imslug_extracted_op
    {
        uint32_t Kind;           // imslug_extracted_op_kind
        uint32_t IdxOffset;      // relative to the command's idx_offset (geometry)
        uint32_t ElemCount;      // index count (geometry)
        uint32_t FirstInstance;  // index into out_instances (Slug batch)
        uint32_t InstanceCount;  // instance count (Slug batch)
        float ClipMinX, ClipMinY, ClipMaxX, ClipMaxY;
    } imslug_extracted_op;

    // Classifies one ImGui draw command without an ImGui context, draw data or
    // backend: plain triangles become geometry ops, Slug glyph quads become
    // Slug-batch ops plus glyph instances. `verts`/`indices` are the draw
    // list's base buffers; ImGui's vtx_offset/idx_offset are in elements.
    //
    // Returns 1 on success, 0 on invalid arguments or truncated output capacity.
    // With out_ops/out_instances NULL (or their capacities too small) the
    // required counts are written to out_op_count/out_instance_count and the
    // call returns 0; callers query first, grow, then call again.
    IMSLUG_C_API int imslug_extract_draw_cmd(const imslug_draw_vert* verts, uint32_t vert_count,
                                             const uint16_t* indices, uint32_t idx_count, uint32_t vtx_offset,
                                             uint32_t idx_offset, uint32_t elem_count, float clip_min_x,
                                             float clip_min_y, float clip_max_x, float clip_max_y,
                                             imslug_extracted_op* out_ops, uint32_t op_cap, uint32_t* out_op_count,
                                             imslug_glyph_instance* out_instances, uint32_t instance_cap,
                                             uint32_t* out_instance_count);

    // ---------------------------------------------------------------------------
    // Font loader interop (custom ImGui bindings)
    // ---------------------------------------------------------------------------
    // The `ImFontLoader` imslug installs on its font sources. Bindings that add
    // fonts through their own ImGui wrapper (cimgui, dear-imgui-rs, ...) set
    // this loader on the ImFontConfig and pass the TTF bytes to the atlas.
    // Use imslug_prepare_font_config to also apply the metric-neutral settings
    // the analytic bake requires.
    IMSLUG_C_API const ImFontLoader* imslug_get_font_loader(void);

    // Applies imslug's metric-neutral settings and installs imslug_get_font_loader()
    // on `font_config`. Must be called before the config is passed to ImGui's
    // AddFontFrom*; see imslug_add_font_from_* for the enforced fields.
    IMSLUG_C_API void imslug_prepare_font_config(ImFontConfig* font_config);

    // ---------------------------------------------------------------------------
    // Draw pipeline (backend-facing)
    // ---------------------------------------------------------------------------
    // Rewrites the draw data in place so text runs of registered fonts become
    // backend callback commands and everything else stays exactly as ImGui
    // produced it. Call it after ImGui::Render(), before the renderer backend
    // consumes the draw data. Idempotent per frame; a no-op when no backend is
    // registered.
    IMSLUG_C_API void imslug_preprocess_draw_data(ImDrawData* draw_data);

    // The stable ImDrawCallback registered on Slug runs. Exposed for completeness
    // (the pre-pass installs it itself); dispatches to the backend module.
    IMSLUG_C_API void imslug_draw_callback(const ImDrawList* parent_list, const ImDrawCmd* cmd);

    // ---------------------------------------------------------------------------
    // Diagnostics
    // ---------------------------------------------------------------------------
    typedef struct imslug_statistics
    {
        uint32_t GlyphSlabs;        // live slabs (baked visible glyphs)
        uint32_t LiveBatches;       // batches produced in the last pre-pass
        uint32_t Instances;         // glyph instances produced in the last pre-pass
        uint32_t DroppedRuns;       // text runs dropped (no instance capacity)
        uint32_t BoundsMismatches;  // debug placement checks that failed (DebugDrawBounds)
        uint32_t ColorLayers;       // of Instances, how many are color layers
    } imslug_statistics;

    // Copies the current statistics into `out` (a no-op when out is NULL).
    IMSLUG_C_API void imslug_get_statistics(imslug_statistics* out);

    // Returns the library version as a static string, identical to IMSLUG_VERSION
    // (and to ImSlug::GetVersion()).
    IMSLUG_C_API const char* imslug_version_string(void);

    // Returns IMSLUG_VERSION_NUM as compiled into the library.
    IMSLUG_C_API uint32_t imslug_version_num(void);

// ---------------------------------------------------------------------------
// Vulkan backend (mirror of backends/imslug_impl_vulkan.h)
// ---------------------------------------------------------------------------
// Declared when Vulkan headers are visible: include <vulkan/vulkan.h> before
// this header, or define IMSLUG_C_VULKAN to have the header include it.
#if !defined(VK_VERSION_1_0) && defined(IMSLUG_C_VULKAN)
#include <vulkan/vulkan.h>
#endif

#if defined(VK_VERSION_1_0)

    // Mirror of ImSlug::ImSlugVulkanInitInfo. Device objects are owned by the
    // caller (never created/destroyed by imslug). Zero-initialize and fill; a
    // zero MSAASamples selects VK_SAMPLE_COUNT_1_BIT and a zero
    // MaxInstancesPerFrame selects the default (16384; Config::MaxInstancesPerFrame
    // applies when nonzero) with adaptive growth on overflow, while a nonzero
    // value is a fixed hard cap.
    typedef struct imslug_vulkan_init_info
    {
        // Device objects, owned by the caller (never created/destroyed here).
        VkPhysicalDevice PhysicalDevice;
        VkDevice Device;
        VkQueue Queue;
        uint32_t QueueFamily;
        const VkAllocationCallbacks* Allocator;

        // Frames in flight = min(ImageCount, 3); one descriptor set and one
        // instance ring slot per frame.
        uint32_t ImageCount;

        VkSampleCountFlagBits MSAASamples;  // 0 selects VK_SAMPLE_COUNT_1_BIT
        VkPipelineCache PipelineCache;      // optional

        // Render-pass path (UseDynamicRendering == 0): the pipeline mirrors this
        // render pass/subpass. Additional render passes (multi-viewport) are
        // supported lazily, keyed per render pass.
        VkRenderPass RenderPass;
        uint32_t Subpass;

        // Dynamic-rendering path: PipelineRenderingCreateInfo must be filled
        // (sType + color/depth formats); it is copied by init. `int`, not bool.
        int UseDynamicRendering;
        VkPipelineRenderingCreateInfo PipelineRenderingCreateInfo;

        // Instance ring sizing; 0 selects the default (16384, adaptive growth
        // on overflow); a nonzero value is a fixed hard cap.
        uint32_t MaxInstancesPerFrame;
    } imslug_vulkan_init_info;

    // The default Vulkan init info (zeroed; MSAASamples = VK_SAMPLE_COUNT_1_BIT),
    // matching ImSlugVulkanInitInfo's C++ default construction.
    IMSLUG_C_API imslug_vulkan_init_info imslug_vulkan_init_info_default(void);

    // -----------------------------------------------------------------------
    // Standalone core (no ImGui adapter / no ImGui_ImplVulkan_*)
    // -----------------------------------------------------------------------
    // These entries drive the ImGui-free Vulkan renderer directly. They do NOT
    // register a render interface: register your own with
    // imslug_set_render_io() and call imslug_preprocess_draw_data() yourself.
    // This is the path for non-C++ renderers (imslug-rs / dear-imgui-ash).
    IMSLUG_C_API int imslug_vulkan_init(const imslug_vulkan_init_info* init_info);
    IMSLUG_C_API void imslug_vulkan_shutdown(void);

    // Records the current frame's pool uploads into `cmd` (outside a render
    // pass) and selects frame_index as the instance-ring slot. Returns 1 on
    // success, 0 on invalid arguments or an uninitialized backend.
    IMSLUG_C_API int imslug_vulkan_upload_pools(VkCommandBuffer cmd, imslug_pools* pools, uint32_t frame_index);

    IMSLUG_C_API uint32_t imslug_vulkan_get_frames_in_flight(void);
    IMSLUG_C_API uint32_t imslug_vulkan_get_instance_capacity(void);

    // Base pointer of frame_index's ring slot. Valid until the next ring growth
    // or shutdown; re-fetch after upload_pools/reserve_instances and never cache
    // across frames.
    IMSLUG_C_API imslug_glyph_instance* imslug_vulkan_get_instance_data(uint32_t frame_index);

    // Reserves count contiguous instances in the slot selected by the last
    // upload_pools call. Returns the slot-relative base and writes the first
    // instance index; NULL when the frame's capacity is exhausted (one-time
    // warning; the default capacity grows on the next frame).
    IMSLUG_C_API imslug_glyph_instance* imslug_vulkan_reserve_instances(uint32_t count, uint32_t* out_first_instance);

    typedef struct imslug_vulkan_draw_info
    {
        uint32_t FrameIndex;      // < imslug_vulkan_get_frames_in_flight()
        VkRenderPass RenderPass;  // VK_NULL_HANDLE => dynamic rendering
        uint32_t Subpass;
        uint32_t FirstInstance;  // slot-relative index into get_instance_data(FrameIndex)
        uint32_t InstanceCount;
        float MVP[16];        // 4 rows: display pixels -> Vulkan clip space
        float ViewportWidth;  // physical framebuffer pixels (bound VkViewport)
        float ViewportHeight;
        VkRect2D Scissor;     // physical framebuffer pixels, caller-clamped
        uint32_t DebugFlags;  // IMSLUG_VULKAN_DEBUG_OVERLAY_*
    } imslug_vulkan_draw_info;

    IMSLUG_C_API imslug_vulkan_draw_info imslug_vulkan_draw_info_default(void);

    // Records one complete Slug draw (pipeline, descriptor set, vertex buffer,
    // push constants, scissor, vkCmdDraw). The caller owns the bound viewport.
    // Out-of-range FrameIndex/FirstInstance and pre-upload calls are no-ops.
    IMSLUG_C_API void imslug_vulkan_draw(VkCommandBuffer cmd, const imslug_vulkan_draw_info* draw_info);

    // Builds the Y-down display -> Vulkan clip ortho matrix for a viewport at
    // (display_pos_x, display_pos_y), as imslug_vulkan_draw_info::MVP expects.
    // No-op when width/height <= 0 or out_mvp is NULL.
    IMSLUG_C_API void imslug_vulkan_build_ortho_mvp(float display_pos_x, float display_pos_y, float display_width,
                                                    float display_height, float out_mvp[16]);

// Debug overlay flags (mirror of ImSlugVulkanDebugOverlay). Pass them in
// imslug_vulkan_draw_info::DebugFlags on the standalone path.
#define IMSLUG_VULKAN_DEBUG_OVERLAY_NONE 0u
#define IMSLUG_VULKAN_DEBUG_OVERLAY_GLYPH_BOUNDS (1u << 0)
#define IMSLUG_VULKAN_DEBUG_OVERLAY_BAND_GRID (1u << 1)
#define IMSLUG_VULKAN_DEBUG_OVERLAY_REF_HEAT (1u << 2)

#if !defined(IMSLUG_NO_IMGUI_VULKAN_BACKEND)

    // -----------------------------------------------------------------------
    // ImGui adapter (stock ImGui Vulkan backend; backends/imslug_impl_vulkan.h)
    // -----------------------------------------------------------------------
    // Initializes the Vulkan core (pools, descriptor sets, instance ring,
    // pipelines created lazily) and registers the render interface the pre-pass
    // uses — the C entry point of ImSlug_ImplVulkan_InitFromVulkanInfo. Requires
    // imslug_init() first (for Config::DebugDrawBounds / MaxInstancesPerFrame)
    // and a live ImGui context. Returns 1 on success, 0 when the device cannot
    // be used (nothing is left behind).
    IMSLUG_C_API int imslug_impl_vulkan_init(imslug_vulkan_init_info init_info);

    // Unregisters the render interface and shuts the Vulkan core down (waits for
    // the device). imslug_shutdown() is separate and owned by the app.
    IMSLUG_C_API void imslug_impl_vulkan_shutdown(void);

    // Records this frame's glyph-pool uploads (dirty rows only) into `cmd`. Call
    // once per frame, outside a render pass and before the first
    // imslug_impl_vulkan_render_draw_data call; advances the frames-in-flight
    // slot.
    IMSLUG_C_API void imslug_impl_vulkan_upload_pools(VkCommandBuffer cmd);

    // Rewrites Slug text runs into callback draws (imslug_preprocess_draw_data)
    // and then renders the draw data through the stock ImGui Vulkan backend. `cmd`
    // must be inside the render pass the init info described (or a compatible
    // one); `main_pipeline` mirrors ImGui_ImplVulkan_RenderDrawData's argument
    // (VK_NULL_HANDLE is valid).
    IMSLUG_C_API void imslug_impl_vulkan_render_draw_data(ImDrawData* draw_data, VkCommandBuffer cmd,
                                                          VkPipeline main_pipeline);

    // Runtime toggle for the debug overlay (combine the flags above; 0 = off).
    // The initial value comes from Config::DebugDrawBounds (glyph bounds); takes
    // effect on the next render; a call before init is ignored in release (debug
    // asserts).
    IMSLUG_C_API void imslug_impl_vulkan_set_debug_overlay(uint32_t overlay_flags);
    IMSLUG_C_API uint32_t imslug_impl_vulkan_get_debug_overlay(void);

#endif  // !defined(IMSLUG_NO_IMGUI_VULKAN_BACKEND)

#endif  // VK_VERSION_1_0

#if defined(IMSLUG_C_OPENGL3)

    // ========================================================================
    // Standalone OpenGL 3.2+ / OpenGL ES 3.0+ C API
    // ========================================================================

    typedef void (*imslug_opengl3_proc)(void);
    typedef imslug_opengl3_proc (*imslug_opengl3_get_proc_address_fn)(const char* proc_name, void* user_data);

    typedef struct imslug_opengl3_init_info
    {
        const char* GlslVersionString;
        uint32_t MaxInstancesPerFrame;
        uint32_t NumFramesInFlight;
        imslug_opengl3_get_proc_address_fn GetProcAddress;
        void* GetProcAddressUserData;
    } imslug_opengl3_init_info;

    typedef struct imslug_opengl3_draw_info
    {
        float MVP[16];
        float ViewportWidth;
        float ViewportHeight;
        int32_t ScissorX;
        int32_t ScissorY;
        uint32_t ScissorW;
        uint32_t ScissorH;
        uint32_t FrameIndex;
        uint32_t FirstInstance;
        uint32_t InstanceCount;
        uint32_t DebugFlags;
    } imslug_opengl3_draw_info;

    IMSLUG_C_API imslug_opengl3_init_info imslug_opengl3_init_info_default(void);

    IMSLUG_C_API int imslug_opengl3_init(const imslug_opengl3_init_info* info);
    IMSLUG_C_API void imslug_opengl3_shutdown(void);
    IMSLUG_C_API int imslug_opengl3_upload_pools(imslug_pools* pools);

    IMSLUG_C_API uint32_t imslug_opengl3_get_frames_in_flight(void);
    IMSLUG_C_API uint32_t imslug_opengl3_get_instance_capacity(void);
    IMSLUG_C_API imslug_glyph_instance* imslug_opengl3_get_instance_data(uint32_t frame_index);
    IMSLUG_C_API int imslug_opengl3_reserve_instances(uint32_t frame_index, uint32_t required_instances);
    IMSLUG_C_API void imslug_opengl3_upload_instances(uint32_t frame_index, uint32_t instance_count);
    IMSLUG_C_API void imslug_opengl3_draw(const imslug_opengl3_draw_info* draw);

    IMSLUG_C_API int imslug_opengl3_create_device_objects(void);
    IMSLUG_C_API void imslug_opengl3_destroy_device_objects(void);

    IMSLUG_C_API void imslug_opengl3_build_ortho_mvp(float display_pos_x, float display_pos_y, float display_width,
                                                     float display_height, float out_mvp[16],
                                                     int upper_left_clip_origin);

#define IMSLUG_OPENGL3_DEBUG_OVERLAY_NONE 0u
#define IMSLUG_OPENGL3_DEBUG_OVERLAY_GLYPH_BOUNDS (1u << 0)
#define IMSLUG_OPENGL3_DEBUG_OVERLAY_BAND_GRID (1u << 1)
#define IMSLUG_OPENGL3_DEBUG_OVERLAY_REF_HEAT (1u << 2)

#if !defined(IMSLUG_NO_IMGUI)

    IMSLUG_C_API int imslug_impl_opengl3_init(const char* glsl_version);
    IMSLUG_C_API int imslug_impl_opengl3_init_from_info(const imslug_opengl3_init_info* info);
    IMSLUG_C_API void imslug_impl_opengl3_shutdown(void);
    IMSLUG_C_API int imslug_impl_opengl3_upload_pools(void);
    IMSLUG_C_API void imslug_impl_opengl3_render_draw_data(ImDrawData* draw_data);

    IMSLUG_C_API void imslug_impl_opengl3_set_debug_overlay(uint32_t overlay_flags);
    IMSLUG_C_API uint32_t imslug_impl_opengl3_get_debug_overlay(void);

#endif  // !defined(IMSLUG_NO_IMGUI)

#endif  // defined(IMSLUG_C_OPENGL3)

#ifdef __cplusplus
}  // extern "C"
#endif
