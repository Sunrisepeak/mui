# The mesh pass on a device

Package [mrender.mesh.gpu](../modules/mesh/gpu). The mesh pass through `mlibs.rhi` alone: the same scene, extraction and shading as the [CPU reference](mesh.md), held to it pixel by pixel. It is a package of its own because its build compiles shaders.

![the yard drawn on a device](../modules/mesh/gpu/media/yard-device.png)

```cpp
import mrender.mesh.gpu;

auto pass = *mrender::mesh::gpu::Pass::make(device);
pass.load(assets.meshes);                                        // each mesh's corners, once
mlibs::rhi::CommandList list;
pass.record(list, scene, extracted, view, assets.materials, colour, depth, width, height, options);
device.submit(list);                                             // colour: rgba8, sRGB, as the reference's
```

It takes what the reference takes: the scene, what was extracted, the materials and `Options`, and a device from whoever made it (SDL_GPU, WebGPU, WebGL2). The one shader, `shaders/mesh.slang`, is compiled at build time for the target's formats.

## Holding to the reference

The bounds are stated per case in [mrender.mesh.gpu.cts](../modules/mesh/gpu/cts): pixels further than 6 levels, mean difference, velocity error. On lavapipe the yard at 480 × 270 differs at 5 of 129,600 pixels; the browsers' software devices differ more.

## Shadows and reflections

- **By maps**: the first sun's view of everything that casts (`Shadows`), and six views about each of the first lamps and spots. Edges differ from the reference's rays along a texel's width. A lamp's size is not in the maps (`Stats::lamps_sized`).
- **By rays**: `Pass::cast` puts a mesh's tree (`mlibs.geom`'s `bvh_of`) and triangles in storage buffers, walked in the fragment shader: the reference's shadows, lamps with a size and one bounce of reflection. A frame with shadows or reflection rays casts no maps. A device without storage buffers keeps the maps (`Stats::untraced`). The ray program's pipeline takes a driver seconds to compile, once per machine and driver.

![shadows under the sun alone](../modules/mesh/gpu/media/yard-device-shadows.png)

## Looks, time and depth

- `Pass::make(device, reversed, light, 4)` takes four looks a pixel; with `light`, the mean is of light.
- Frames gathered over time: `record_who`, `record_velocity` and `Temporal::record`, with the render graph's histories.
- What lies past the view's far plane is cut at each pixel, not by the device's far plane, so devices agree. The depth target holds the view in half its range.
- `record_depth` gives the depth of what stops the eye as an `r32_float` picture.
- **Open places** are estimated from what the eye sees (`Open::record`): a shut ray is one that steps behind the frame; what the eye does not see shuts nothing.

## Surfaces

- Textures carry the reference's levels and are read as it reads them. A KTX2 picture goes as the device's blocks where `blocks_of(caps)` names them.
- Surface, normal, glow and shade pictures; placing, edge modes, corner colours, two-sided, cut-out and unlit.
- Surroundings (`load_surroundings`) are the reference's numbers on one sheet; `Environment::behind` draws the picture behind everything. A page that never loads one carries none of it.
- **See-through** surfaces are peeled in layers (`Layers::count`, 4), so the reference's order holds whatever order the draws come in. A pixel keeps at most that many.
- **Transmission**: the frame behind is kept at every size and read where the ray leaves a solid's far side (Wyman 2005), an estimate of the reference's exact path. The difference is largest on solid glass (`mesh.glass`).
- Clear coat, sheen, anisotropy and iridescence; their pictures on one sheet, since WebGL2 has 16 samplers.

## Moving meshes

`pose(list, which, weights, skin)` morphs and skins a loaded mesh in a compute pass (on the CPU without compute); `bend(list, which, mesh)` writes corners the caller made. The last frame's corners stay for the velocity.

## Developing

`Glow::record` is the reference's `Glow::show` on the device: bloom, lens, vignette, grade, grain, tone and dither.

![the yard with a lamp's halo](../modules/mesh/gpu/media/yard-device-glow.png)

## Not yet

- Who and velocity are one pass only where the device has two colour targets; ids and surface are a pass each.
- Rays meet a cut-out surface as if it were whole and read no pictures of what a reflection meets.
- A shadow map is drawn again each frame.
- The near cut is the device's own plane.
- Occlusion by the frame alone misses what is out of the picture or hidden.

## The suite

[mrender.mesh.gpu.cts](../modules/mesh/gpu/cts) holds the cases a backend's device is held to. A device's run is by whoever opens it: `mrender.rhi.sdl`'s `mesh_test` on lavapipe or a GPU, and the page's WebGPU and WebGL2 in a headless browser. Run on this machine's device:

```sh
mlibs-devtools gpu -- mcpp test -p mrender.rhi.sdl mesh_test   # lavapipe; --real: its own GPU
```
