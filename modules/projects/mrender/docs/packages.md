# mrender's packages

One row a package, with its label (`[package.metadata.openmui] maturity`, D-189). Each package's README is beside its sources.

| Package | Label | What it is |
|---|---|---|
| [mrender.display](../display) | stable | The display list as plain data, without a renderer: what draws into a list, or reads one into cells, takes these types alone |
| [mrender.raster](../raster) | stable | The deterministic CPU rasteriser: paths, strokes, gradients, images, clips, layers, blend modes, shadows |
| [mrender.vector](../vector) | stable | 2D vector rendering: the display list's CPU reference renderer and its GPU renderer; pictures on bones in 2D (feature `sprite`) |
| [mrender.text](../text) | stable | mlibs.text's glyphs rasterised and cached, its paragraphs painted |
| [mrender.effect](../effect) | stable | A program's own pixel effects (`*.effect.xdef.ts` and Slang), loaded and reloaded while it runs |
| [mrender.graph](../graph) | stable | The render graph and the texture pool ([render-graph.md](render-graph.md)) |
| [mrender.frame](../frame) | stable | The frame's entry: layers composed into a target, captured, and traced from a pixel to what drew it; the frame as an agent's subject |
| [mrender.cells](../cells) | preview | A display list as a terminal's character cells: frames as values, text baselines, ANSI output of what changed |
| [mrender.scene](../scene) | preview | What there is to draw in 3D and what a view of it sees: instances and lights by stable id, a change list, deterministic culling, sorting and batching; no device |
| [mrender.mesh](../mesh) | preview | Meshes drawn, the CPU reference: colour, depth, normal, velocity and an id buffer down to the triangle |
| [mrender.mesh.gpu](../mesh/gpu) | preview | The mesh pass on a device through `mlibs.rhi`: one Slang shader, held to the CPU reference pixel by pixel |
| [mrender.mesh.gpu.cts](../mesh/gpu/cts) | preview | The mesh pass's suite on each backend |
| [mrender.particle](../particle) | preview | Particles drawn, the CPU reference: camera-facing squares, added or laid over, soft at the surfaces behind them |
| [mrender.particle.gpu](../particle/gpu) | preview | The particle pass on a device |
| [mrender.asset](../asset) | preview | glTF 2.0 brought in: meshes in clusters, materials, textures, instances and lights under ids that are the file's places; what was not carried as notes |
| [mrender.rhi.sdl](../rhi/sdl) | stable | The SDL_GPU backend of `mlibs.rhi` (Vulkan, Metal, Direct3D 12) |
| [mrender.rhi.webgpu](../rhi/webgpu) | stable | The WebGPU backend |
| [mrender.rhi.webgl](../rhi/webgl) | stable | The WebGL2 backend |
| [mrender.cts](../cts) | stable | The render contract's suite on mlibs.cts, run by each backend's tests (D-118) |
| [mrender.tool](../tool) | preview | The `mrender` command: effects checked and previewed, the conformance suite, models looked at, the fidelity table; headless |
| [mrender.devtools](../tools/devtools) | stable | `mrender-devtools`: the repositories' common commands (mlibs.devtools) for this repository |

The general pieces stay in mlibs: the GPU interface `mlibs.rhi` and the shader toolchain `mlibs.shader`, shared with GPU computation.
