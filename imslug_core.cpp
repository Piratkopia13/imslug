// imslug — Slug-based GPU text rendering for Dear ImGui.
//
// imslug_core.cpp — implementation of the non-ImGui core text API
// (imslug_core.h): core lifetime, standalone fonts, metrics and glyph-instance
// emission. No ImGui context, ImFont or ImDrawData is touched here.
//
// No ImGui context, ImFont or ImDrawData is used here. The TU includes
// imslug.h only for the shared ImSlug::Config defaults; the ImGui-facing
// adapter remains in imslug_imgui_adapter.cpp.

#include "imslug_core.h"

#include "imslug.h"
#include "imslug_colr.h"
#include "imslug_font.h"
#include "imslug_glyphgen.h"
#include "imslug_internal.h"
#include "imslug_packed.h"
#include "imslug_packer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert(sizeof(imslug_glyph_instance) == sizeof(ImSlug::ImSlugGlyphInstance),
              "imslug_glyph_instance must mirror the internal frozen instance layout");
static_assert(offsetof(imslug_glyph_instance, ScreenMinX) == offsetof(ImSlug::ImSlugGlyphInstance, ScreenMinX),
              "imslug_glyph_instance layout mismatch");
static_assert(offsetof(imslug_glyph_instance, PaintIndex) == offsetof(ImSlug::ImSlugGlyphInstance, PaintIndex),
              "imslug_glyph_instance layout mismatch");

namespace
{
    ImSlug::ImSlugFont* AsFont(imslug_core_font* font)
    {
        return reinterpret_cast<ImSlug::ImSlugFont*>(font);
    }

    ImSlug::ImSlugGlyphInstance* AsInstances(imslug_glyph_instance* instances)
    {
        return reinterpret_cast<ImSlug::ImSlugGlyphInstance*>(instances);
    }

    const ImSlug::ImSlugFont* AsFont(const imslug_core_font* font)
    {
        return reinterpret_cast<const ImSlug::ImSlugFont*>(font);
    }

    unsigned char* ReadFile(const char* path, int* outSize)
    {
        *outSize = 0;
        if (path == nullptr)
            return nullptr;

#if defined(_MSC_VER)
        FILE* file = nullptr;
        if (fopen_s(&file, path, "rb") != 0)
            file = nullptr;
#else
        FILE* file = fopen(path, "rb");
#endif
        if (file == nullptr)
            return nullptr;

        if (fseek(file, 0, SEEK_END) != 0)
        {
            fclose(file);
            return nullptr;
        }
        const long size = ftell(file);
        if (size <= 0 || size > 0x7FFFFFFF)
        {
            fclose(file);
            return nullptr;
        }
        if (fseek(file, 0, SEEK_SET) != 0)
        {
            fclose(file);
            return nullptr;
        }

        unsigned char* data = (unsigned char*)malloc((size_t)size);
        if (data == nullptr)
        {
            fclose(file);
            return nullptr;
        }
        const size_t read = fread(data, 1, (size_t)size, file);
        fclose(file);
        if (read != (size_t)size)
        {
            free(data);
            return nullptr;
        }

        *outSize = (int)size;
        return data;
    }
}  // namespace

imslug_core_config imslug_core_config_default(void)
{
    imslug_core_config config;
    config.MaxGlyphSlabs = 0;
    config.EnableColorFonts = 1;
    config.DebugDrawBounds = 0;
    return config;
}

int imslug_core_init(imslug_core_config config)
{
    ImSlug::Config cfg;
    cfg.MaxGlyphSlabs = config.MaxGlyphSlabs;
    cfg.EnableColorFonts = config.EnableColorFonts != 0;
    cfg.DebugDrawBounds = config.DebugDrawBounds != 0;
    return ImSlug::InitCore(cfg) ? 1 : 0;
}

void imslug_core_shutdown(void)
{
    ImSlug::Shutdown();
}

int imslug_core_is_initialized(void)
{
    return ImSlug::IsInitialized() ? 1 : 0;
}

