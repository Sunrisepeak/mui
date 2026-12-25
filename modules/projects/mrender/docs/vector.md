# Drawing in two dimensions

The root package `mrender`. The display list ([src/display](../src/display)) and the rasteriser ([src/raster](../src/raster)) are always there; the feature `vector` (on by default) adds the list's CPU and GPU renderers ([src/vector](../src/vector), module `mrender.vector`). It knows nothing of nodes or views.

## The display list

Paths, paints, gradients, strokes, clips, transforms, layers with blend modes and effect parameters, track mattes, glyph runs, images, external textures and node markers, as plain data in the list's arena. A frame of the same shape as the last allocates nothing; lists compare and hash. Resources are by reference: an image store, and glyphs from a text engine through `GlyphSource`.

- `DisplayList::record_path` writes geometry into the caller's arena; the recording feeds a fill and a stroke without a copy. A cleared, moved or foreign list invalidates it.
- `PreparedPaintMix` owns flat paints, samples into caller storage and records a mixed brush. More than 16 distinct leaves is a preparation error.
- Hashes encode numbers little-endian, so 64-bit and Wasm32 consumers agree.
- Path views, verbs and fill rules are `mlibs.geom`'s.

## The CPU renderer

It renders through `mrender.raster`, byte for byte the same on every platform, records which node drew each pixel, and reports what a CPU cannot draw (effects without a CPU path, external textures).

- **Raster**: sparse cells and runs of coverage, exact integer coverage, rectangles without coverage, strokes (caps, joins, dashes, trims), gradients through premultiplied tables, 14 blend modes, box shadows. Details: [src/raster](../src/raster/README.md).
- **Damage**: a `DamageTracker` compares a list with the previous one segment by segment and returns the rows that can differ. Drawing only those rows (`CpuOptions::rows`) gives the full render's bytes ([damage_test](../tests/vector/damage_test.cpp)).
- **Parallel**: with `CpuOptions::parallel` the rows are cut into bands drawn at once; the bytes are the serial render's.
- **Measure**: `CpuOptions::measure` fills `RenderReport::kinds`, count and time per kind of command.
- **Content-sized layers**: `push_layer` with `LayerBoundsMode::content` takes the union of the commands drawn and the declared shapes; `LayerBoundsMap` computes it once for CPU, GPU and damage.
- **Effect scale**: `CpuOptions::effect_scale` scales filter parameters separately from geometry.

## Lit pictures

A textured mesh or an image fill can be lit by a `Material`: a normal map aligned with the picture (`mlibs.image`'s `normal_map`) and a stylised light.

```cpp
render::Material skin{.normal = normals, .light = {-1, -1}, .light_z = 0.8f,
                      .shadow = Color::hex(0x5b4a8a), .shadow_strength = 0.55f,
                      .bands = 3, .softness = 0.06f,
                      .rim = Color{1, 0.95f, 0.85f, 1}, .rim_strength = 0.9f, .rim_width = 0.45f};
dl.draw_mesh(arm, at, uv, tri, render::Sampling::linear, 1, 0.5f, &skin);
```

The normal turns with the rotation and mirror of each triangle and the list's transforms; scale and shear are not applied to it. Lambert is cut into `bands` soft-edged levels toward a shadow colour, with a rim where the normal grazes. Alpha never changes. A missing normal map draws unlit and is counted. `draw_mesh_mask` draws a picture's alpha in one colour.

## Meshes and sprites

`draw_mesh` draws triangles of `indices` over `positions` with `uvs` in picture pixels, each grown by `seam` pixels so neighbours leave no crack ([mesh2d_test](../tests/vector/mesh2d_test.cpp)).

The feature `sprite` (module `mrender.sprite`) lays pictures on 2D bones: a `Region` with an anchor and a tip, a `Grid` of cells, bends that carry each corner across a joint, or `cornered` for a cel. It only computes corners, coordinates and triangles.

```cpp
import mrender.sprite;
namespace sprite = mrender::sprite;

sprite::Mesh mesh;                                                   // kept: grown once
const std::array<sprite::Posed, 1> bends{{{forearm_drawn, forearm_now}}};
sprite::skinned({.source = sleeve, .anchor = shoulder, .tip = wrist},
                {.columns = 6, .rows = 2, .blend = 16, .length = 80},
                {upper_drawn, upper_now}, bends, mesh);
list.draw_mesh(picture, mesh.at, mesh.uv, mesh.index, mrender::Sampling::linear);
```

It is deterministic ([sprite_test](../tests/vector/sprite_test.cpp)). Not yet: batching and atlases, per-corner weights, computing corners on a device.

## Track mattes

![The four modes: alpha, alpha inverted, luminance, luminance inverted](../media/matte.png)

`push_matte(mode)`, the matte, `matte_content()`, the content, `pop_matte()`. The content is drawn as a layer and scaled by the matte's alpha or luminance, either inverted. The matte draws and owns no pixel; `frame.at` answers the content's node where at least half shows ([matte_test](../tests/vector/matte_test.cpp)).

## Continuous corners

`CornerRadii::smoothing` (0 circular to 1) gives rounded rectangles continuous curvature. `mlibs::geom::rounded_rect` writes the one outline that the vector path, the CPU, the GPU masks and SVG draw. `DisplayList::smooth_corners(from, to, s)` applies it to a range of commands that have none of their own.

## SVG

`mrender.vector.svg` writes a list as SVG, the same bytes on every platform.

```cpp
import mrender.vector.svg;
auto picture = mrender::svg::write(list, resources, {.view = {0, 0, 800, 600}, .encode_png = png});
// picture->text: the SVG; picture->report: shapes, glyphs, images, islands
```

- Shapes, strokes, clips, transforms, layers, linear and radial gradients, outer shadows and images are SVG's own elements; glyphs are outlines, so no font is needed to read it.
- What SVG cannot say (pixel effects, conic and mixed paints, erase, inset shadows, trimmed dashes, colour glyphs, inverted mattes) becomes an image island, listed in the report with why. An external texture keeps only its place.
- Node markers are groups with `data-node`; paint parts `data-part`.
- PNG encoding comes from the caller; without it images are left out and counted.

## Built-in opacity

The `opacity` filter's `amount` (0 to 1) composites a group: overlapping opaque children at half opacity stay half opaque in their overlap. Input visibility and lifetime belong to the host.

## Tests

`mcpp test -p mrender` runs the portable suites on Linux, macOS, Windows and Emscripten. Device comparisons are in [mrender.cts](../modules/cts).
