// imslug — Slug-based GPU text rendering for Dear ImGui.
//
// imslug_core.h — the non-ImGui core text API: create a font directly, query
// its metrics, and build Slug glyph instances for a renderer that does not go
// through ImGui draw data. No ImGui context, ImFont atlas or ImDrawData is
// involved. The GPU side still uses the standalone backend core
// (imslug_vulkan_*, imslug_opengl3_* or a custom RenderIO) declared in
// imslug_c.h.
//
// This header is C11-clean and C++11-compatible, uses no STL and does not
// include imgui.h. The glyph-instance layout is frozen and shared with the
// shaders; it mirrors ImSlugGlyphInstance in imslug_internal.h.
//
// Ownership:
//   * imslug_core_font objects are created by imslug_core_create_font_from_*
//     and must be released with imslug_core_destroy_font.
//   * Glyph records are cached inside the font and the core pools; the font,
//     the core (imslug_core_init) and the generated instances must outlive the
//     draw. Destroy fonts before imslug_core_shutdown.

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef IMSLUG_C_API
#define IMSLUG_C_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    // ---------------------------------------------------------------------------
    // Configuration (the subset that affects the font/glyph core)
    // ---------------------------------------------------------------------------
    typedef struct imslug_core_config
    {
        // Upper bound of live glyph slabs; 0 selects the default (65536).
        uint32_t MaxGlyphSlabs;

        // Build COLR color glyphs (one instance per layer); 0 keeps the
        // monochrome path. Read when a glyph record is first built.
        int EnableColorFonts;

        // Validate reconstructed glyph placement (debug builds); 0 = off.
        int DebugDrawBounds;
    } imslug_core_config;

    IMSLUG_C_API imslug_core_config imslug_core_config_default(void);

    // Initializes the pools, glyph registry and per-frame arena without
    // requiring a live ImGui context. Idempotent: once initialized, later calls
    // are no-ops (the first configuration wins). Returns 1 on success, 0 when
    // the core cannot be initialized. Core and ImGui initialization share the
    // same state, so an app may call imslug_core_init before imslug_init (or
    // vice versa) without resetting registered fonts.
    IMSLUG_C_API int imslug_core_init(imslug_core_config config);

    // Releases the core state. Destroy standalone fonts first; fonts registered
    // through imslug_init are invalidated (their ImFont objects stay owned by
    // the ImGui atlas, as with imslug_shutdown).
    IMSLUG_C_API void imslug_core_shutdown(void);
    IMSLUG_C_API int imslug_core_is_initialized(void);

    // The core-owned glyph/paint pools (same pointer as imslug_get_pools).
    // Pass it to the backend's pool-upload entry point
    // (imslug_vulkan_upload_pools, imslug_opengl3_upload_pools, ...).
    IMSLUG_C_API struct imslug_pools* imslug_core_get_pools(void);

    // ---------------------------------------------------------------------------
    // Fonts
    // ---------------------------------------------------------------------------
    typedef struct imslug_core_font imslug_core_font;

    // Creates a standalone font from TTF/OTF bytes or a packed `.imslug` asset
    // (auto-detected by content). `font_index` selects the face in a TTC.
    // `copy_data` copies the TTF bytes; packed assets are always copied. Returns
    // NULL on invalid data or allocation failure.
    IMSLUG_C_API imslug_core_font* imslug_core_create_font_from_memory(const void* data, int data_size, int font_index,
                                                                       int copy_data);

    // Reads the file and creates a standalone font (same auto-detection as
    // above). Returns NULL when the file cannot be read or parsed.
    IMSLUG_C_API imslug_core_font* imslug_core_create_font_from_file_ttf(const char* path, int font_index);

    IMSLUG_C_API void imslug_core_destroy_font(imslug_core_font* font);

    // ---------------------------------------------------------------------------
    // Metrics
    // ---------------------------------------------------------------------------
    // Mirrors ImSlugFontMetrics: ascent/descent are pixels at the bake size,
    // rounded like Dear ImGui's stb loader, so a non-ImGui layout matches ImGui
    // text line metrics.
    typedef struct imslug_core_font_metrics
    {
        int UnitsPerEm;
        int HheaAscent;
        int HheaDescent;
        float PixelsPerEm;
        float ScaleForPixelHeight;
        float Ascent;
        float Descent;
    } imslug_core_font_metrics;

    // Mirrors ImSlugGlyphMetrics: AdvanceX and X0..Y1 are pixels at the bake
    // size; AdvanceEm and MinX..MaxY are em-space (1.0 = em, Y up).
    typedef struct imslug_core_glyph_metrics
    {
        float AdvanceX;
        float X0, Y0, X1, Y1;
        float AdvanceEm;
        float MinX, MinY, MaxX, MaxY;
    } imslug_core_glyph_metrics;

    IMSLUG_C_API int imslug_core_get_font_metrics(const imslug_core_font* font, float bake_size_pixels,
                                                  imslug_core_font_metrics* out_metrics);
    IMSLUG_C_API int imslug_core_get_glyph_index(const imslug_core_font* font, uint32_t codepoint);
    IMSLUG_C_API int imslug_core_get_glyph_metrics(const imslug_core_font* font, uint32_t codepoint,
                                                   float bake_size_pixels, imslug_core_glyph_metrics* out_metrics);

    // ---------------------------------------------------------------------------
    // Glyph instances
    // ---------------------------------------------------------------------------
    // One glyph quad. Frozen layout, mirrored by shaders/vulkan/slug.vert; the
    // backend's instance ring stores exactly this record.
    typedef struct imslug_glyph_instance
    {
        float EmMinX, EmMinY, EmMaxX, EmMaxY;                  // em bbox, Y up
        float ScreenMinX, ScreenMinY, ScreenMaxX, ScreenMaxY;  // screen pixels, Y down
        float Jac00, Jac01, Jac10, Jac11;                      // inverse Jacobian
        float BandScaleX, BandScaleY, BandOffsetX, BandOffsetY;
        uint32_t GlyphLocX, GlyphLocY;         // band-pool glyph location
        uint32_t BandMaxWord;                  // bandMaxX | bandMaxY << 16 | E << 28
        float ColorR, ColorG, ColorB, ColorA;  // straight alpha
        uint32_t PaintIndex;                   // paint-pool index, 0xFFFFFFFF = none
    } imslug_glyph_instance;

    // Builds the instance(s) for one codepoint at the pen position (baseline
    // origin, screen pixels, Y down): one instance for a monochrome glyph, one
    // per layer for a COLR color glyph when color fonts are enabled. The
    // placement is an axis-aligned scale+translate (no rotation), matching the
    // Slug pipeline. Returns the number of instances written; 0 for missing or
    // empty glyphs, an uninitialized core, or a null output. Extra color layers
    // beyond `capacity` are dropped.
    IMSLUG_C_API int imslug_core_build_glyph_instances(imslug_core_font* font, uint32_t codepoint, float pen_x,
                                                       float pen_y, float pixels_per_em, float r, float g, float b,
                                                       float a, imslug_glyph_instance* out_instances, int capacity);

    // ---------------------------------------------------------------------------
    // Pool dirty snapshots (incremental GPU uploads)
    // ---------------------------------------------------------------------------
    // A read-only view of the core pools as they are right before an upload.
    // The backend copies the dirty ranges into GPU resources and then calls
    // imslug_core_clear_pool_dirty, so the next snapshot only reports new rows.
    typedef struct imslug_pool_dirty_snapshot
    {
        // Curve pool (RGBA16F: 4 uint16_t per texel = 8 bytes/texel)
        const uint16_t* CurveTexels;
        int CurveWidth;
        int CurveHeight;
        int CurveUsedRows;
        int CurveDirtyRowMin;
        int CurveDirtyRowMax;

        // Band pool (R16G16_UINT: 2 uint16_t per texel = 4 bytes/texel)
        const uint16_t* BandTexels;
        int BandWidth;
        int BandHeight;
        int BandUsedRows;
        int BandDirtyRowMin;
        int BandDirtyRowMax;

        // Paint pool (std430 ImSlugPaintRecord array, 352 bytes/record)
        const void* PaintBytes;
        int PaintCount;
        int PaintRecordSize;
        int PaintDirtyRecordMin;
        int PaintDirtyRecordMax;
    } imslug_pool_dirty_snapshot;

    // Fills `out_snapshot`, returning 1 on success and 0 on invalid arguments
    // (or an uninitialized pool). The pointer fields remain owned by imslug and
    // stay valid until the pools grow or the core is shut down.
    IMSLUG_C_API int imslug_core_get_pool_dirty_snapshot(const struct imslug_pools* pools,
                                                         imslug_pool_dirty_snapshot* out_snapshot);

    // Clears every dirty range (curve + band rows and paint records) after the
    // caller uploaded the snapshot.
    IMSLUG_C_API void imslug_core_clear_pool_dirty(struct imslug_pools* pools);

#ifdef __cplusplus
}  // extern "C"
#endif
