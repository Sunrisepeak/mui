# mrender

A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents.

![A harbour at night: a lamp-lit quay, containers and a sphere, drawn by the CPU reference](mesh/media/harbour.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| One display list, a deterministic CPU reference and device backends held to it pixel by pixel; against the picture itself the reference is the nearest of Skia, resvg and it — strokes 3.5× nearer than resvg, small shapes 5.5× <!-- claim:mrender.exact-error --> | stable | [the conformance suite](cts), [cpu_test](vector/tests/vector/cpu_test.cpp) |
| CPU throughput: fills, gradients and small draws lead Skia and resvg (1.26–3.7×), level with Skia on strokes and joins on the development machine; on CI's 4-thread runner strokes are 0.92× behind <!-- claim:mrender.throughput --> | stable | [raster_test](raster/tests/raster_test.cpp) |
| On the Web: a submission crosses the Wasm boundary as one byte stream, one call a submission | stable | [wire_test](vector/tests/vector/wire_test.cpp) |
| Every pixel traced back to what drew it, as a subject agents query (`frame.at`, `frame.capture`) and as SVG | stable | [frame](frame/README.md), [svg_test](vector/tests/vector/svg_test.cpp) |

## Start

```toml
[dependencies]
mrender.vector = { git = "https://github.com/meng-engine/mrender", rev = "…" }  # the commit the train names
```

A display list drawn by the CPU reference at 1× and 2×, and which node drew a pixel:

<!-- code: vector/tests/vector/cpu_test.cpp#readme -->
```cpp
render::DisplayList dl;
card(dl);
expect(dl.balanced());
render::CpuRenderer cpu;
render::ImageStore images;
raster::Surface one(200, 140), two(400, 280);
auto report = cpu.render(dl, one, {&images, nullptr}, {.scale = 1, .object_ids = true, .background = geom::Color::hex(0xf1f5f9)});
expect(eq(report.commands, dl.size()));
expect(eq(cpu.object_at(100, 56, 200), std::uint32_t{2}), std::source_location::current());
```

## Agent surface

Two subjects of the agent kernel (`mlibs.agent`): the frame (`frame.layers`, `frame.capture`, `frame.at`: a pixel's chain back to its layer and object; [catalog](frame/frame.ops.xdef.ts)) and the command `mrender` (`device.describe`, `effect.check`, `effect.preview`, `conformance.run`, `model.look`, `fidelity.run`; [catalog](tool/mrender.ops.xdef.ts), `mrender mcp`). Each answers `describe`; their tables: [frame](frame/README.md#agent-surface), [tool](tool/README.md).

## Packages

Twenty packages, by group; one row a package with its label is [docs/packages.md](docs/packages.md).

| Group | Packages |
|---|---|
| 2D | [display](display) (the display list as data), [raster](raster) (the CPU rasteriser), [vector](vector) (the list's CPU reference and GPU renderer), [text](text), [effect](effect) (a program's own Slang effects) |
| The frame | [graph](graph) (passes over a shared texture pool), [frame](frame) (layers composed, captured, a pixel traced to what drew it) |
| Terminal | [cells](cells) (a display list as character cells) |
| 3D | [scene](scene), [mesh](mesh) and its device pass, [particle](particle), [asset](asset) (glTF 2.0) |
| Devices | [rhi](rhi) (SDL_GPU, WebGPU, WebGL2 backends of `mlibs.rhi`), [cts](cts) (the render contract's suite) |
| Tools | [tool](tool) (the command `mrender`), [tools](tools) (`mrender-devtools`) |

## Status

Labels: 2D (raster, vector, text, effects, frames, the graph, the backends) stable; 3D (scenes, meshes, glTF, particles, sprites) preview; materials beyond metal-roughness on devices experimental. Platforms: [docs/status.md](docs/status.md).

### Known limitations

- **Materials beyond metal-roughness on devices** (foundation): transmission and volume, the rest of clearcoat, sheen and anisotropy, files' own lights and morph targets are experimental and not claimed.
- **Direct3D 12** (foundation): implemented to the contract, unverified; on Windows the device is reached through Vulkan.
- **2D on a device in the browser** (foundation): implemented to the contract, unverified: no CI row runs a real browser on a real GPU.

## In the system

Layer 1. Depends on [mlibs](https://github.com/meng-engine/mlibs) (`mlibs.rhi`, `mlibs.shader`, `mlibs.text`, `mlibs.image`). Used by [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [meng](https://github.com/meng-engine/meng) and [gongfu](https://github.com/meng-engine/gongfu). The system is [meng](https://github.com/meng-engine/meng); the commits that build together are the train in [mui](https://github.com/Sunrisepeak/mui).

## Licence

Apache-2.0 (`LICENSE`).
