# mrender

A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents.

![A harbour at night: a lamp-lit quay, containers and a sphere, drawn by the CPU reference](modules/mesh/media/harbour.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **One source, CPU and GPU**: a deterministic CPU reference, device backends held to it pixel by pixel; of Skia, resvg and it, the nearest to the picture (strokes 3.5× nearer than resvg) <!-- claim:mrender.exact-error --> | stable | [cts](modules/cts), [cpu_test](tests/vector/cpu_test.cpp) |
| **Fast on the CPU**: all five scenes 1.32–5.99× the faster of Skia and resvg on the development machine (2026-12-22); CI's 4-thread runner, measured 2026-11-17 and not since, had strokes at 0.92× <!-- claim:mrender.throughput --> | stable | [raster_test](tests/raster/raster_test.cpp) |
| **The Web**: a submission crosses the Wasm boundary as one byte stream, one call | stable | [wire_test](tests/vector/wire_test.cpp) |
| **Pixels an agent reviews**: every pixel traced to what drew it (`frame.at`), and readable as SVG | stable | [frame](modules/frame/README.md), [svg_test](tests/vector/svg_test.cpp) |
| **3D that zooms without loss**: a shape is asked for each view and answers a mesh within a tenth of a pixel of it, its parts named | preview | [shapes_test](modules/mesh/tests/shapes_test.cpp) |

## Start

```toml
[dependencies]
mrender = { git = "https://github.com/meng-engine/mrender", rev = "…" }  # the commit the train names
```

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | the root package `mrender`: display list, CPU rasteriser, vector renderer, 2D sprites |
| [modules](modules/README.md) | text, effects, render graph, frame, film, terminal cells; 3D scene, mesh, overlay, particles, glTF; device backends and their suite |
| [apps](apps), [tools](tools) | the command `mrender`; `mrender-devtools` |
| [docs](docs/README.md) | the design, the topics, one row a package |

## Agent surface

Two subjects of the agent kernel: the frame (`frame.layers`, `frame.capture`, `frame.at`; [catalog](modules/frame/frame.ops.xdef.ts)) and the command `mrender` (`device.describe`, `effect.check`, `conformance.run`, `model.look`; [catalog](apps/mrender/mrender.ops.xdef.ts), `mrender mcp`).

## Status

2D stable; 3D (scenes, meshes, glTF, particles) preview; device materials beyond metal-roughness experimental ([docs/status.md](docs/status.md)).

### Known limitations

- **Materials beyond metal-roughness on devices** (foundation): transmission, volume, sheen and the rest are experimental, not claimed.
- **Direct3D 12** (foundation): implemented to the contract, unverified; Windows reaches the device through Vulkan.
- **2D on a device in the browser** (foundation): implemented to the contract, unverified on a real GPU.

## In the system

Layer 1, on [mlibs](https://github.com/meng-engine/mlibs); used by [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [meng](https://github.com/meng-engine/meng) and [gongfu](https://github.com/meng-engine/gongfu). Apache-2.0.
