# Integrating imslug into an application

This is the drop-in guide: what imslug needs, how to add it to a CMake project,
the exact initialization and per-frame order, how fonts and the fallback path
behave, and how to diagnose the usual problems.

imslug is a **Dear ImGui extension, not a fork**: it hooks ImGui's font system
(`ImFontLoader`) and rewrites the draw data after `ImGui::Render()` so that
fonts registered through `ImSlug::AddFont*` render with the
[Slug algorithm](https://jcgt.org/published/0006/02/02/) instead of atlas
bitmaps. Every other font, shape, texture and draw command keeps going through
ImGui's stock path.

If you just want to see it run, build the example app instead
(`-DIMSLUG_BUILD_EXAMPLES=ON`, scene switcher keys 1–9, `N` for the node
editor, `P` for the heavy demo/perf scene, `M` — or the top-center renderer bar
— to swap Slug <-> ImGui's
dynamic font system; in atlas mode the Slug-only samples explain themselves
instead of drawing); this document is for putting imslug into your own project.
For the C API and Rust, see [`BINDINGS.md`](BINDINGS.md); for the design and the
measured numbers, see [`DESIGN.md`](DESIGN.md); common questions are answered in
[`FAQ.md`](FAQ.md).

## 1. Requirements

| Requirement | Notes |
|---|---|
| CMake ≥ 3.21 | imslug has no `install()` rules in v0.1; consume it with `FetchContent` or `add_subdirectory`. |
| C++17 compiler | MSVC 2022, GCC or Clang. The public headers are C++11-compatible and STL-free. |
| Dear ImGui ≥ 1.92.8 | `imslug.h` `#error`s on older versions. v1.92.9b is the pinned and tested release (`IMSLUG_IMGUI_TAG`). |
| Vulkan | Vulkan 1.2+ headers and loader for the backend module (the committed SPIR-V is 1.5). Without Vulkan the core still builds; the Vulkan module and examples are skipped. |
| GLFW | Desktop examples and OpenGL 3.2+ golden tests (fetched at a pinned tag, `IMSLUG_GLFW_TAG`). |
| stb_truetype | Vendored (`third_party/stb/`), compiled only when `IMSLUG_TTF_PARSER=ON` (default). |

## 2. Adding imslug to your build

imslug resolves Dear ImGui itself: an existing checkout via
`-DIMSLUG_IMGUI_DIR=<checkout>`, a `find_package(imgui)` target, or
`FetchContent` at `IMSLUG_IMGUI_TAG` (default `v1.92.9b`). If your application
also builds Dear ImGui, point both at the **same checkout and compile it once**
— two ImGui builds in one binary means duplicate symbols and incompatible
pointers.

### FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(imslug
    GIT_REPOSITORY <imslug-repo-url>
    GIT_TAG        v0.1.0)
FetchContent_MakeAvailable(imslug)

