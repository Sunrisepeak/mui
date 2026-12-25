# Design

## The problem

Every engine of a system draws: an interface, an animation, a game, a viewport on a model. If each draws for itself, the same work is done several times, pictures differ between machines, and no one can say what drew a pixel. A renderer in one place takes descriptions of content and gives pixels that are the same everywhere and can be traced back.

## The model

```
 engines and interfaces describe content, they never draw
   display list (2D)         scene and meshes (3D)        effects (data and Slang)
          |                          |                              |
          +--------------- render graph, texture pool ---------------+
          |                                                          |
   CPU reference (deterministic)                        device backends through mlibs.rhi
          |                  held pixel by pixel                     |  (SDL_GPU, WebGPU, WebGL2)
          +------------------- frame: layers composed, captured, a pixel traced to its source
```

## Core contracts

| Contract | Where |
|---|---|
| The display list: what a frame draws, as plain data | [src/display](../src/display); [vector.md](vector.md) |
| The CPU rasteriser and vector renderer | [src/raster](../src/raster), [src/vector](../src/vector) |
| The render graph | `mrender.graph`; [render-graph.md](render-graph.md) |
| The device interface and shaders | `mlibs.rhi`, `mlibs.shader` in [mlibs](https://github.com/meng-engine/mlibs); backends in [modules/rhi](../modules/rhi) |
| The frame: composition, capture, provenance | `mrender.frame`; [its README](../modules/frame/README.md) |
| The scene and the mesh pass | `mrender.scene`, `mrender.mesh`, `mrender.mesh.gpu`; [mesh.md](mesh.md), [mesh-gpu.md](mesh-gpu.md) |
| The conformance suites | `mrender.cts`, `mrender.mesh.gpu.cts` |

## Decisions

| Decision | Reason | Not taken |
|---|---|---|
| The CPU path is the reference and comes first; a device path is held to it in a test with a stated bound | a picture can be checked without a GPU, and a driver cannot change it unnoticed | the device as the truth; golden images per driver |
| One source for CPU and device: Slang shaders compiled at build time, shared arithmetic | two implementations of one formula drift apart | a shader and a CPU path written apart |
| One graph and one texture pool | 2D and 3D share a device, an order and a trace | a scheduler per feature |
| Devices only through `mlibs.rhi`; the host injects the backend | the renderer builds and tests without a window system | SDL, WebGPU or WebGL named above a backend |
| A pixel keeps its source | an agent and a person can ask what drew it | a picture with no provenance |
| The 3D pass is asked for a mesh of each shape for each view | a zoom keeps its edges; a shape's parts keep their names | a fixed number of segments |
| No fast-math and no floating-point contraction; a frame drawn again allocates nothing | the same bytes on every platform and a steady frame time | |

## Bounds

- Layer 1, on mlibs only. Nothing here imports hanim, omui, meng or gongfu, tests included.
- The renderer draws what it is given. Animation, layout, input and authority belong to its callers.
- Device paths that are unverified are named in [status.md](status.md).
- Software rasterisation of a device (lavapipe, SwiftShader) is a conformance device, not a performance one.
