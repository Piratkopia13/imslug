# Binding imslug — C API and Rust bindings

This document is for authors of language bindings and for C applications that
consume imslug without the C++ API. The C++ API (`imslug.h`,
`backends/imslug_impl_vulkan.h`) is canonical; the C API is an `extern "C"`
mirror with additions only, and this file records its conventions, the ABI
policy and the binding status.

Status: the C API and the C example are complete and CI-gated. The standalone
Vulkan core has a C mirror (`imslug_vulkan_*`) plus a renderer-agnostic
`imslug_set_render_io` hook, so non-C++ renderers can drive the Slug pipeline
without the stock ImGui Vulkan backend. `imslug_core.h` adds a non-ImGui core
text API (standalone fonts, metrics and glyph instances) for renderers that do
not go through ImGui draw data at all. The Rust wrapper crate (`imslug-rs`, a
sibling local repository) builds on that with a safe `dear-imgui-rs` +
`dear-imgui-ash` integration, safe core-text wrappers and a headless
visual-parity suite. The legacy `imgui-rs` 0.12 / `imgui-rs-vulkan-renderer`
path remains unsupported because it is pinned to Dear ImGui 1.89 — see
[the Rust integration status](#dear-imgui-rs--dear-imgui-ash-status). The
`.imslug` packed-asset loader is auto-detected by content in the same
font-add entry points and comes with two additive C entries —
`imslug_is_packed_font_data` and `imslug_validate_packed_font_data`; the format
is documented in `docs/PACKED_FORMAT.md`.

## Files

| File | What it is |
|---|---|
| `imslug_c.h` | The C API: core mirror + Vulkan and OpenGL entry points (C11-clean, no `imgui.h`). |
| `imslug_c.cpp` | Core mirror implementation (int↔bool config translation, statistics copy). |
| `imslug_core.h` | Non-ImGui core text API: standalone fonts, metrics, glyph instances (C11/C++11, no `imgui.h`). |
| `imslug_core.cpp` | Core text implementation over the internal font/glyph/pool API. |
| `backends/imslug_c_vulkan.cpp` | Vulkan C entry points (lives in `backends/`: the core stays backend-independent). |
| `backends/imslug_c_opengl3.cpp` | OpenGL 3.2+ / OpenGL ES 3.0+ C entry points (lives in `backends/`). |
| `example/c/` | Pure-C11 example: CPU smoke always, headless Vulkan frame with `--vulkan`. |
| `tests/test_c_abi.c` | C11 + strict-warnings compilation and struct-layout gate. |
| `tests/test_c_api.cpp` | C++ mirror checks (C API vs canonical C++ API, value for value). |
| `tests/test_packed_loader.cpp` | Packed `.imslug` validation/loader checks incl. the new C entries (runs without the TTF parser). |
| `tests/golden/` | Headless Vulkan goldens; `example/c --vulkan-standalone` is the C-API standalone proof. |
| `imslug-rs` (sibling repo) | Rust wrapper crate: `sys` declarations, safe core/Vulkan wrappers, `dear-imgui-ash` bridge, headless parity suite. |

The C API is compiled into the `imslug` library; the backend C entry points into
`imslug_vulkan` and `imslug_opengl3` (link the appropriate backend, like the C++
integration does).

## Conventions (read this before binding)

* **Symbols are `imslug_*`** (spelled out: `imslug_init`,
  `imslug_add_font_from_file_ttf`, `imslug_impl_vulkan_init`, …). The C++ API
  keeps its `ImSlug::` / `ImSlug_ImplVulkan_*` names; the C mirror is 1:1 by
  meaning.
* **No C++ construct leaks**: fixed-size POD structs, opaque pointers for
  ImGui handles, `int` (0/1) for booleans — never C++ `bool` in the ABI.
  `imslug_config`, `imslug_statistics` and `imslug_vulkan_init_info` are
  passed/returned **by value** and contain no pointers with allocation
  semantics.
* **Opaque handles** (`ImFont*`, `ImFontConfig*`, `ImDrawData*`, `ImDrawList*`,
  `ImDrawCmd*`) are forward-declared in `imslug_c.h`; their definitions must
  come from the app's Dear ImGui binding (cimgui for C, imgui-sys/bindgen for
  Rust). `NULL` font configs/glyph ranges select Dear ImGui's defaults.
