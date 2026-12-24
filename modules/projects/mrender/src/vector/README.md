# mrender.vector

2D vector rendering (module `mrender.vector`, D-57), a rendering feature of [mrender](../..) (D-81) — its GPU passes are recorded through the render graph: the display list of contract ⑤ (paths, paints, gradients, strokes, clips, transforms, layers with blend modes and effect parameters, track mattes, glyph runs, images, external textures, node markers), resources by reference (an image store; glyphs from the text engine through `GlyphSource`), and backends. The CPU backend renders through openmui.raster, byte-for-byte the same on every platform, records pixel provenance, and reports what a CPU cannot draw (effects, external textures — spec R-3). Knows nothing of nodes or views.

Path views, command verbs and fill rules are the shared `mlibs.geom` types.
CPU/GPU paths reach rasterization without allocating or copying a second command
array; validation uses the same geometry contract as Hanim's path capture.
Renderer-specific recording, arena ownership and drawing remain here.

**Content-sized image scopes.** The optional final `push_layer` argument
`LayerBoundsMode::content` unions actual source commands with the declared
rectangle/shapes. `LayerBoundsMap` measures transforms, clips, actual glyph masks
and nested output reach once in device coordinates; CPU, GPU and damage share
this implementation. Clipping outside a scope applies when composing its result,
while clips inside it constrain captured content. Reuse the map between calls,
check `measure` before reading entries, and use `at(push_command)` for checked
lookup. Unbalanced/nonfinite input does not publish a valid lookup. Existing
declared-mode hashes and recording remain compatible; new mode survives copies
and morph snapshots. Trace spans use `render.effects`.

The explicit `CpuOptions::effect_scale` is a finite positive output scale for
filter parameters, separate from geometric transforms. Offscreen recursion
preserves it; node scale must not multiply the output DPI again. When omitted,
the initial transform's scale retains the existing public behavior. Content
measurement is not a GPU throughput claim or a replacement for raster timing.

`EffectInfo::preserves_hit_geometry` lets an optional interactive consumer require
a provider to preserve source control identity/location. It defaults to unknown
(`false`); blur, tone and pixelate declare it. This is independent of renderer
availability and does not restrict standalone rendering. Spatial deformation
needs a separate input-mapping contract. Registry changes must occur at quiescent
boundaries. Blur radius zero and tone amount zero now declare exact filter
identity, retaining the ordinary layer's opacity/blending semantics.

**Prepared geometry and materials.** `DisplayList::record_path` writes geometry
directly into the caller's arena; its checked recording can feed a fill and
stroke without copying the path. A cleared, moved or foreign list invalidates
the recording token. `PreparedPaintMix` owns and deduplicates flat leaf paints,
samples into caller storage and records an owned brush in a display list.
The default limit is 16 distinct leaves; overflow is an explicit preparation
error. CPU and GPU mix premultiplied material fields before applying the
current geometry's coverage and clip once. Existing gradient, image and
normal-lighting code is shared. These graphics contracts have no UI dependency;
see the path-recording and paint-mix CTS for lifetime, retarget and readback
checks. Image-store resources retain their existing caller-owned lifetime.

Display-list hashes encode numeric fields in little-endian order through
`openmui.hash`. Command indices, path lengths and material-mix counts use
fixed 64-bit values, so native 64-bit and Wasm32 consumers share the same
content hash. Existing native pins are retained.

**Incremental frames** (`:damage`, D-62). A `DamageTracker` compares a display list with the previous one, segment by segment (the node markers; a segment's hash covers its own commands and its children's order, its bounds are in device space) and returns the bands of rows that can differ. The CPU backend draws only those rows over the previous frame (`CpuOptions::rows`), skipping commands that cannot reach them, and the result is the full render byte-for-byte — `tests/damage_test.cpp` holds it to that for every kind of change (colours, moves with shadows, rotations under rounded clips, clips, layer opacity, z-order, nodes appearing and going, strokes), and the headless host's tests for real frames. On the 1000-node dashboard of M1 ⑤ at 1080p a one-label frame goes from 28 ms to under 2 ms (`tests/bench`). With a `Parallel` (`CpuOptions::parallel`, the host's task pool) the bands are cut into tasks drawn at the same time — each by its own pooled canvas, glyph masks resolved first on the calling thread — and the bytes are still the serial render's: every band is exact — also under contention, several renderers on several threads each drawing in bands at once, effect layers and pictures included (`tests/effects_test.cpp`). `CpuOptions::measure` fills `RenderReport::kinds`: count and time per kind of command (`command_kind_name`), which is where a frame's raster time goes (the `ui/raster/full-1080p` benchmark reports it).


