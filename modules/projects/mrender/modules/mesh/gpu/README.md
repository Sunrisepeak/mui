# mrender.mesh.gpu

The mesh pass on a device, through `mlibs.rhi` alone: the same scene, extraction and shading as the CPU reference [mrender.mesh](..), held to it pixel by pixel.

![a floor, a box, a ball, a post and a lamp on a device](media/yard-device.png)

```cpp
import mrender.mesh.gpu;

auto pass = *mrender::mesh::gpu::Pass::make(device);
pass.load(assets.meshes);                                        // each mesh's corners, once
mlibs::rhi::CommandList list;
pass.record(list, scene, extracted, view, assets.materials, colour, depth, width, height, options);
device.submit(list);                                             // colour: rgba8, sRGB, as the reference's
```

## What it offers

- One Slang shader: lights, materials and pictures, surroundings, fog, developing.
- Shadows by maps, or shadows and reflections by rays through the reference's trees.
- See-through layers, transmission, morphing and skinning in compute, frames gathered over time.

## Edges

- A device with no storage buffers keeps shadow maps; a lamp's size is not in them.
- A ray meets a cut-out surface as if it were whole.
- Occlusion comes from what the eye sees; the reference's comes from rays.
- The near cut is the device's plane.

## Agent surface

Part of the frame's subject ([mrender.frame](../../frame)): the picture is a device texture read back by the frame's operations.

| | |
|---|---|
| Numbers | `Pass::last()`: draws, triangles, lamps left out, casters and views drawn for shadows |
| Source | `record_ids`: each pixel the place of its draw (`who(pixels, width, x, y)`), from which the scene gives the instance's stable id. The triangle under a point is `mrender.mesh`'s `pick` |

In depth: [docs/mesh-gpu.md](../../../docs/mesh-gpu.md). Its suite: [cts](cts). Tests: `mcpp test -p mrender.rhi.sdl mesh_test`.