* **`imslug_wchar` must match the app's `ImWchar`**: 16-bit by default,
  32-bit when the ImGui build defines `IMGUI_USE_WCHAR32` (also define
  `IMSLUG_WCHAR32` for the C header when your binding does not surface
  `IMGUI_USE_WCHAR32`). Non-BMP codepoints (e.g. color emoji) require the
  32-bit configuration in the whole build — a 16-bit `ImWchar` cannot address
  them. This project's own builds define it by default (`IMSLUG_WCHAR32=ON`,
  public on the Dear ImGui target), so a C consumer that links `imslug` gets a
  32-bit `imslug_wchar`; match that macro in bindings that compile the C header
  separately.
* **Vulkan declarations are conditional**: include `<vulkan/vulkan.h>` before
  `imslug_c.h`, or define `IMSLUG_C_VULKAN` to have the header include it.
  The standalone core is built with `IMSLUG_VULKAN_IMGUI_BACKEND=ON` (default);
  an integration that only wants the standalone core configures with
  `-DIMSLUG_VULKAN_IMGUI_BACKEND=OFF`, which defines
  `IMSLUG_NO_IMGUI_VULKAN_BACKEND` and hides the `imslug_impl_vulkan_*`
  declarations.
* **OpenGL declarations are conditional**: define `IMSLUG_C_OPENGL3` before
  including `imslug_c.h`. The core declarations are always visible, so the
  header stays dependency-free for CPU-only consumers.
* **Version**: `IMSLUG_VERSION_MAJOR/MINOR/PATCH/NUM/STRING` mirror
  `imslug.h`; `imslug_version_string()` / `imslug_version_num()` return the
  values compiled into the library. Additions are source- and ABI-compatible;
  a struct layout change is an ABI break and bumps the version (0.x policy:
  new capabilities land as new entry points first).
* **Threading**: like Dear ImGui, imslug is single-threaded. Every entry point
  must be called from the thread that owns the ImGui context; there is no
  internal synchronization.
* **Context requirement**: `imslug_init` and the font-add functions require a
  live ImGui context (create it first); the Vulkan module additionally
  requires the stock renderer backend to be initialized (it sets
  `ImGuiBackendFlags_RendererHasTextures`, which the pre-pass requires).

## Non-ImGui core text (`imslug_core.h`)

The core header is the dependency-free path for renderers that own their text
layout: it does not include `imgui.h` and never needs an ImGui context or
`ImDrawData`. It reuses the same font parser, glyph records, curve/band pools
and frozen glyph-instance layout as the ImGui path.

```c
imslug_core_init(imslug_core_config_default());

imslug_core_font* font = imslug_core_create_font_from_file_ttf("fonts/Inter.ttf", 0);
imslug_core_glyph_metrics metrics;
imslug_core_get_glyph_metrics(font, 'A', 18.0f, &metrics);

imslug_glyph_instance instances[16];
int count = imslug_core_build_glyph_instances(font, 'A', pen_x, pen_y, 18.0f,
                                              1, 1, 1, 1, instances, 16);

/* GPU side, once: imslug_vulkan_init(&vk) (or imslug_opengl3_init). */
imslug_vulkan_upload_pools(cmd, imslug_core_get_pools(), frame_index);
imslug_glyph_instance* out = imslug_vulkan_reserve_instances((uint32_t)count, &first);
memcpy(out, instances, count * sizeof(instances[0]));
imslug_vulkan_draw(cmd, &draw_info /* FrameIndex, FirstInstance, InstanceCount, ... */);
```

`imslug_core_init` is idempotent and shares the core state with
`imslug_init`, so an app that uses both the ImGui path and the core path can
initialize once, in either order (the first configuration wins). A repeated
`imslug_init` keeps its historical reinitialize behavior; call
`imslug_shutdown` first when changing a configuration established by
`imslug_core_init`. Fonts created by `imslug_core_create_font_from_*` are
standalone and must be released with `imslug_core_destroy_font`; they are not
owned by an ImGui atlas. The
`imslug_core_build_glyph_instances` placement is an axis-aligned
scale+translate (no rotation), matching the Slug shader; color glyphs emit one
instance per layer when `EnableColorFonts` is set.

## Minimal C integration

The order is identical to the C++ API (`imslug.h` documents each step). With
cimgui names for the ImGui calls:

