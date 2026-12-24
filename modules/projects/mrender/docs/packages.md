# mrender's packages

One row a package, with its label (`[package.metadata.openmui] maturity`, D-189). Each package's README is beside its sources.

| Package | Label | What it is |
|---|---|---|
| [mrender.display](../src/display) | stable | The display list as plain data, without a renderer: what draws into a list, or reads one into cells, takes these types alone |
| [mrender.raster](../src/raster) | stable | The deterministic CPU rasteriser: paths, strokes, gradients, images, clips, layers, blend modes, shadows |
| [mrender.vector](../src/vector) | stable | 2D vector rendering: the display list's CPU reference renderer and its GPU renderer; pictures on bones in 2D (feature `sprite`) |
| [mrender.text](../modules/text) | stable | mlibs.text's glyphs rasterised and cached, its paragraphs painted |
| [mrender.effect](../modules/effect) | stable | A program's own pixel effects (`*.effect.xdef.ts` and Slang), loaded and reloaded while it runs |
| [mrender.graph](../modules/graph) | stable | The render graph and the texture pool ([render-graph.md](render-graph.md)) |
| [mrender.frame](../modules/frame) | stable | The frame's entry: layers composed into a target, captured, and traced from a pixel to what drew it; the frame as an agent's subject |
| [mrender.cells](../modules/cells) | preview | A display list as a terminal's character cells: frames as values, text baselines, ANSI output of what changed |
| [mrender.scene](../modules/scene) | preview | What there is to draw in 3D and what a view of it sees: instances and lights by stable id, a change list, deterministic culling, sorting and batching; no device |
| [mrender.mesh](../modules/mesh) | preview | Meshes drawn, the CPU reference: colour, depth, normal, velocity and an id buffer down to the triangle |
| [mrender.mesh.gpu](../modules/mesh/gpu) | preview | The mesh pass on a device through `mlibs.rhi`: one Slang shader, held to the CPU reference pixel by pixel |
| [mrender.mesh.gpu.cts](../modules/mesh/gpu/cts) | preview | The mesh pass's suite on each backend |
| [mrender.particle](../modules/particle) | preview | Particles drawn, the CPU reference: camera-facing squares, added or laid over, soft at the surfaces behind them |
| [mrender.particle.gpu](../modules/particle/gpu) | preview | The particle pass on a device |
| [mrender.asset](../modules/asset) | preview | glTF 2.0 brought in: meshes in clusters, materials, textures, instances and lights under ids that are the file's places; what was not carried as notes |
| [mrender.rhi.sdl](../modules/rhi/sdl) | stable | The SDL_GPU backend of `mlibs.rhi` (Vulkan, Metal, Direct3D 12) |
| [mrender.rhi.webgpu](../modules/rhi/webgpu) | stable | The WebGPU backend |
| [mrender.rhi.webgl](../modules/rhi/webgl) | stable | The WebGL2 backend |
| [mrender.cts](../modules/cts) | stable | The render contract's suite on mlibs.cts, run by each backend's tests (D-118) |
| [mrender.tool](../apps/mrender) | preview | The `mrender` command: effects checked and previewed, the conformance suite, models looked at, the fidelity table; headless |
| [mrender.devtools](../tools/devtools) | stable | `mrender-devtools`: the repositories' common commands (mlibs.devtools) for this repository |

The general pieces stay in mlibs: the GPU interface `mlibs.rhi` and the shader toolchain `mlibs.shader`, shared with GPU computation.