**Lit pictures** (`Material`). A textured mesh — a painted picture cut into parts and skinned on bones — or any image-painted fill can be shaded by the light of the scene it is in: `draw_mesh(image, positions, uvs, indices, sampling, opacity, seam, &material)` (the old signature is the same call without a material, and draws byte for byte as before). A material is a tangent-space normal map aligned with the picture (`openmui.image`'s `normal_map`: a rounded bevel of the silhouette so parts read as volumes, plus painted folds from the luminance; R = x right, G = y down, B = out of the picture) and a stylised light:

```cpp
render::Material skin{.normal = normals, .light = {-1, -1}, .light_z = 0.8f,      // toward the light, screen space, y down
                      .shadow = Color::hex(0x5b4a8a), .shadow_strength = 0.55f,  // multiplied in where unlit
                      .bands = 3, .softness = 0.06f,                             // cel bands, their edges' width in lambert
                      .rim = Color{1, 0.95f, 0.85f, 1}, .rim_strength = 0.9f, .rim_width = 0.45f};
dl.draw_mesh(arm, at, uv, tri, render::Sampling::linear, 1, 0.5f, &skin);
```

The normal map is sampled with the colour's uvs and the same filter; its xy is turned by the orthogonal part of whatever maps the picture to the device — each triangle's own affine and the list's transforms, rotation and mirror (a mirrored part flips the normal's x; a scale or shear is not applied to normals) — so a turned or flipped part is lit by the light, not by its picture. The light is a direction in device space, the same for every part of a figure: lambert n·l is cut into `bands` levels (0 or 1: smooth), each step a linear ramp `softness` wide; the colour is multiplied toward `shadow` by (1 − level) · `shadow_strength`; where n·z is below `rim_width` (an edge's grazing normals) and the normal faces the light in the screen's plane, `rim` (by its alpha and `rim_strength`, the edge as soft as a band's) is added. Premultiplied alpha is kept: the alpha never changes and no channel passes it. A material is copied into the list's arena once per mesh (its triangles share it) and hashed with the paint — a lit list hashes apart from the unlit one; a missing normal map draws unlit and is counted in `missing_images`. `Paint::Kind::image_mask` (and `draw_mesh_mask`) draws a picture's alpha in one colour — a black ink stroke as a rim of light, a silhouette — lit too with a material. The arithmetic (`raster::Shader::lit`, IEEE single precision without contraction) is the CPU reference's, pinned for GCC and LLVM; the GPU draws lit images with a second fragment entry of `ui.slang` (`ui_lit_fs`: the normal map in sampler 4, the material's constants as the CPU computes them — `raster::material_setup` — in a uniform buffer, each instance's rotation in `pgeo`), switching pipelines only where a run of lit draws begins or ends, and gives the CPU's bytes on lavapipe (`../cts/tests/vector_gpu_test.cpp`, the `lit meshes` scene: 0 levels). A lit pixel costs about the price of a second bilinear sample, a square root and two divisions; unlit fills take the same path as before.

**A 2D mesh bent by weights (MR2).** `draw_mesh` is the 2D textured-mesh command: triangles of `indices` over `positions` (where each vertex is drawn) and `uvs` (where it is in the picture, in pixels), each triangle the picture mapped onto it, grown by `seam` pixels about its middle so that neighbours overlap and no crack shows. The weights stay the caller's (hanim.skeleton's `flat::drawn` gives positions bent by weighted bones; `mrender.sprite` makes cells): the command takes the places they came to. **Held** (`tests/vector/mesh2d_test.cpp`, `../cts` scene `weighted mesh, three poses`): a strip of 7 × 10 vertices bent at its elbow by six turns from −0.9 to 2.1 radians leaves no crack — of 2,552 to 3,456 pixels wholly inside its outline every one is wholly drawn; the object-id buffer names the mesh's node (`begin_node`/`end_node`) on every pixel it drew and nothing elsewhere (so `frame.at` answers the mesh: node 7 on 3,630 pixels, node 9 on 3,665 of two meshes); the same list is the same bytes twice; and on the GPU the three poses' 324 small triangles are the CPU's bytes on the RTX 4080 and on lavapipe (max difference 0).


**GPU backend** (`:gpu`, D-33). `GpuRenderer::create(device)` builds its pipelines on an `omui.rhi` device (any backend that takes one of `gpu_shader_formats()`); `render(list, target, resources, options)` draws the list into an `rgba8_unorm` colour target and returns the same `RenderReport`. Slang shaders (`shaders/`, `effects/`), compiled at build time by `openmui.shader.rules` into every format the target's backends take, draw every primitive as an instanced quad, cut into batches only where a texture changes.

The GPU works in the CPU's bytes: coverage as raster makes it (rectangles in 1/256 pixel, the rasteriser's masks for paths, strokes, glyphs, box shadows and clips, placed in an atlas), colours premultiplied to 8 bits, gradients read from raster's own 256-entry tables, between the same two entries by the same weight in 1/65536 (and the entry on its side of a hard stop's edge, from the row under the table's), images sampled with the same integer weights, every product a rounded `mul255`; source-over is left to the blending unit, which on an exact one gives the CPU's bytes — `../cts/tests/vector_gpu_test.cpp` measures 0 levels of difference on lavapipe for rectangles, gradients, strokes, shadows, clips, layers, images, glyphs and every effect, and holds each scene to a stated tolerance. Rounded rectangles are the exception, and the GPU is the exact one there: it covers a pixel by the true circle's area, where the CPU's chords (1/32 pixel) are within 8 levels. A rounded rectangle's stroke is drawn on both as the area between two rounded rectangles (`stroke_ring`: the outer edge, each radius grown by half the width, and the inner, each shrunk by as much): the CPU fills the two even-odd, the GPU subtracts their exact areas (`KIND_RRING`) — neither strokes a curve, whose inner offset over-covers. A layer under a blend mode is composited by `shaders/blend.slang` over a copy of the target beneath it, with the CPU's arithmetic. On Metal the MSL asks for IEEE arithmetic without contraction (`openmui.shader`), as SPIR-V has it.