```c
igCreateContext(NULL);                          /* live context first */
ImGui_ImplVulkan_Init(&init_info);              /* stock backend, unchanged */
imslug_init(imslug_config_default());           /* core: pools + registry */

imslug_vulkan_init_info vk = imslug_vulkan_init_info_default();
vk.PhysicalDevice = ...; vk.Device = ...; vk.Queue = ...; vk.QueueFamily = ...;
vk.ImageCount = image_count; vk.RenderPass = render_pass; vk.Subpass = 0;
imslug_impl_vulkan_init(vk);                    /* imslug Vulkan module */

ImFont* font = imslug_add_font_from_file_ttf("fonts/Inter.ttf", 18.0f, NULL, NULL);
igGetIO()->FontDefault = font;                  /* or push it per window */

/* per frame, before the render pass: */
imslug_impl_vulkan_upload_pools(cmd);           /* dirty glyph-pool rows only */
/* inside the render pass, instead of ImGui_ImplVulkan_RenderDrawData: */
imslug_impl_vulkan_render_draw_data(igGetDrawData(), cmd, pipeline);

/* shutdown: Vulkan module first, then the core, then the context */
imslug_impl_vulkan_shutdown();
imslug_shutdown();
igDestroyContext(NULL);
```

A renderer that does not use the stock ImGui Vulkan backend (Rust, Zig, a
custom C++ renderer) uses the standalone core instead. It registers its own
`imslug_render_io` and walks the draw commands itself:

```c
imslug_init(imslug_config_default());
imslug_vulkan_init_info vk = imslug_vulkan_init_info_default();
/* fill PhysicalDevice/Device/Queue/QueueFamily/ImageCount/RenderPass ... */
imslug_vulkan_init(&vk);                       /* no ImGui adapter, no RenderIO */
imslug_set_render_io(&my_render_io);           /* GetFrameIndex/Reserve/ DrawBatch */

/* per frame, outside the render pass: */
uint32_t frame_index = frame_counter % imslug_vulkan_get_frames_in_flight();
imslug_vulkan_upload_pools(cmd, imslug_get_pools(), frame_index);
imslug_preprocess_draw_data(draw_data);

/* inside the render pass, with the viewport bound: */
for each ImDrawCmd:
    if (cmd.UserCallback != NULL && cmd.UserCallbackData != NULL)
        imslug_draw_callback(list, &cmd);      /* -> RenderIO.DrawBatch */
```

`imslug_set_render_io` copies the struct (the `Name` string is copied too), but
`UserData` stays caller-owned and must outlive the registration. The callbacks
run on the ImGui context thread; they must not unwind into C and must not
re-enter the pre-pass. Last registration wins, and `imslug_vulkan_init` does
**not** register a renderer (unlike `imslug_impl_vulkan_init`). See the
`imslug-rs` crate for a complete safe implementation.

For OpenGL 3.2+ / OpenGL ES 3.0+:

```c
igCreateContext(NULL);
ImGui_ImplOpenGL3_Init(glsl_version);
imslug_init(imslug_config_default());
imslug_impl_opengl3_init(glsl_version);

ImFont* font = imslug_add_font_from_file_ttf("fonts/Inter.ttf", 18.0f, NULL, NULL);
igGetIO()->FontDefault = font;

/* per frame: */
imslug_impl_opengl3_upload_pools();
imslug_impl_opengl3_render_draw_data(igGetDrawData());
ImGui_ImplOpenGL3_RenderDrawData(igGetDrawData());

/* shutdown: */
imslug_impl_opengl3_shutdown();
imslug_shutdown();
ImGui_ImplOpenGL3_Shutdown();
igDestroyContext(NULL);
```

A C app that also wants Dear ImGui itself links cimgui (generated bindings for
the same Dear ImGui version). The example (`example/c/`) does not vendor
cimgui: it ships a tiny example-local shim (`example/c/imgui_c_shim.*`) for the
few ImGui entry points it needs, and consumes imslug exclusively through
`imslug_c.h`.

Build and run the example:

```sh
scripts/build.sh                                  # builds imslug_example_c (default)
build/imslug_example_c                            # CPU smoke (no GPU needed)
build/imslug_example_c --vulkan --screenshot out.ppm   # headless offscreen frame
```

`--vulkan` exits 77 (ctest `SKIP_RETURN_CODE`) when no usable Vulkan device
exists; the environment variables `IMSLUG_VALIDATION=0` and
`IMSLUG_VK_DEVICE=<n>` mirror the C++ example.

## Packed `.imslug` assets

`imslug_add_font_from_file_ttf` and `imslug_add_font_from_memory_ttf` accept
**both** TTF/OTF bytes and `.imslug` packed assets: the kind is auto-detected by
content (the container magic), not by file extension, so no binding code has to
choose an entry point. A packed asset skips outline parsing entirely and works
in builds configured without the TTF parser (`-DIMSLUG_TTF_PARSER=OFF`); the
format and the generator CLI are documented in `docs/PACKED_FORMAT.md`.