struct imslug_pools* imslug_core_get_pools(void)
{
    return reinterpret_cast<struct imslug_pools*>(ImSlug::ImSlugGetPools());
}

imslug_core_font* imslug_core_create_font_from_memory(const void* data, int data_size, int font_index, int copy_data)
{
    if (data == nullptr || data_size <= 0 || font_index < 0)
        return nullptr;

    ImSlug::ImSlugFont* font = nullptr;
    if (ImSlug::ImSlugPackedIsContainer(data, data_size))
    {
        font = ImSlug::ImSlugCreateFontFromPackedMemory(data, data_size);
    }
#if !defined(IMSLUG_NO_STBTT)
    else
    {
        font = ImSlug::ImSlugCreateFontFromMemory(data, data_size, font_index, copy_data != 0);
    }
#endif

    return reinterpret_cast<imslug_core_font*>(font);
}

imslug_core_font* imslug_core_create_font_from_file_ttf(const char* path, int font_index)
{
    int size = 0;
    unsigned char* data = ReadFile(path, &size);
    if (data == nullptr)
        return nullptr;

    // The file buffer is released below, so the font must own a copy.
    imslug_core_font* font = imslug_core_create_font_from_memory(data, size, font_index, /*copy_data=*/1);
    free(data);
    return font;
}

void imslug_core_destroy_font(imslug_core_font* font)
{
    ImSlug::ImSlugDestroyFont(AsFont(font));
}

int imslug_core_get_font_metrics(const imslug_core_font* font, float bake_size_pixels,
                                 imslug_core_font_metrics* out_metrics)
{
    const ImSlug::ImSlugFont* coreFont = AsFont(font);
    if (coreFont == nullptr || out_metrics == nullptr || !(bake_size_pixels > 0.0f))
        return 0;

    ImSlug::ImSlugFontMetrics metrics;
    ImSlug::ImSlugGetFontMetrics(coreFont, bake_size_pixels, &metrics);
    out_metrics->UnitsPerEm = metrics.UnitsPerEm;
    out_metrics->HheaAscent = metrics.HheaAscent;
    out_metrics->HheaDescent = metrics.HheaDescent;
    out_metrics->PixelsPerEm = metrics.PixelsPerEm;
    out_metrics->ScaleForPixelHeight = metrics.ScaleForPixelHeight;
    out_metrics->Ascent = metrics.Ascent;
    out_metrics->Descent = metrics.Descent;
    return 1;
}

int imslug_core_get_glyph_index(const imslug_core_font* font, uint32_t codepoint)
{
    const ImSlug::ImSlugFont* coreFont = AsFont(font);
    if (coreFont == nullptr)
        return 0;
    return ImSlug::ImSlugGetGlyphIndex(coreFont, codepoint);
}

int imslug_core_get_glyph_metrics(const imslug_core_font* font, uint32_t codepoint, float bake_size_pixels,
                                  imslug_core_glyph_metrics* out_metrics)
{
    const ImSlug::ImSlugFont* coreFont = AsFont(font);
    if (coreFont == nullptr || out_metrics == nullptr || !(bake_size_pixels > 0.0f))
        return 0;

    ImSlug::ImSlugGlyphMetrics metrics;
    if (!ImSlug::ImSlugGetGlyphMetrics(coreFont, codepoint, bake_size_pixels, &metrics))
        return 0;

    out_metrics->AdvanceX = metrics.AdvanceX;
    out_metrics->X0 = metrics.X0;
    out_metrics->Y0 = metrics.Y0;
    out_metrics->X1 = metrics.X1;
    out_metrics->Y1 = metrics.Y1;
    out_metrics->AdvanceEm = metrics.AdvanceEm;
    out_metrics->MinX = metrics.MinX;
    out_metrics->MinY = metrics.MinY;
    out_metrics->MaxX = metrics.MaxX;
    out_metrics->MaxY = metrics.MaxY;
    return 1;
}