**From frame to frame** the GPU keeps what it made. A coverage mask (a glyph, a path, a stroke, a shadow) is kept in the atlas under a 64-bit key of everything that made it — the geometry, the transform, the clip it was rasterised within; a glyph by its font, size and subpixel offset, the offset as the phase its source keeps a mask for (`GlyphSource::mask_phases`, `phase_of`: mrender.text's cache tells four a pixel on each axis apart, so a view scrolled by a fraction of a pixel finds every glyph's mask where it was — before, a key of the exact fraction made and sent a long page's ~4,700 glyph masks again every scrolled frame, `render.vector.glyph-phases`) — so a frame rasterises and uploads only the masks the last frames did not have: an interface that did not move sends its instances and nothing else (`RenderReport::masks_made`, `masks_reused`). The atlas grows to 2048 rows freely; past that it is first emptied of what earlier frames left and the frame encoded again (`atlas_emptied`), and grows on only for what one frame draws. Rounded and path clips' masks are kept by key too; an ImageStore image is uploaded once, in one command, its pixels borrowed rather than copied (the store holds them through `render()`), and a texture the store let go is reused for the next image of its size. In the first benchmark report (`docs/en/benchmarks/`) S2's interfaces take 0.2–0.6 ms a frame and S1's zoom sweep a p99 of 5.7 ms on an RTX 4080.

**Text in motion** (`GpuOptions::glyph_masks`). A glyph's mask is the rasteriser's at one size and one place in the pixel: under a scale that changes every frame — a canvas zoomed, a title animated — every glyph on screen would be rasterised and uploaded again every frame. With the frame's masks limited (a host's window gives `glyph_masks_a_live_frame`), a glyph whose mask the atlas has not got is covered on the device from its outline instead: its contours flattened once a level of size (as finely as the CPU flattens at the level's largest: 1/32 pixel), kept in a texture of floats, and each pixel's coverage the exact area of the pixel inside them (`edge_area`, `glyph_coverage` in `shaders/lib/vector_paint.slang`) under the glyph's own transform — the same data at every size, place and rotation, so a frame at a new scale rasterises and uploads nothing. A window's frames give 0 (`glyph_masks_a_live_frame`): the outlines at rest too, each glyph where it is to the fraction of a pixel and not at the cache's quarter, and nothing swapped for another picture when a zoom ends — it neither stalls nor jumps (D-188). A number between lets a mask be made for what was asked for at the same size and place two frames running, so many a frame. Unlimited (the default, what a picture read back uses) every glyph is its mask, as before. The same serves a rounded rectangle with smoothed corners and its stroke (which have no closed form and were masks): the outline under the list's transform, a stroke as its outer contour and its inner wound the other way, and the pixels well inside — or inside a ring — answered without reading the outline. What an outlined frame differs by: the reference flattens a curve to chords within 1/32 pixel at the size drawn and so loses a little of a curved edge's pixels, where the outlines are flattened at their level's largest size, finer; the area's magnitude stands for the non-zero rule (the same where contours do not overlap); a glyph is placed where it is and not at the cache's quarter pixel — 5 levels at the most, on curved edges, in the render CTS (`render.vector.glyphs-outlined`: discs, a ring with its hole, a bowl of a cubic and a quadratic, plain and rotated, a smoothed rectangle and a stroked one, at six sizes). A path filled by the non-zero rule is drawn so too while it moves or changes, and takes its mask once it has stayed two frames (16 a frame; where its contours cross, the area by magnitude is not the rule's, so at rest it is the reference's); one whose points times its box's pixels pass three million stays a mask until outlines are read by bands of rows. A box shadow is evaluated at the pixel while it moves or changes (`shadow_coverage`), a mask at rest like a path: the reference blurs its rasterised shape by three box passes a direction, which is the shape's pixel coverage summed under the passes' taps — each row of the shape a span whose blurred ends are a table of the taps' sums read at the pixel (a table a blur width, kept with the outlines), the rows weighed by the taps down the column, a row through a corner taken in four parts; shown outside its box by the box's exact area (its outline's where its corners are smoothed or stretched). Within 2 levels of the reference's passes where no curved edge of a box is near; up to 7 where one is, the reference's chords showing through the shadow's colour. Outset shadows under a transform that keeps the box upright (stretched or not); inset and rotated ones are masks. Even-odd fills and strokes are masks still. Colour glyphs and glyphs past 512 pixels an em stay masks. `RenderReport::glyphs_outlined` counts them. **Rounded clips** go the same way while the masks are limited: a clip by a rounded rectangle (smoothed or not, under any transform) is a record of the frame's in the outline store's first rows — its transform, its outline (the one a fill of that size has), the part of it that needs no outline read, the record of the clip it lies within — and every primitive drawn under it carries the record's number above its flags; the fragment shader multiplies the coverage down the records (four deep at the most). No mask of the surface's size is rasterised or sent, where a zoom made one a clip a frame (2 MB each at 1080p). A layer under a blend mode, whose pass reads no records, is given the clip rasterised as a mask; a clip by a path, a fifth rounded clip within four, and every clip of a frame whose masks are not limited (a readback) are masks as before (`RenderReport::clips_outlined`). **Kept runs.** `DisplayList::append(list, id, revision)` marks the appended commands as a run that is `id`'s content at `revision`. Where no glyph mask is made, the GPU renderer keeps such a run's glyphs of one colour on the device — instances of 64 bytes in the run's own buffer, a glyph in the space of the command that drew it, its outline a level finer than its scale asks — and a later frame sends only where that space lies and the clip: a zoom's frame costs by the runs in view, not by their glyphs. They are made again when the revision changes or the scale leaves half to twice the one they were made at; a gradient's text, colour glyphs and text inside a layer are encoded each frame as before (`RenderReport::glyphs_kept`, `glyphs_kept_made`). A renderer that keeps nothing — the CPU's — draws the run as any commands.