Two additive entries support tooling and defensive loaders:

```c
/* 1 when data starts with the .imslug magic (cheap sniff, no parsing). */
int imslug_is_packed_font_data(const void* data, int data_size);

/* Full structural validation of a v1 asset; 1 valid / 0 invalid, with an
   optional NUL-terminated reason in error_message. Never crashes. */
int imslug_validate_packed_font_data(const void* data, int data_size,
                                     char* error_message, int error_message_capacity);
```

Both are additions (the existing ABI is unchanged); bind them freely.
`imslug-rs` exposes them as `is_packed_font_data` /
`validate_packed_font_data`, and its `add_font_from_*` paths auto-detect packed
assets (`add_font_from_file_ttf("font.imslug", ...)`). `tests/packed.rs` pins
the committed asset and the corrupt/truncated rejection paths.

## Vulkan entry points

`imslug_vulkan_init_info` is the C mirror of `ImSlugVulkanInitInfo`; fill it
from your renderer's Vulkan objects. A zero `MSAASamples` selects
`VK_SAMPLE_COUNT_1_BIT`; a zero `MaxInstancesPerFrame` selects
`Config::MaxInstancesPerFrame`, then the backend default (16384) with adaptive
growth on overflow, while a nonzero value is a fixed hard cap. The
instance/device API version must be ≥ 1.2 (the committed SPIR-V is 1.5).

`imslug_impl_vulkan_init` maps to the additive C++
`ImSlug_ImplVulkan_InitFromVulkanInfo` — the entry point for integrations that
never hold an `ImGui_ImplVulkan_InitInfo` but still render through the stock
ImGui Vulkan backend. It registers the render interface and initializes the
standalone core exactly like `ImSlug_ImplVulkan_Init` does from an
`ImGui_ImplVulkan_InitInfo`; the debug overlay seeds from
`Config::DebugDrawBounds`.

The standalone core entries — `imslug_vulkan_{init,shutdown,upload_pools,
get_frames_in_flight,get_instance_capacity,get_instance_data,
reserve_instances,draw,build_ortho_mvp}` plus
`imslug_vulkan_{init_info,draw_info}_default` — do **not** register a renderer
and do **not** touch ImGui's Vulkan backend. `imslug_vulkan_upload_pools` takes
the explicit `frame_index` and selects it as the instance-ring slot (resetting
the reservation cursor); `imslug_vulkan_reserve_instances` then hands out
slot-relative records. `imslug_vulkan_draw` records the whole Slug draw, so the
caller only owns the viewport and the render pass / dynamic-rendering scope.
`imslug_vulkan_build_ortho_mvp` accepts a non-zero display origin (the
multi-viewport-ready matrix); with `(0, 0)` it matches the C++
`ImSlugVulkanBuildOrthoMVP` bit for bit.

Debug overlay flags: `IMSLUG_VULKAN_DEBUG_OVERLAY_GLYPH_BOUNDS`,
`..._BAND_GRID`, `..._REF_HEAT` (combine; 0 = off). The standalone path passes
them in `imslug_vulkan_draw_info::DebugFlags`; the ImGui adapter has
`imslug_impl_vulkan_set_debug_overlay` / `..._get_debug_overlay`.

## Font loader interop

Bindings that add fonts through their own ImGui wrapper (cimgui,
`dear-imgui-rs`, a custom C++ overlay) can obtain imslug's loader:
`imslug_get_font_loader()` returns the stable `ImFontLoader*`, and
`imslug_prepare_font_config()` installs it plus the metric-neutral fields
(`Oversample* = 1`, `RasterizerDensity = 1`, no snapping/offsets/advance caps).
Add the TTF bytes through the wrapper's normal `AddFontFromMemoryTTF` path with
that config. `dear-imgui-rs` wraps it as
`FontConfig::font_loader(imslug::slug_font_loader())`; the resulting `FontId`
is atlas-validated and safe to push.

## Ownership and shutdown

* Fonts returned by `imslug_add_font_from_*` are ordinary `ImFont` objects
  owned by the ImGui atlas; `imslug_shutdown()` invalidates their Slug data
  without touching the atlas. Destroy order: Vulkan module → core → context.
* `imslug_add_font_from_memory_ttf` transfers ownership of `data` to the atlas
  by default (Dear ImGui frees it; set
  `ImFontConfig::FontDataOwnedByAtlas = false` to keep ownership). imslug keeps
  its own copy of the outline data, and the caller must keep the bytes alive
  until the atlas is built — the same contract as stock Dear ImGui.
