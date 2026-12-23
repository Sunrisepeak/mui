# mrender

A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents.

![A harbour at night: a lamp-lit quay, containers and a sphere, drawn by the CPU reference](mesh/media/harbour.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **One source, CPU and GPU**: a deterministic CPU reference, device backends held to it pixel by pixel; of Skia, resvg and it, the nearest to the picture (strokes 3.5× nearer than resvg) <!-- claim:mrender.exact-error --> | stable | [cts](cts), [cpu_test](vector/tests/vector/cpu_test.cpp) |
| **Fast on the CPU**: all five scenes 1.32–5.99× the faster of Skia and resvg on the development machine (2026-12-22); CI's 4-thread runner, measured 2026-11-17 and not since, had strokes at 0.92× <!-- claim:mrender.throughput --> | stable | [raster_test](raster/tests/raster_test.cpp) |
| **The Web**: a submission crosses the Wasm boundary as one byte stream, one call | stable | [wire_test](vector/tests/vector/wire_test.cpp) |
| **Pixels an agent reviews**: every pixel traced to what drew it (`frame.at`), and readable as SVG | stable | [frame](frame/README.md), [svg_test](vector/tests/vector/svg_test.cpp) |
| **3D that zooms without loss**: a shape says what it is and is asked for each view — a mesh within a tenth of a pixel of it, its parts named, less where it is far; edges by four looks a pixel, places in doubles; a ball filling the picture a hundred thousand times over keeps its edge | preview | [shapes_test](mesh/tests/shapes_test.cpp) |

## Start

```toml
[dependencies]
mrender.vector = { git = "https://github.com/meng-engine/mrender", rev = "…" }  # the commit the train names
```

## Packages

| Group | Packages |
|---|---|
| 2D | [display](display), [raster](raster), [vector](vector), [text](text), [effect](effect) |
| The frame | [graph](graph), [frame](frame), [film](film) (a picture made of light: instants exposed, then developed) |
| Terminal, 3D | [cells](cells); [scene](scene), [mesh](mesh), [overlay](overlay) (the viewport's grid, handles and outlines), [particle](particle), [asset](asset) (glTF 2.0) |
| Devices | [rhi](rhi) (SDL_GPU, WebGPU, WebGL2), [cts](cts) (the render contract's suite) |
| Programs, tools | [tool](tool) (the command `mrender`), [tools](tools) (`mrender-devtools`) |

One row a package: [docs/packages.md](docs/packages.md).

## Agent surface

Two subjects of the agent kernel: the frame (`frame.layers`, `frame.capture`, `frame.at`; [catalog](frame/frame.ops.xdef.ts)) and the command `mrender` (`device.describe`, `effect.check`, `conformance.run`, `model.look`; [catalog](tool/mrender.ops.xdef.ts), `mrender mcp`).

## Status

2D stable; 3D (scenes, meshes, glTF, particles) preview; device materials beyond metal-roughness experimental ([docs/status.md](docs/status.md)).

### Known limitations

- **Materials beyond metal-roughness on devices** (foundation): transmission, volume, sheen and the rest are experimental, not claimed.
- **Direct3D 12** (foundation): implemented to the contract, unverified; Windows reaches the device through Vulkan.
- **2D on a device in the browser** (foundation): implemented to the contract, unverified on a real GPU.

## In the system

Layer 1, on [mlibs](https://github.com/meng-engine/mlibs); used by [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [meng](https://github.com/meng-engine/meng) and [gongfu](https://github.com/meng-engine/gongfu). Apache-2.0.
