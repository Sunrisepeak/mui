# The render graph

The rendering architecture (package and module `mrender.graph`, namespace `mrender`). A frame is a graph of passes over the device's textures; every rendering feature records its passes into it, so 2D and 3D share one device, one texture pool, one order and one trace.

- **Histories** (`:graph`, `:pool`). A texture kept by name across frames, with `now` to write and `before` as last written; a pass reading a history that holds none is a problem.
- **The pool** (`:pool`). Transient textures by what they are — size, format, usage. A frame asks, the pool hands out one it already made when one is free and makes one when none is; at the next frame they are all free again, and one nobody asked for in `keep` frames (120) is destroyed. A steady interface makes no textures from frame to frame.
- **The graph** (`:graph`). A pass names what it reads and writes and records its commands when the graph is recorded. Before anything is recorded the graph is checked and planned: a pass that reads a transient texture no earlier pass wrote is a problem naming both; a pass whose writes reach neither an output, nor a texture from outside the graph, nor a pass that runs after it is left out (a layer nobody composites costs nothing); what is left runs in the order it was described — passes are never reordered, so features compose by the order they add their passes — each in a trace span of its name (category `render`).

```cpp
namespace render = mrender;
namespace rhi = mlibs::rhi;
render::TexturePool pool(device);
render::Graph graph(pool);
auto layer = graph.transient({w, h, rhi::Format::rgba8_unorm, color_target | sampled}, "layer");
graph.pass({.name = "ui.layer", .writes = {*layer}}, [&](rhi::CommandList& l) { /* draw into it */ });
graph.pass({.name = "ui.composite", .reads = {*layer}, .writes = {target}}, [&](rhi::CommandList& l) { /* composite */ });
auto report = graph.record(list, {&target, 1});   // recorded, culled, transients
```

`graph/tests/graph_test.cpp` holds the portable pool reuse and release, error wording, planning and trace cases on a recording device. The desktop device's bytes are checked in [cts](../modules/cts), whose SDL dependency stays outside this portable runtime package. The package and its serial tests run on the Web.

## The rendering features

| Package | |
|---|---|
| [vector](../src/vector) | 2D vector rendering: the display list, its CPU reference renderer and its GPU renderer, whose passes are this graph's |
| [effect](../modules/effect) | A program's own pixel effects (`*.effect.xdef.ts` and Slang), loaded and reloaded while it runs |
| [mesh](../modules/mesh), [particle](../modules/particle) | 3D: their device passes record into the same graph |
| [cts](../modules/cts) | The render contract's suite on mlibs.cts, run by each backend's tests |

The graph depends on `mlibs.rhi` and `mlibs.utils` alone.

## Boundary

The graph is the shared device-pass and texture-pool contract. It records custom texture operations without a display list, font system, rasteriser or interface, and every rendering feature records into it rather than into a scheduler of its own. It is a library of its own so that a user of the graph alone builds none of those. `import mrender.graph;` gives the namespace `mrender`.