* `imslug_shutdown()` is idempotent; `imslug_get_statistics(NULL)`,
  `imslug_new_frame()`, `imslug_is_registered(NULL)` and
  `imslug_draw_callback(NULL, NULL)` are documented no-ops.

## Known limits (bindings must surface these)

* ImFontConfig overrides that would change the baked metrics (`Oversample*`,
  `PixelSnapH`, `RasterizerDensity`, `GlyphOffset`, `ExtraSizeScale`,
  `MergeMode`, `GlyphMinAdvanceX`) are ignored with an assert: Slug glyphs are
  rasterized analytically. Everything else is honored like stock.
* A Slug font's glyphs are **rect-less**: no atlas bitmaps are allocated and
  the glyph UVs are imslug handles. Do not sample the atlas for them.
* The pre-pass refuses to rewrite draw data without
  `ImGuiBackendFlags_RendererHasTextures` and
  `PlatformIO::DrawCallback_ResetRenderState`; without a registered backend
  module the draw data is left untouched (stock rendering).
* Color glyphs render one instance per COLR layer with per-fragment paint
  evaluation; the documented composite approximations are in
  `docs/DESIGN.md` section 9. `Config::EnableColorFonts = false` disables the
  path.
* Non-BMP emoji need `IMGUI_USE_WCHAR32` in the whole build (see above).
* Packed `.imslug` v1 assets are **monochrome only**: a packed font has no
  COLR/CPAL payload, so color glyphs fall back to their glyf outline (empty for
  most emoji fonts). Bake color fonts with the TTF path until a future
  container version adds color data.

## Rust bindings (`imslug-rs`, sibling repo)

