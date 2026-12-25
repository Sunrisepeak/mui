# mrender.mesh

Meshes drawn: the CPU reference of the 3D pass. What `mrender.scene` extracted becomes colour, depth, normal, velocity and ids, with the same bits on every machine.

![a floor, a box, a ball, a post and a lamp, with shadows](media/yard-shadows.png)

```cpp
import mrender.mesh;
namespace mesh = mrender::mesh;

mesh::Pass pass;
mesh::Targets frame;
frame.resize(480, 270);
scene::extract(world, view, seen);
pass.draw(world, seen, view, {.meshes = meshes, .materials = materials}, frame);
const auto who = mesh::at(frame, 240, 135);     // instance 11, its cluster and triangle, the depth and the normal there
```

## What it offers

- Exact filling, four looks a pixel, frames gathered over time.
- Materials of glTF's set, shadows by rays, lamps with a size, an HDR picture of the surroundings, fog, bloom and tone.
- Shapes cut for each view, skinning, morphing, and light followed along rays as the truth.

## Edges

- No levels of detail; a mesh's triangles are clusters in the order they come.
- Surfaces mirror the scene only with `Options::reflection_rays`, and only once.
- A frame's triangles are set up on one thread.

## Agent surface

Part of the frame's subject ([mrender.frame](../frame)).

| | |
|---|---|
| Source | `at(targets, x, y)`: the instance, mesh, material, cluster, triangle, depth and normal at a pixel |
| Before drawing | `pick(scene, view, assets, x, y, width, height)`: what is under a point, by a ray |
| Observation | `shown` lists each instance in the frame; `Pass::last()` counts; `describe` makes the picture a layer of the frame |
| Not here | Control and time: the scene's owner |

In depth: [docs/mesh.md](../../docs/mesh.md); the device pass is [mesh.gpu](gpu). Tests: `mcpp test -p mrender.mesh`.
