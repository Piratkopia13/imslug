// imslug tests — non-ImGui core text API.
//
// Exercises imslug_core.h without creating an ImGui context: core lifetime,
// standalone font loading, metrics and glyph-instance emission. The font path
// is a TTF; the packed-asset path is covered by the packed suites.

#include "imslug_core.h"

#include "test_util.h"

#include <cstddef>

static_assert(sizeof(imslug_glyph_instance) == 96, "imslug_glyph_instance changed (frozen layout)");
static_assert(offsetof(imslug_glyph_instance, ScreenMinX) == 16, "imslug_glyph_instance layout changed");
static_assert(offsetof(imslug_glyph_instance, PaintIndex) == 92, "imslug_glyph_instance layout changed");

int main()
{
    const imslug_core_config defaults = imslug_core_config_default();
    TEST_CHECK(defaults.MaxGlyphSlabs == 0);
    TEST_CHECK(defaults.EnableColorFonts == 1);
    TEST_CHECK(defaults.DebugDrawBounds == 0);

    TEST_CHECK(imslug_core_is_initialized() == 0);
    TEST_CHECK(imslug_core_init(imslug_core_config_default()) == 1);
    TEST_CHECK(imslug_core_is_initialized() == 1);
    // Idempotent: the second call must not reset the core.
    TEST_CHECK(imslug_core_init(imslug_core_config_default()) == 1);
    TEST_CHECK(imslug_core_get_pools() != nullptr);

    imslug_core_font* font = imslug_core_create_font_from_file_ttf(IMSLUG_TEST_FONT_PATH("Roboto-Regular.ttf"), 0);
    TEST_CHECK(font != nullptr);
    if (font == nullptr)
        return imslug_test::FailureCount() == 0 ? 0 : 1;

    imslug_core_font_metrics fontMetrics = {};
    TEST_CHECK(imslug_core_get_font_metrics(font, 18.0f, &fontMetrics) == 1);
    TEST_CHECK(fontMetrics.UnitsPerEm > 0);
    TEST_CHECK(fontMetrics.PixelsPerEm > 0.0f);
    TEST_CHECK(fontMetrics.Ascent > 0.0f);

    const uint32_t codepoint = (uint32_t)'A';
    TEST_CHECK(imslug_core_get_glyph_index(font, codepoint) > 0);

    imslug_core_glyph_metrics glyphMetrics = {};
    TEST_CHECK(imslug_core_get_glyph_metrics(font, codepoint, 18.0f, &glyphMetrics) == 1);
    TEST_CHECK(glyphMetrics.AdvanceX > 0.0f);
    TEST_CHECK(glyphMetrics.AdvanceEm > 0.0f);
    TEST_CHECK(glyphMetrics.MaxX > glyphMetrics.MinX);

    imslug_glyph_instance instances[16] = {};
    const int built = imslug_core_build_glyph_instances(font, codepoint, 100.0f, 200.0f, 18.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                                        instances, 16);
    TEST_CHECK(built == 1);
    if (built > 0)
    {
        TEST_CHECK(instances[0].ScreenMaxX > instances[0].ScreenMinX);
        TEST_CHECK(instances[0].ScreenMaxY > instances[0].ScreenMinY);
        TEST_CHECK(instances[0].EmMaxX > instances[0].EmMinX);
    }

    // A space has an advance but no outline: no instance is emitted.
    TEST_CHECK(imslug_core_build_glyph_instances(font, (uint32_t)' ', 0.0f, 0.0f, 18.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                                 instances, 16) == 0);

    // Missing codepoints are a clean miss.
    TEST_CHECK(imslug_core_build_glyph_instances(font, 0x10FFFFu, 0.0f, 0.0f, 18.0f, 1.0f, 1.0f, 1.0f, 1.0f, instances,
                                                 16) == 0);

    // Pool dirty snapshots: the first glyph build marks rows, clearing resets
    // the ranges, and a second build marks new rows again.
    {
        imslug_pool_dirty_snapshot snap = {};
        TEST_CHECK(imslug_core_get_pool_dirty_snapshot(imslug_core_get_pools(), &snap) == 1);
        TEST_CHECK(snap.CurveWidth == 4096 && snap.BandWidth == 4096);
        TEST_CHECK(snap.CurveHeight >= snap.CurveUsedRows);
        TEST_CHECK(snap.CurveDirtyRowMin <= snap.CurveDirtyRowMax);
        TEST_CHECK(snap.CurveDirtyRowMax < snap.CurveHeight);
        TEST_CHECK(snap.PaintRecordSize == 352);
        TEST_CHECK(snap.PaintCount >= 0);

        imslug_core_clear_pool_dirty(imslug_core_get_pools());
        imslug_pool_dirty_snapshot cleared = {};
        TEST_CHECK(imslug_core_get_pool_dirty_snapshot(imslug_core_get_pools(), &cleared) == 1);
        TEST_CHECK(cleared.CurveDirtyRowMin > cleared.CurveDirtyRowMax);
        TEST_CHECK(cleared.BandDirtyRowMin > cleared.BandDirtyRowMax);
        TEST_CHECK(cleared.PaintDirtyRecordMin > cleared.PaintDirtyRecordMax);
        TEST_CHECK(cleared.CurveTexels == snap.CurveTexels);
        TEST_CHECK(cleared.BandTexels == snap.BandTexels);

        // Building a new glyph marks rows again.
        TEST_CHECK(imslug_core_build_glyph_instances(font, (uint32_t)'B', 0.0f, 0.0f, 18.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                                     instances, 16) == 1);
        imslug_pool_dirty_snapshot rebuilt = {};
        TEST_CHECK(imslug_core_get_pool_dirty_snapshot(imslug_core_get_pools(), &rebuilt) == 1);
        TEST_CHECK(rebuilt.CurveDirtyRowMin <= rebuilt.CurveDirtyRowMax);
        TEST_CHECK(rebuilt.BandDirtyRowMin <= rebuilt.BandDirtyRowMax);

        imslug_core_clear_pool_dirty(nullptr);
        TEST_CHECK(imslug_core_get_pool_dirty_snapshot(nullptr, &snap) == 0);
        TEST_CHECK(imslug_core_get_pool_dirty_snapshot(imslug_core_get_pools(), nullptr) == 0);
    }

    imslug_core_destroy_font(font);
    imslug_core_shutdown();
    TEST_CHECK(imslug_core_is_initialized() == 0);
    TEST_CHECK(imslug_core_get_pools() == nullptr);

    return imslug_test::FailureCount() == 0 ? 0 : 1;
}