`../imslug-rs` (sibling checkout, public GitHub repo
[`Piratkopia13/imslug-rs`](https://github.com/Piratkopia13/imslug-rs)) contains
the `imslug` wrapper crate. It builds imslug through
CMake and links it against the Dear ImGui build owned by `dear-imgui-sys`, so
the crate, `dear-imgui-rs`, `dear-imgui-ash` and the C++ core share one ImGui
instance and one symbol table (the crate keeps `links = "imslug"`,
`dear-imgui-sys` keeps `links = "dear-imgui"`).

* `src/sys.rs` — hand-written `extern "C"` declarations mirroring `imslug_c.h`
  (core, font-loader interop, RenderIO, packed assets and the standalone Vulkan
  core; no bindgen/libclang requirement), plus size/offset ABI tests.
* `src/lib.rs` — safe core wrapper: `Config`, `init`, `shutdown`,
  `add_font_from_*`, `is_registered`, packed-asset validation, `Statistics`,
  version, `preprocess_draw_data`, and `slug_font_loader()` (typed
  `dear_imgui_rs::FontLoader`).
* `src/vulkan.rs` — `VulkanBackend` RAII lifetime, `FrameDrawParams` +
  `frame_scope`, the C `RenderIO` trampolines (panic-contained), scissor
  clamping and the ortho MVP.
* `src/dear_imgui_ash.rs` — `add_font_from_file_ttf`/`add_font_from_memory`
  returning an atlas-validated `FontId`, plus `SlugAshBridge`
  (`prepare_and_upload` → `cmd_draw`) for `dear-imgui-ash`.
* `build.rs` — configures/builds imslug in `target/imslug-cmake` (`-bundled` /
  `-core` for the other Dear ImGui ownership modes; override with
  `IMSLUG_SOURCE_DIR` / `IMSLUG_RS_BUILD_DIR`). Under `dear-imgui` it compiles
  headers-only against `DEP_DEAR_IMGUI_IMGUI_INCLUDE_PATH`, forwards every
  `DEP_DEAR_IMGUI_DEFINE_*`, disables the ImGui Vulkan adapter, aligns
  `IMSLUG_WCHAR32` and the MSVC CRT (`crt-static` → `/MT`), tracks the imslug
  sources with `rerun-if-changed` and reconfigures when its recorded inputs
  change. Under `bundled-imgui` it keeps the standalone CMake build and the
  small context shim.
* `tests/vulkan_render.rs` — headless visual parity (render-pass + dynamic
  rendering, 1x/2x/3x), packed asset, mixed fallback, ring overflow and the
  glyph-bounds overlay, using imslug's golden budgets.
* `tests/packed.rs` — `.imslug` validation; `tests/smoke.rs` — bundled CPU smoke.

```sh
cd ../imslug-rs
cargo test                                                   # shared dear-imgui build
cargo test --no-default-features --features bundled-imgui,wchar32
cargo test --features dear-imgui-ash                         # including Vulkan
IMSLUG_REQUIRE_VULKAN=1 cargo test --features dear-imgui-ash --test vulkan_render
```

The Vulkan suite skips cleanly (`[skip]`) when no device exists;
`IMSLUG_REQUIRE_VULKAN=1` makes that a failure (the CI lavapipe setting).

## `dear-imgui-rs` / `dear-imgui-ash` status

**Decision: `dear-imgui-rs` 0.23 + `dear-imgui-ash` 0.23 is the supported
Rust path** (Dear ImGui v1.93.1 WIP docking; the adapter also compiles against
the standalone pin v1.92.9b). The three old blockers are resolved:

1. **Renderer-agnostic draw hook.** `imslug_set_render_io` registers a custom
   `ImSlugRenderIO` with user data; the standalone `imslug_vulkan_*` mirror
   records the draws. The Slug path no longer depends on
   `ImGui_ImplVulkan_RenderState`.
2. **A single shared Dear ImGui build.** `imslug-rs` configures imslug with
   `IMSLUG_IMGUI_HEADERS_ONLY=ON` and `IMSLUG_VULKAN_IMGUI_BACKEND=OFF` against
   `dear-imgui-sys`'s exact headers/defines; only `dear-imgui-sys` compiles
   Dear ImGui. The `dear-imgui-rs` `FontId` is produced by
   `FontConfig::font_loader(imslug::slug_font_loader())`, so no private handle
   construction is needed.
3. **Renderer callback support.** `dear-imgui-ash` executes
   `DrawCmd::RawCallback` and `DrawCmd::ResetRenderState` in command order and
   publishes the dynamic viewport matching `DisplaySize * FramebufferScale`.
   `SlugAshBridge` runs the pre-pass between `prepare_frame` and `cmd_draw`.

Dear ImGui 1.93 changed the `ImFontLoader` shape: `FontSrcGetGlyphIndexFromCodepoint`
is now required and `FontSrcContainsGlyph` / `FontBakedLoadGlyph` take an `int`
glyph index instead of a codepoint. The adapter selects the 1.92 or 1.93 shape
from `IMGUI_VERSION_NUM`; the synthetic ellipsis uses a tagged sentinel index on
1.93.

Known limits: one RenderIO per process (last registration wins); the bridge is
single-threaded and synchronous (`FrameSnapshot`/detached rendering rejects raw
callbacks); multi-viewport secondary viewports remain deferred (documented in
`INTEGRATION.md` §9 and `DESIGN.md` §8). The legacy `imgui-rs` 0.12
(Dear ImGui 1.89.2) and `imgui-rs` `main` (1.91.3) stay below imslug's
1.92.8 floor, and `imgui-rs-vulkan-renderer` ignores the callback commands; a
compatibility shim would have to reimplement the 1.92 dynamic font system and
is not planned. The `rusty-sail` consumer migration is a separate, owner-owned
follow-up.

## CI coverage

* Every job builds the C example (default `IMSLUG_BUILD_C_EXAMPLE=ON`) and runs
  `imslug_c_example` (CPU smoke) + `imslug_c_abi` + `imslug_c_api` via
  `scripts/test.*`. The packed-asset suites (`imslug_packed_loader`,
  `imslug_packed_roundtrip`, `imslug_asset_fresh`, `imslug_golden_packed*`) run
  in the same jobs.
* The lavapipe job also runs `build/imslug_example_c --vulkan` (stock ImGui
  adapter) and `--vulkan-standalone` (standalone `imslug_vulkan_*` +
  `imslug_set_render_io`), full offscreen frames through the C API with
  validation layers on.
* A headers-only configure job builds `imslug` + `imslug_vulkan` with
  `-DIMSLUG_IMGUI_HEADERS_ONLY=ON -DIMSLUG_VULKAN_IMGUI_BACKEND=OFF` against an
  external Dear ImGui tree, proving the shared-build path used by `imslug-rs`.
* A dedicated no-parser job configures with `-DIMSLUG_TTF_PARSER=OFF`, runs the
  packed suites + goldens and the example entirely from the committed asset
  (proving the "no font parser in the app" deployment).
* The Windows runner image has no Vulkan SDK, so there the C example compiles
  without the Vulkan path; the Vulkan C declarations are compile-gated on
  Linux (lavapipe job) and locally.