target_link_libraries(my_app PRIVATE imslug imslug_vulkan)
```

`imslug` is the core library (it links `imslug_imgui`, the ImGui core TU set,
as a public dependency, so the include directories come with it).
`imslug_vulkan` is the backend module and the ImGui adapter
(`ImSlug_ImplVulkan_*`); when Vulkan is not found it is an interface
placeholder. The stock `imgui_impl_vulkan.cpp` is compiled by imslug as
`imslug_imgui_vulkan_backend` when Vulkan is found; link it or compile the
backend yourself from the same ImGui checkout. The GLFW platform backend and
the demo window are built only with `IMSLUG_BUILD_EXAMPLES=ON`
(`imslug_imgui_backends`, `imslug_imgui_demo`).

### Build options

| Option | Default | Effect |
|---|---|---|
| `IMSLUG_BACKEND_VULKAN` | `ON` | Build the Vulkan backend module (needs Vulkan). |
| `IMSLUG_BUILD_TESTS` | `ON` | Build the test suite and register ctest targets. |
| `IMSLUG_BUILD_EXAMPLES` | `OFF` | Build the GLFW+Vulkan example (needs Vulkan and GLFW). |
| `IMSLUG_BUILD_C_EXAMPLE` | `ON` | Build the pure-C11 example (needs the TTF parser). |
| `IMSLUG_BUILD_TOOLS` | `ON` | Build the `imslug_gen` offline generator (needs the TTF parser). |
| `IMSLUG_TTF_PARSER` | `ON` | Runtime stb_truetype outline parser; `OFF` = packed `.imslug` assets only (§7). |
| `IMSLUG_IMGUI_DIR` / `IMSLUG_IMGUI_TAG` | empty / `v1.92.9b` | Use a local ImGui checkout / pick the fetched tag. |
| `IMSLUG_IMGUI_HEADERS_ONLY` | `OFF` | Compile against `IMSLUG_IMGUI_DIR` headers only; an external build (e.g. `dear-imgui-sys`) owns the Dear ImGui symbols. Requires `IMSLUG_IMGUI_DIR`. |
| `IMSLUG_VULKAN_IMGUI_BACKEND` | `ON` | Build the stock `imgui_impl_vulkan` adapter and `imslug_impl_vulkan_*`. `OFF` hides those declarations (`IMSLUG_NO_IMGUI_VULKAN_BACKEND`) and leaves the standalone `imslug_vulkan_*` core. |
| `IMSLUG_IMGUI_EXTRA_DEFINES` | empty | Semicolon-separated extra defines applied to imslug and the ImGui TUs (e.g. `IMGUI_DISABLE_OBSOLETE_FUNCTIONS=1`). `imslug-rs` forwards `DEP_DEAR_IMGUI_DEFINE_*` here. |
| `IMSLUG_GLFW_DIR` / `IMSLUG_GLFW_TAG` | empty / `3.4` | Same for GLFW (examples and OpenGL golden tests). |

A consumer that does not want imslug's tests or tools in its build can turn
them off before `FetchContent_MakeAvailable`:

```cmake
set(IMSLUG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(IMSLUG_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
```

### add_subdirectory

If imslug is vendored into your tree (or a sibling checkout):

```cmake
add_subdirectory(third_party/imslug)
target_link_libraries(my_app PRIVATE imslug imslug_vulkan)
```

`scripts/verify_fetchcontent.*` is the repository's own clean-project check: a
throwaway project consumes this repo via `FetchContent` (a git clone of the
current commit), builds the example plus a tiny consumer executable and runs
both. Use it as the reference for a working setup.

## 3. Initialization

The order is fixed and checked with asserts; the stock backend must come first
because imslug needs the renderer flags it publishes
(`ImGuiBackendFlags_RendererHasTextures`) and the reset-render-state callback
it installs.

```cpp
// once, in this order:
ImGui::CreateContext();                   // live context first
ImGui_ImplVulkan_Init(&init_info);        // stock backend, unchanged
ImSlug::Init();                           // imslug core (pools + registry)
ImSlug_ImplVulkan_Init(&init_info);       // imslug Vulkan module + ImGui adapter

ImFont* font = ImSlug::AddFontFromFileTTF("fonts/Inter.ttf", 18.0f);
ImGui::GetIO().FontDefault = font;        // or push it per window/font stack
```

* `ImSlug::Init(config)` takes an optional `ImSlug::Config` (see `imslug.h`);
  the defaults are what the example and the golden tests run with.
* `ImSlug_ImplVulkan_Init` mirrors `ImGui_ImplVulkan_InitInfo.PipelineInfoMain`
  (render pass/subpass or dynamic rendering, MSAA, pipeline cache). If you
  never hold an `ImGui_ImplVulkan_InitInfo` (custom renderer, C API), use the
  additive `ImSlug_ImplVulkan_InitFromVulkanInfo` with plain Vulkan objects.
* `ImSlug::Init` returns `false` when the context cannot support the pipeline;
  treat that as "render through the stock path" (imslug is designed to be
  optional, never mandatory).
* `ImSlug_ImplVulkan_Init` returns `false` when the device cannot sample the
  pool formats (`R16G16B16A16_SFLOAT`, `R16G16_UINT`) or the pool height
  exceeds `maxImageDimension2D`; in that case no Slug draws happen and all
  text stays on the atlas path.

### Shutdown

```cpp
ImSlug_ImplVulkan_Shutdown();   // unregisters + waits for the device
ImSlug::Shutdown();             // invalidates Slug font data (idempotent)
ImGui_ImplVulkan_Shutdown();
ImGui::DestroyContext();
```

## 4. Per frame

```cpp
ImGui::Render();
ImSlug_ImplVulkan_UploadPools(cmd);      // BEFORE the render pass; once per frame
// ... begin the render pass ...
ImSlug_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd, pipeline);
// ... end the render pass / submit ...
```

* `UploadPools` copies only the pool rows new glyphs touched (0–10 KB/frame in
  steady state) into a per-frame staging buffer and advances the internal
  frames-in-flight slot. It **must** be called outside a render pass (transfer
  commands) and exactly once per frame; calling it twice in the same frame
  asserts in debug.
* `RenderDrawData` replaces `ImGui_ImplVulkan_RenderDrawData` for the main
  viewport: it runs the pre-pass (rewriting Slug text runs into callback
  commands), then hands the draw data to the stock backend. Non-text geometry
  is untouched. The optional `pipeline` argument is the same main-pipeline
  override the stock backend takes.
* One instance per glyph (plus one per color layer) is written into a
  frames-in-flight ring sized by `Config::MaxInstancesPerFrame` (default
  16384). A frame that overflows never fails silently: the first drop at a
  given capacity prints a one-time stderr warning (demand vs capacity plus the
  knob that changes it), only the runs that do not fit are dropped (counted in
  `Statistics::DroppedRuns`), and with the default capacity the ring grows for
  the next frame (doubling, at least to the observed demand, capped at 8x the
  default) so the text comes back. A nonzero `Config::MaxInstancesPerFrame` is a
  fixed hard cap: nothing grows and the warning asks you to raise it.

A renderer that does not use the stock ImGui Vulkan backend drives the same
sequence through the standalone core: `imslug_vulkan_upload_pools(cmd, pools,
frame_index)` instead of `ImSlug_ImplVulkan_UploadPools`, the pre-pass as
usual, then its own command walk that calls `imslug_draw_callback` for every
callback command (the reset-render-state command has no payload). See
[`BINDINGS.md`](BINDINGS.md#minimal-c-integration) and the `imslug-rs`
crate for a worked example.

## 5. Registering fonts

`ImSlug::AddFontFromFileTTF` / `AddFontFromMemoryTTF` mirror
`ImFontAtlas::AddFontFrom*`. The returned `ImFont` is a normal ImGui font with
identical layout metrics, but its glyphs are **rect-less**: nothing is
rasterized or packed into the atlas, and their UVs are imslug's stable glyph
handles. Do not sample the atlas texture for them.

* `sizePixels` is the bake size. Glyph geometry is size-independent, so one
  registered font serves every size and DPI; adding the same font at several
  sizes is a layout choice, not a data cost.
* `glyphRanges` works like stock (missing codepoints return `false` and ImGui's
  fallback glyph applies).
* `ImFontConfig` overrides that would change the baked metrics
  (`OversampleH/V`, `PixelSnapH`, `RasterizerDensity`, `GlyphOffset`,
  `ExtraSizeScale`, `GlyphMinAdvanceX`) are ignored with an assert: Slug glyphs
  are rendered analytically, so the knobs have no meaning. `MergeMode` is not
  supported yet (assert; the source is added as a regular source).
* Fonts not registered with imslug — including the built-in default font and
  fonts added through `io.Fonts->AddFont*` directly — keep rendering through
  ImGui's texture pipeline, in the same frame, in the same draw lists. Mixed
  Slug/atlas fonts are covered by the test suite.

## 6. DPI, sizes and runtime scale

Nothing special is required. Because the outline/band data lives in em space,
`style.FontScaleDpi` changes, window DPI changes, runtime font-size changes and
arbitrary zoom all work without re-baking anything; the fragment shader
resolves coverage per pixel. The example's scene 5 exercises a runtime
`FontScaleDpi` slider. Practical note: like ImGui's own stb loader, Slug is
unhinted, so prefer ≥ 13–16 px body sizes (see `DESIGN.md` §7 and `FAQ.md`).

## 7. Color fonts

COLR v0/v1 color glyphs render automatically: one Slug instance per layer with
per-fragment paint evaluation (solid, linear/radial/sweep gradients, ClipBoxes,
the exact composite subset). `Config::EnableColorFonts = false` disables the
path (color glyphs then draw their monochrome `glyf` outline, which is empty
for most emoji fonts). Non-BMP codepoints (most emoji, e.g. the snail U+1F40C)
require `IMGUI_USE_WCHAR32` in the whole build — a 16-bit `ImWchar` cannot
address them. imslug's CMake does this by default (`IMSLUG_WCHAR32=ON`) and
propagates the define to everything that links the Dear ImGui target, imslug or
its backends; `-DIMSLUG_WCHAR32=OFF` builds a 16-bit configuration instead (for
an app that must match the 16-bit default). The documented paint fallbacks are
in `DESIGN.md` §9.

## 8. Offline assets (no runtime parser)

The same `AddFont*` entry points accept pre-baked `.imslug` assets; the kind is
detected by content, not by extension:

```sh
imslug_gen font fonts/Inter.ttf --size-range 8:72 --chars 0x20-0x7E -o inter.imslug
```

```cpp
ImFont* font = ImSlug::AddFontFromFileTTF("inter.imslug", 18.0f);  // same call
```

Build with `-DIMSLUG_TTF_PARSER=OFF` to ship **without any TrueType parser**:
only packed assets load, TTF sources fail cleanly with a warning, and the
example defaults to the committed test asset. `imslug_gen info` validates and
inspects an asset; `--emit-header` embeds one in a C build. The container v1 is
deterministic and fully validated on load ([`PACKED_FORMAT.md`](PACKED_FORMAT.md));
v1 assets are monochrome only. The runtime path and the packed path produce
bitwise-identical glyph data (round-trip tested), so the choice is purely a
deployment trade-off.

## 9. Multi-viewport

v0.1 is tested with a single viewport. In a multi-viewport setup the Slug
pipeline mirrors the **main** render pass from `PipelineInfoMain`, while a
secondary viewport created by the `ImGui_ImplVulkanH_*` helpers owns its own
render pass, and the callback-time render state does not expose the active
viewport's pass. Secondary viewports whose pass is incompatible with the main
pipeline therefore cannot work; passes that happen to be compatible (same
formats/samples) follow Vulkan's pipeline-compatibility rules but are outside
the tested matrix. A correct path needs an explicit per-viewport render-pass
API (the Vulkan core already creates pipelines lazily per render pass) — planned
after v0.1, see `DESIGN.md` §8.

## 10. Diagnostics

* `ImSlug::GetStatistics(&stats)` — live glyph slabs, batches/instances of the
  last pre-pass, dropped runs, bounds mismatches, color layers.
* `Config::DebugDrawBounds = true` — validates every reconstructed instance
  against the drawn quad (debug assert + `Statistics::BoundsMismatches`); also
  seeds the glyph-bounds debug overlay.
* `ImSlug_ImplVulkan_SetDebugOverlay(flags)` — glyph bounds / band grid /
  reference-walk heat views on top of normal text (see `DESIGN.md` §6).
* Run with the Vulkan validation layers; the golden tests and the example run
  with them on by default (`IMSLUG_VALIDATION=0` disables).
* `ImSlug::GetVersion()` / `IMSLUG_VERSION` — version string.

## 11. Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| Text renders as atlas bitmaps for a registered font | The pre-pass refused to rewrite: the backend must set `ImGuiBackendFlags_RendererHasTextures` and publish `PlatformIO::DrawCallback_ResetRenderState` (both come from the stock `imgui_impl_vulkan` init). One-time stderr warning + debug assert. |
| Nothing renders for a Slug font | `ImSlug::Init` / `ImSlug_ImplVulkan_Init` returned false (check the return values), or `UploadPools` never ran (release: stale/empty pools; debug assert). |
| Text disappears in frames with a huge number of glyphs | Instance-ring exhaustion — never silent: a one-time stderr warning reports the demand vs the capacity. With the default capacity the ring grows for the next frame (doubling, capped at 8x the default), so the text returns; a fixed `Config::MaxInstancesPerFrame` is a hard cap, so raise it (or leave 0). Ongoing drops show in `Statistics::DroppedRuns`. |
| Validation errors about pipelines / render passes | `ImSlug_ImplVulkan_Init` must describe the render pass (or dynamic-rendering formats) the draws actually run in. |
| `imslug.h` fails to compile with an `#error` about Dear ImGui | ImGui < 1.92.8 or `imgui.h` not included first; see §1. |
| Glyphs are squeezed or jump at clip edges | Fine-clip reconstruction disabled? The default (`EnableFineClipReconstruction = true`) reconstructs true placement; the fallback compresses into the drawn quad by design. |
| OTF/CFF font stays on the atlas path | Not parsed in v0.1 (TTF `glyf` only); see `FAQ.md`. |
| Non-BMP emoji missing | Build the whole app with `IMGUI_USE_WCHAR32`; 16-bit `ImWchar` cannot address them. imslug's CMake defines it by default (`IMSLUG_WCHAR32=ON`); check that a caller-provided `imgui` target matches (configure-time AUTHOR_WARNING). |
| Color glyphs render as empty boxes | The font's emoji glyphs have no `glyf` outline and the color path was disabled or the paint graph was unsupported; check `Config::EnableColorFonts` and `DESIGN.md` §9. |
| Duplicate ImGui symbols at link time | imslug and your app compiled Dear ImGui twice; share one checkout/one TU set. |
| Crash in a packed-asset build with a TTF path | `IMSLUG_TTF_PARSER=OFF` accepts only `.imslug` assets; bake with `imslug_gen` or enable the parser. |

## 12. Known limitations

See `DESIGN.md` §8 for the full list (GPU cost profile, multi-viewport,
OTF/CFF, packed color fonts, non-BMP, hinting policy) and `FAQ.md` for the
common questions.

## 13. WebGPU backend (browser)

`backends/imslug_impl_webgpu.*` mirrors the Vulkan module for Emscripten +
`--use-port=emdawnwebgpu` builds (CMake option `IMSLUG_BACKEND_WEBGPU`, default
ON under Emscripten). The flow is the same shape:

```cpp
// once, in this order:
ImGui::CreateContext();
ImGui_ImplWGPU_Init(&init_info);     // stock imgui_impl_wgpu backend
ImSlug::Init();
ImSlug_ImplWGPU_Init(&init_info);    // imslug WebGPU module + ImGui adapter

ImFont* font = ImSlug::AddFontFromFileTTF("fonts/Inter.ttf", 18.0f);

// per frame:
ImGui::Render();
ImSlug_ImplWGPU_UploadPools();       // before the render pass; once per frame
// ... begin the render pass ...
ImSlug_ImplWGPU_RenderDrawData(ImGui::GetDrawData(), pass);
```

* The differences from the Vulkan module are API-forced and documented in
  `backends/imslug_impl_webgpu.h`: WebGPU has no push constants, so each Slug
  batch carries an 80-byte uniform record in a dynamic-offset ring (stride
  aligned to `minUniformBufferOffsetAlignment`); growth never waits on the
  device; the CPU instance ring uploads with one `queue.writeBuffer` per frame
  (`ImSlugWGPUUploadInstances`, called by the adapter after the pre-pass).
* WebGPU has no runtime error-callback setters: install
  `uncapturedErrorCallbackInfo` / `deviceLostCallbackInfo` on your
  `WGPUDeviceDescriptor` (the example shell does). The module brackets its own
  creation work in validation error scopes and reports the first failure once.
* The Slug pipeline must match the stock backend (render target format, depth
  format, sample count) because Slug draws share ImGui's render pass.
* Browser builds: `scripts/build_web.*` (site in `build-web/site/`, optional
  embedded CJK/color-emoji subsets), `scripts/web_smoke.*` (headless-Chrome
  smoke) and the `imslug-webgpu-backend` skill hold the Emscripten flags, the
  page hooks and the known pitfalls.

## 14. OpenGL 3.2+ / OpenGL ES 3.0+ backend

`backends/imslug_impl_opengl3.*` mirrors the Vulkan and WebGPU modules for
desktop OpenGL 3.2+ Core/Compatibility, macOS (GL 3.2 Core), and OpenGL ES 3.0+
(CMake option `IMSLUG_BACKEND_OPENGL3`, default ON for non-Emscripten builds).
The pure C11 mirror is `backends/imslug_c_opengl3.cpp` with declarations in
`imslug_c.h` when `IMSLUG_C_OPENGL3` is defined.

### C++ Integration

```cpp
// Once at startup (in this order):
ImGui::CreateContext();
ImGui_ImplOpenGL3_Init(glsl_version);    // stock imgui_impl_opengl3 backend
ImSlug::Init();                          // imslug core
ImSlug_ImplOpenGL3_Init(glsl_version);   // imslug OpenGL module + ImGui adapter

ImFont* font = ImSlug::AddFontFromFileTTF("fonts/Inter.ttf", 18.0f);
io.FontDefault = font;

// Per frame:
ImGui_ImplOpenGL3_NewFrame();
ImGui_ImplGlfw_NewFrame();
ImGui::NewFrame();
// ... build UI ...
ImGui::Render();

ImSlug_ImplOpenGL3_UploadPools();        // upload dirty glyph-pool rows
// Render Slug text draw commands (records into active framebuffer):
ImSlug_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
// Render remaining stock ImGui geometries:
ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
```

### Pure C11 Integration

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

### Key Technical Notes

* **Self-Contained Dynamic Loader:** `imslug_impl_opengl3` resolves all required
  OpenGL 3.2+ entry points dynamically without linking or exposing external
  loader headers (like `glad`, `glew`, etc.). If using GLFW, entry points are
  resolved via `glfwGetProcAddress`. Callers can also supply a custom resolver
  via `ImSlugOpenGL3InitInfo::GetProcAddress`.
* **GLSL Version Compatibility:** Shaders support `#version 150` (macOS GL 3.2
  Core), `#version 330 core` (Desktop GL 3.3+), and `#version 300 es` (OpenGL ES
  3.0). Vertex attributes are bound prior to linking via `glBindAttribLocation`,
  and fragment outputs via `glBindFragDataLocation`. Passing `nullptr` or
  `"#version 130"`/`"#version 150"` on a context reporting version $\ge 3.3$
  automatically upgrades to `#version 330 core`.
* **2D Integer Paint Texture for COLR Gradients:** Rather than requiring Shader
  Storage Buffer Objects (`GL_ARB_shader_storage_buffer_object`, which requires
  GL 4.3 / GLES 3.1 and is absent on macOS and standard GLES 3.0), COLR v1 gradient
  records are stored in a 22-texel-wide `GL_RGBA32UI` 2D texture
  (`paintTexture` on texture unit 2), sampled via `texelFetch`.
* **State Management:** The backend saves and restores all modified OpenGL
  state (active program, texture units 0/1/2, VAO, VBO, blend func/equation,
  cull face, depth test, and scissor test). Blend mode uses straight-alpha
  `glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`.

## 15. Rust (`imslug-rs`) — `dear-imgui-rs` + `dear-imgui-ash`

The sibling crate (`../imslug-rs`) is the supported Rust integration. Pin
`dear-imgui-rs` / `dear-imgui-sys` / `dear-imgui-ash` at `0.23.0` (Dear ImGui
`v1.93.1 WIP`). The crate builds imslug with
`IMSLUG_IMGUI_HEADERS_ONLY=ON` against `dear-imgui-sys`'s headers and forwards
its `DEP_DEAR_IMGUI_DEFINE_*` values, so only `dear-imgui-sys` compiles Dear
ImGui. The adapter selects the 1.92 or 1.93 `ImFontLoader` shape from
`IMGUI_VERSION_NUM`, so the standalone v1.92.9b build keeps working.

```rust
use dear_imgui_rs::Context;
use imslug::dear_imgui_ash::{add_font_from_file_ttf, SlugAshBridge};
use imslug::vulkan::VulkanInitInfo;

let mut ctx = Context::create();
let mut renderer = /* AshRenderer, created with &mut ctx */;
assert!(imslug::init(imslug::config_default()));
let mut bridge = SlugAshBridge::new(&VulkanInitInfo { /* ... */ })?;
let font = add_font_from_file_ttf(&ctx, "fonts/Inter.ttf", 18.0).expect("font");

// per frame:
let pending = ctx.begin_frame().render(renderer.renderer_consumer()?);
let (frame, retired, prepared) = bridge.prepare_and_upload(cmd, pending, &mut renderer)?;
// ... begin the render pass ...
bridge.cmd_draw(cmd, &mut renderer, frame, prepared)?;
// ... end the render pass, submit, wait; then:
if let Some(batch) = retired {
    renderer.wait_for_texture_retirements(batch)?;
}
```

`prepare_and_upload` runs `AshRenderer::prepare_frame`, uploads the dirty pool
rows and runs the imslug pre-pass; `cmd_draw` wraps `AshRenderer::cmd_draw` in
the `RenderIO` scope. `dear-imgui-ash` already executes the callback and
reset-render-state commands and binds a dynamic viewport matching
`DisplaySize * FramebufferScale`, so the Slug draws land in the right place at
any DPI.

For renderers that own their text layout, `imslug-rs` exposes the non-ImGui
core API as `imslug::text` (no `Context` or `ImDrawData`):

```rust
use imslug::text;

assert!(text::init(text::config_default()));
let mut font = text::Font::from_file_ttf("fonts/Inter.ttf", 0).expect("font");
let metrics = font.metrics(18.0).expect("metrics");
let mut instances = [text::GlyphInstance::default(); 16];
let count = font.build_instances('A' as u32, pen_x, pen_y, 18.0, [1.0; 4], &mut instances);
// Reserve `count` records through imslug_vulkan_reserve_instances (or the
// OpenGL equivalent), copy them, then draw with the standalone backend.
```

`text::init` is idempotent and shares one core state with `imslug::init`, so an
engine can use both paths without reinitializing; a repeated `imslug::init`
keeps its historical reinitialize behavior. Core fonts are standalone
(`Font::drop` destroys them) and are not owned by the ImGui atlas.

Tests (headless; lavapipe in CI):

```sh
cd ../imslug-rs
cargo test --features dear-imgui-ash
cargo test --test text_core             # non-ImGui core text, no GPU
IMSLUG_REQUIRE_VULKAN=1 cargo test --features dear-imgui-ash --test vulkan_render
```

The parity suite compares Slug vs stock atlas with the same budgets as
`tests/golden/test_imgui_golden_vulkan.cpp` (1 px ink mask, mean/edge/structural
limits) for both Vulkan paths at 1x/2x/3x. Limits: one RenderIO per process, the
bridge is synchronous and single-threaded, and multi-viewport secondary
viewports remain deferred (§9).