**Effects on the GPU** (D-68). An effect layer is drawn offscreen in a surface of its own — the layer plus the effect's reach, as the CPU prepares it — the effect runs on it, and the result is composited where the layer is. Each built-in has a GPU path held to its CPU reference: per-pixel effects are fragment shaders written against the effect template (`effects/lib/openmui_effect.slang`: the source, an auxiliary row texture, the parameters and values the CPU derives — trigonometry, sizes — so the arithmetic is the reference's; the 64-bit hash in pairs of 32-bit words), blur is box passes in integers, pixelate a compute pass with one invocation a block, particles one instance a cell. `EffectInfo::gpu` says how; an effect without a GPU path is drawn without it and counted in `effects_skipped`, as the CPU counts one without a CPU path. A program's own effects — a `*.effect.xdef.ts` and a Slang shader against the same template, no C++ — are [mrender.effect](../../modules/effect)'s, loaded and reloaded while the program runs; the template's text is carried in the program (`:effect_template`, generated by `omui-gen embed`). **External textures** (`OMUI_EXT_external_texture`): `GpuOptions::external` maps an `external_texture()` id to a texture the program made on the same device — a video frame it decoded, an engine's view, premultiplied — drawn over its rectangle as `draw_image` would draw the same pixels (bilinear, within a level of the CPU's image of them); an id it does not know is skipped and counted, as the CPU renderer counts every one. **Layers folded.** Effect layers of the frame's own surface whose content makes no pass of its own (shapes, glyphs and shadows of plain paints, under a pixel effect that reads no backdrop and the normal blend) do not take a surface each: they share one, a cell each. Their content is drawn in one pass, each effect runs on its own cell in one pass (the effect library reads within the cell — `cell_origin` — so an effect's shader is written as before), and their results are drawn into the parent as instances of one texture: three passes for a hundred layers where a surface each took three hundred. The bytes are those of a surface each (`GpuOptions::fold_layers = false` draws them so; `RenderReport::layers_folded`). **The frame's own glyph run.** Where no mask is made of a glyph (a host's frames), the glyphs no kept run holds are not a primitive each (192 bytes): they go as one run of the frame — 64 bytes a glyph in the device's space, sent once, drawn by the kept pipeline, the commands that follow one another under one clip in one draw. A page of 26 thousand glyphs the renderer has not seen is 2.4 MB and 2.2 ms a frame on an RTX 4080 where a primitive each was 5.7 MB and 8.8 ms (p99 3.2 against 30.6). The bytes are those of a primitive each (`GpuOptions::frame_glyphs = false` draws them so; `RenderReport::glyphs_framed`; CTS `render.vector.frame-glyphs`); a command of fewer than eight glyphs, a paint that is not one colour and a glyph inside a layer stay primitives.

**Backdrop effects and liquid glass** (`OMUI_EXT_backdrop_effect`, D-64). An effect that declares `EffectInfo::backdrop` reads what lies under its layer: the renderer captures it where the layer begins — the CPU renderer copies the target when its draw reaches the layer, the GPU renderer copies the parent target into the effect's aux texture — frosted by `backdrop_blur` with the same integer box blur on both (`box_blur`). A layer carries shapes (`EffectShape`, rounded rectangles in its space; a glass group's members), which the effect reads as signed distances (`shape_distance`, `smooth_min`; the template's `shapes_distance`). A frame with a backdrop effect is drawn by the CPU in one band, and a band that reaches such an effect takes all of its rows; the damage tracker marks a backdrop effect damaged whenever damage reaches it. The built-in `liquid_glass` is one: the backdrop bent at the bevel from the distance's gradient, split by colour, frosted, tinted darker over bright backdrops and lighter over dark ones, lit at the rim facing the light and along a fine inner edge, with the layer's content over it — its CPU reference and GPU path give the same bytes on lavapipe (`../cts/tests/vector_gpu_test.cpp`), and its CPU pixels are pinned for every platform (`tests/effects_test.cpp`).

**Effects at a slot** (terminal design §9 step ③). A renderer of pixels asks `effects()` for the registry; whoever only names effects — the view runtime, its styles and motions — asks `installed_effects()`, the registry installed at the slot `mrender.vector.effects` ([`mlibs.compose`](../../../../base/compose), a preview, `lower` in the manifest), or none. A program that draws pixels installs it at its root (`install_effects()`: omui::run with omui.sdk's feature `effects`, the pixel hosts where none is, a test of its own); a terminal does not, names no effect, and carries none of the built-ins — their shaders (247 KiB) and CPU references are not in it. Absent is unsupported: the view leaves a node's effect out and says so.

**The style packs' effects** (S2): `neon` (a glow outside the layer's shapes, a bright tube at their edge, a sweeping band of light), `crt` (barrel curvature, scanlines — one factor a row, the aux texture on the GPU —, an aperture grille, a vignette; black beyond the glass), `paper` (a warm tone, a seeded grain, darker edges), `wobble` (displaced by a smooth value noise and inked where the alpha changes: a hand-drawn line; a new seed, a new drawing) and `metaball` (the layer's shapes merged by `smooth_min`, the bridges filled). Each has a CPU reference and a GPU path in the same operations: on lavapipe they give the same bytes within a level (metaball within the rounded rectangles' allowance, its content being two), and their CPU pixels are pinned.

**`tone`**: the layer in one colour — each pixel's brightness (Rec. 709 luma) kept, its hue the tint's, mixed by `amount` (a fighting game's world gone grey while time stands still, a memory, a page not in use, whatever is drawn in it: shapes and pictures alike). Its CPU reference and GPU path give the same bytes on lavapipe, and its CPU pixels are pinned.


**Pixel grid and strength.** `pixelate` retains its original `size` parameter
and adds `amount` (default 1, range 0–1), `device_pixels` (default 0; values
at least 0.5 select device units), and `origin_x`/`origin_y` (default 0).
Size and origin offsets use the selected unit; the origin is relative to
the layer's corner, with the grid aligned to output axes. Exactly zero amount
is an identity even at fractional/high DPI; size 1 in logical units is not.
CPU and GPU average premultiplied bytes, then mix source and average with
the same 1/255 strength. The original full-strength defaults retain the
pinned pixels for fully captured layers.

`EffectInfo::identity` lets a plugin declare an exact no-op without backend
name checks. The renderer keeps the ordinary layer's opacity/blend and child
effects. `EffectInfo::input_radius` separately declares the device-pixel
neighbourhood needed when cropping input to a viewport. Pixelate retains a
full cell around visible pixels, so independently cropped regions match the
full render. This does not enlarge the layer's capture or output footprint;
`reach`/`output_reach` keep those responsibilities. Both backends consume
the same metadata. New callbacks are optional for existing plugins.

The public `hanim.effect` pixelate recipe and UI named effect channels consume
these parameters; neither owns another pixelation algorithm. CPU tests cover
strength/alpha, unit conversion, phase, exact identity, nested effects and
viewport cropping; desktop CTS exercises actual offscreen GPU readback.

**Test platforms.** The renderer and its portable CPU suites declare Linux,
macOS, Windows and Emscripten. Actual SDL GPU cases live in the desktop-only
[render CTS](../../modules/cts): graph passes, vector CPU/GPU comparisons, material mixes
and effect output bounds. Native workspace CI still runs all of them with the
existing required-device policy. Web CI runs every serial CPU case and image
pin here; only thread-only cases are selected by `omui::testing::threads`.
No rendering algorithm, shader or pinned image hash changes in this split.

## Track mattes

![The four modes, left to right: alpha, alpha inverted, luminance, luminance inverted; a soft disc and three bars as the matte, a diagonal gradient as the content](../../media/matte.png)

`push_matte(mode)`, the matte's drawing, `matte_content()`, the content's, `pop_matte()`: the content drawn through the matte, as After Effects' track mattes and Lottie's `tt` are, and CSS's `mask-mode`. Each matte pixel gives a coverage — its alpha, or its luminance (0.2125 R + 0.7154 G + 0.0721 B of the premultiplied sRGB channels, so luma × alpha: SVG's `luminanceToAlpha`, as Lottie players compute it), 255 minus it inverted — and the content, drawn as a layer, is composited source-over with each pixel scaled by it (`raster::matte_coverage`, `Canvas::push_matte`). The matte draws no pixel and owns none: `frame.at` answers the content's node where at least half of it shows, and the node beneath elsewhere. On the GPU the matte and the content are layers and `shaders/matte.slang` composites them with the CPU's integers; the render CTS holds both to the reference (`render.vector.scene.track-mattes`: every mode under clips, in a layer, with gradients and curves, within 1 level, no pixel off by more; `matte-arithmetic`: exact) on lavapipe and an RTX 4080. As SVG, an alpha or luminance matte is a `<mask>` (`mask-type`, sRGB); an inverted one, which SVG cannot say, is an island. A terminal's cells draw the content whole. Tests: [matte_test](../../tests/vector/matte_test.cpp), which draws the picture above.

## Corners with continuous curvature

`CornerRadii::smoothing` (0 circular … 1; iOS's corners are about 0.6) gives rounded rectangles continuous curvature where edge meets corner: each corner eases in on a cubic from `(1 + s)·r` along the edge, follows a circular arc shortened to `90°·(1 − s)`, and eases out (Figma's corner smoothing). The outline is one function, `mlibs::geom::rounded_rect`, written into any path builder: the vector `Path`, the CPU raster's, the GPU's masks and the SVG writer all draw the same curve. The CPU fills it as a path; the GPU, which draws circular corners analytically, covers a smoothed one through the path's coverage mask — CTS scene `smoothed corners`, within one level of the CPU. Circular corners (smoothing 0) are the very path and hash they always were. omui's themes and style packs set it (`corner_smoothing`), `Theme::radii(r)` gives a component its corners, and `DisplayList::smooth_corners(from, to, s)` gives a range of commands — what a component drew, rounded fills, strokes, shadows and clips — the smoothing where they have none of their own: omui puts the theme's over every component's drawing, so no component spells it.

## The picture as SVG

`mrender.vector.svg` writes a display list as SVG: the same picture as vectors, at any size, the same bytes on every platform.

```cpp
import mrender.vector.svg;
auto picture = mrender::svg::write(list, resources, {.view = {0, 0, 800, 600}, .encode_png = png});
// picture->text: the SVG; picture->report: shapes, glyphs, images, islands
```

- **SVG's own elements** for rectangles and rounded rectangles, paths (fill rules), strokes (caps, joins, miter limits, dashes; trims as a dash whose pattern is one contour long, measured on the stroker's own flattening, wrapping as the renderers wrap (not `pathLength`, which resvg and Skia's SVG module ignore)), clips (rectangles, rounded, paths), transforms, layers' opacity and blend modes, solid, linear and radial paints, outer box shadows (blur and spread as CSS: σ = blur / 2, shown outside the box only), images (each defined once, nearest sampling kept), and glyphs as their outlines from the `GlyphSource` (each glyph defined once, placed where the renderers place it, its own style's transform, opacity and tint) — so text needs no font where it is read.
- **Islands of pixels** where SVG cannot say the same thing: a layer's pixel effect (the `opacity` effect excepted: it is the group's opacity; drawn alone; one that reads its backdrop, with what lies under it, cut to its layer), conic, image and mixed paints, the erase blend, inset shadows, strokes both trimmed and dashed, colour glyphs, and inverted track mattes. The CPU reference draws them at `island_scale` and they sit in place as PNG, marked `data-island="<why>"` (an effect's also `data-effect="<name>"`) and listed in the report. A GPU texture (`external_texture`) keeps only its place (`data-external`).
- **Provenance:** node markers are groups marked `data-node` (the host names them: omui gives each node's path) and paint parts `data-part`/`data-part-id`, so an agent reading the picture knows what drew each piece.
- **No codec here:** PNG for images and islands comes from the caller (`Options::encode_png`, e.g. `mlibs::image::encode_png`); without one they are left out and counted.

Fidelity, measured (tests/bench/competitors): Skia drawing mrender's SVG of each benchmark scene gives the same picture as Skia drawing the original canvas calls (the same differences from mrender's pixels to the last digit), and resvg drawing it is within 0.11–0.84 per channel of mrender's own pixels. The component gallery's SVG (45 KB) drawn by resvg differs from its pinned pixels by 0.18 per channel on average, with no fonts given to resvg. omui offers it as `capture` with `format` `svg` (`omui agent capture --format svg`).

## Independent boundary and compatibility

This substantial rendering feature is independently consumed by Hanim, text,
UI hosts and native tools. It owns DisplayList, paints, resources, damage and
CPU/GPU rendering, and records GPU passes through the shared graph. Its separate
manifest keeps this feature and shader generation out of graph-only users; its
internal passes, paints and individual effects stay source modules in this one
package. It does not require the optional dynamic effect loader or desktop CTS.

Use `import mrender.vector;` and `mrender`. Old
`mrender.vector`/`omui::render` imports are same-package forwards with the
same type and effect-registry identities. The `openmui_effect.slang` template
name, effect IDs and `*.effect.xdef.ts` format stay unchanged. The embedded
template and shader partitions now belong to `mrender.vector.api`.

The built-in `opacity` image filter exposes `amount` in 0..1 (default 1).
CPU and GPU use the existing premultiplied-byte scaling helpers; no independent
colour algorithm or UI-specific rendering path is introduced. It is row-local,
has zero input/output reach and preserves source hit geometry. Amount 1 is an
exact filter identity, retaining the enclosing layer's own opacity, blend and
clip; amount 0 is transparent output, not an identity. Existing built-in refs
retain their order because this effect is appended.

This is group compositing: overlapping opaque children at half group opacity
remain half opaque in their overlap. Fading each paint separately produces a
different image. Input visibility and semantic lifetime belong to the host.
The effect uses the ordinary image pass/texture path; no new pass fusion or
zero-cost layer claim is made. CPU process samples and the real-device CTS
cover endpoints, intermediate amounts and fractional/high DPI.

## Pictures on bones (feature `sprite`)

Pictures on bones in two dimensions, the feature `sprite` (`src/sprite/`, module `mrender.sprite`; `features = ["sprite"]`). Its first part is 2D skinning — a picture's region laid on a bone as a grid of cells, each corner going over to the next bones along across their joints. It makes corners, texture coordinates and triangles; `mrender.vector`'s `draw_mesh` draws them.

```cpp
import mrender.sprite;
namespace sprite = mrender::sprite;

sprite::Mesh mesh;                                                   // kept: grown once
const std::array<sprite::Posed, 1> bends{{{forearm_drawn, forearm_now}}};
sprite::skinned({.source = sleeve, .anchor = shoulder, .tip = wrist},  // the art: a region and its line on the bone
                {.columns = 6, .rows = 2, .blend = 16, .length = 80}, // the grid; fitted to the bone's length
                {upper_drawn, upper_now}, bends, mesh);
list.draw_mesh(picture, mesh.at, mesh.uv, mesh.index, mrender::Sampling::linear);
```

| | |
|---|---|
| **A region on a bone** | `Region`: the picture's rectangle (pixels), an `anchor` that sits on the bone's joint and a `tip` along it. Fitted (`Grid::scale` 0), anchor to tip is the bone's `length`; else `scale` units a pixel. `mirror` reflects the art across its line; `facing` −1 turns the whole figure |
| **A grid** | (`columns` + 1) × (`rows` + 1) corners, a row at a time; two triangles a cell |
| **Bends** | Each corner is placed in the rest pose, then taken over by each bend bone in turn: not at all before the bend's joint, wholly past it, across `blend` pixels of the art between. How far toward a bend is measured along the part's own bone, so a rest pose that is itself bent does not split the part across its width |
| **A cel** | `cornered(source, placed, mesh)`: a region as one cell whose four corners the caller placed |
| **Deterministic** | A function of what it is given: `mlibs.math`'s deterministic sines, no fast-math, no state. The corners of a bent sleeve are pinned by their bits (`tests/vector/sprite_test.cpp`); a mesh grown once is not grown again |
| **Its consumer** | `gongfu.present2d`: its fighters' drawn parts and cels are skinned here (it had the same arithmetic as its own until 2026-11-14; its 29 cases and their pinned lists and pixels did not change with the move) |

### Agent surface

A library: a function of a region, its grid and the bones' places. It has no state to observe and nothing to control; what is drawn from it is traced by the frame's subject ([mrender.frame](../../modules/frame)) as any display list's content is.

### Not yet

- **Batching and atlases**: many sprites of one picture as one draw, and pictures packed on a sheet, are the rest of the feature.
- **Weights of a corner's own**: a corner's share of each bone comes from where it lies along the part's bone; weights painted a corner at a time are not read.
- **On a device**: the corners are made on the CPU each frame and drawn as a textured mesh.

```sh
mcpp test -p mrender.vector sprite_test
```