int imslug_core_build_glyph_instances(imslug_core_font* font, uint32_t codepoint, float pen_x, float pen_y,
                                      float pixels_per_em, float r, float g, float b, float a,
                                      imslug_glyph_instance* out_instances, int capacity)
{
    ImSlug::ImSlugFont* coreFont = AsFont(font);
    ImSlug::ImSlugPools* pools = ImSlug::ImSlugGetPools();
    if (coreFont == nullptr || pools == nullptr || out_instances == nullptr || capacity <= 0 || !(pixels_per_em > 0.0f))
        return 0;

    const int glyphIndex = ImSlug::ImSlugGetGlyphIndex(coreFont, codepoint);
    if (glyphIndex <= 0)
        return 0;

    const ImSlug::Config* config = ImSlug::ImSlugGetConfig();
    if (config != nullptr && config->EnableColorFonts)
    {
        const ImSlug::ImSlugColorGlyph* colorGlyph = nullptr;
        if (ImSlug::ImSlugGetColorGlyph(coreFont, pools, glyphIndex, &colorGlyph) == ImSlug::ImSlugBuildStatus_Ok &&
            colorGlyph != nullptr && colorGlyph->LayerCount > 0)
        {
            return ImSlug::ImSlugBuildColorGlyphInstances(colorGlyph, pen_x, pen_y, pixels_per_em, a,
                                                          AsInstances(out_instances), capacity, nullptr);
        }
    }

    const ImSlug::ImSlugGlyphRecord* record = nullptr;
    if (ImSlug::ImSlugGetGlyphRecord(coreFont, pools, codepoint, &record) != ImSlug::ImSlugBuildStatus_Ok ||
        record == nullptr || record->CurveCount == 0)
        return 0;

    ImSlug::ImSlugBuildGlyphInstance(record, pen_x, pen_y, pixels_per_em, r, g, b, a, AsInstances(out_instances));
    return 1;
}

int imslug_core_get_pool_dirty_snapshot(const struct imslug_pools* pools, imslug_pool_dirty_snapshot* out_snapshot)
{
    if (pools == nullptr || out_snapshot == nullptr)
        return 0;

    const ImSlug::ImSlugPools* corePools = reinterpret_cast<const ImSlug::ImSlugPools*>(pools);
    memset(out_snapshot, 0, sizeof(*out_snapshot));
    out_snapshot->CurveTexels = corePools->Curves.Texels;
    out_snapshot->CurveWidth = corePools->Curves.Width;
    out_snapshot->CurveHeight = corePools->Curves.Height;
    out_snapshot->CurveUsedRows = corePools->Curves.UsedRows;
    out_snapshot->CurveDirtyRowMin = corePools->Curves.DirtyRowMin;
    out_snapshot->CurveDirtyRowMax = corePools->Curves.DirtyRowMax;

    out_snapshot->BandTexels = corePools->Bands.Texels;
    out_snapshot->BandWidth = corePools->Bands.Width;
    out_snapshot->BandHeight = corePools->Bands.Height;
    out_snapshot->BandUsedRows = corePools->Bands.UsedRows;
    out_snapshot->BandDirtyRowMin = corePools->Bands.DirtyRowMin;
    out_snapshot->BandDirtyRowMax = corePools->Bands.DirtyRowMax;

    out_snapshot->PaintBytes = corePools->Paints.Bytes;
    out_snapshot->PaintCount = corePools->Paints.Count;
    out_snapshot->PaintRecordSize = (int)sizeof(ImSlug::ImSlugPaintRecord);
    out_snapshot->PaintDirtyRecordMin = corePools->Paints.DirtyRecordMin;
    out_snapshot->PaintDirtyRecordMax = corePools->Paints.DirtyRecordMax;
    return 1;
}

void imslug_core_clear_pool_dirty(struct imslug_pools* pools)
{
    if (pools == nullptr)
        return;
    ImSlug::ImSlugPools* corePools = reinterpret_cast<ImSlug::ImSlugPools*>(pools);
    ImSlug::ImSlugPoolClearDirtyRows(corePools);
}
