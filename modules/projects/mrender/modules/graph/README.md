# mrender.graph

The render graph: a frame as a checked graph of passes over the device's textures, with transient textures pooled across frames.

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

## What it offers

- Passes run in the order described; a pass whose writes reach nothing is left out, and each runs in a trace span.
- A pass that reads a texture nothing wrote is a problem, named with both.
- `TexturePool`: transient textures by size, format and usage; a steady frame makes none.
- Histories: textures kept by name across frames, for what gathers over time.

It depends on `mlibs.rhi` and `mlibs.utils` alone: no display list, rasteriser or interface.

## Agent surface

Part of the frame's subject ([mrender.frame](../frame)).

In depth: [docs/render-graph.md](../../docs/render-graph.md). Tests: `mcpp test -p mrender.graph`.
