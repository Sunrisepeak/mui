# mrender.mesh.gpu.cts

The mesh pass's contract on a device (`mrender.mesh.gpu@1`): the scenes any backend of `mlibs.rhi` must draw as the CPU reference (`mrender.mesh`) draws them, each within a tolerance its case states. A backend's device is opened by whoever runs the suite; the suite knows `mlibs.rhi`'s interface and nothing of a backend.

```cpp
options.formats = mrender::mesh::gpu::cts::shader_formats();          // what the pass's shaders were compiled to
auto device = backend::create(options);
mrender::mesh::gpu::cts::declare(**device, {.subject = (*device)->caps().device}, {.scratch = directory});
```

| Case | What is held to the reference |
|---|---|
| `mesh.yard` | every draw drawn; the picture within 6 levels at all but a thousandth of its pixels |
| `mesh.fog` | surfaces through fog, and the sky behind them clearing upward |
| `mesh.ids` | who drew each pixel: the reference's draw at all but an edge's pixels; a pixel of the ball is the ball's id |
| `mesh.shadows.sun` | the sun's shadows by a map: the pixels the reference's rays darken |
| `mesh.polished` | highlights and what a metal mirrors |
| `mesh.glow` | light kept before the display's curve, spread, shown; through a tone |
| `mesh.shadows.lamps` | a lamp's and a spot's shadows by six views each |
| `mesh.harbour` | the harbour at night: five lights, four with shadows, a wet quay, fog, glow |
| `mesh.balls` | lamps that are balls are mirrored as balls: the harbour's given a size and their light, its quay all but a mirror, no shadows |
| `mesh.temporal` | sixteen frames gathered, then a thing moved a long way in one: the reference's resolve, kept by the render graph's histories |
| `mesh.open` | how open a place is: darker where the reference's rays find it shut |
| `mesh.textures` | a floor of tiles: sharp near, the mean of its tiles far away |
| `mesh.surface` | the surface's other pictures: roughness and metal, the normal (by the mesh's tangents and, on a mesh with none, worked out at the pixel), emission and shade |
| `mesh.morphed` | a ball with two morph targets, one pass through every frame: at four sets of weights the reference's picture of the same morphed mesh, the same bytes with no cluster left out, at no weight the loaded mesh's bytes; weights changed, the reference's velocity; unchanged, none |
| `mesh.morphed.samples` | Khronos' AnimatedMorphCube, MorphPrimitivesTest and MorphStressTest at the file's weights and at three moments of the weights' animation (MorphPrimitivesTest has none: three weights of its target): at most a thousandth of the frame's pixels further than 1 level from the reference; with the pictures off also at most a thousandth of those drawn, each at a step of the reference's picture — as the file is too on a device that keeps a corner to 1/256 of a pixel (one that keeps it to 1/16 reads a slanted picture its own way) |

Where it runs, and what it measured there (480 × 270; pixels further than 6 levels from the reference, of 129,600):

| Device | Run by | yard | harbour | gathered | tiles |
|---|---|---|---|---|---|
| lavapipe through SDL_GPU (Vulkan) | `mrender.rhi.sdl`'s `mesh_test` | 5 | 351 | 11 | 591 |
| the page's WebGPU (headless Chromium, SwiftShader) | `tests/mesh_webgpu_test.cpp`, `omui-devtools check browser` | 24 | 367 | 128 | 871 |
| the page's WebGL2 (ANGLE on SwiftShader) | `tests/mesh_webgl_test.cpp`, `omui-devtools check browser` | 24 | 367 | 128 | 871 |

All 24 cases pass on each, and on an RTX 4080 through SDL_GPU. WebGL2 runs the same shaders (ESSL) and the same float targets as WebGPU: no case is lowered for it.

## Agent surface

A library: a conformance suite, for tests only. Its results are mtest's conformance cases (`<device>/mesh.*`), or a tally where one is asked for (`mlibs.cts`).

## Not yet

- **What a device lacks** is not yet said case by case (`needs`): a device without float colour targets fails the cases that use them and is not reported as unsupported.
- **A device's own picture kept** as a pinned image: the cases compare with the reference drawn in the same run, not with a stored picture.

```sh
mlibs-devtools gpu -- mcpp test -p mrender.rhi.sdl mesh_test   # CI's device on this machine (--real: its own GPU)
omui-devtools check browser                                        # the page's WebGPU and WebGL2
```
