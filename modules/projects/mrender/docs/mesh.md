# The mesh pass, the CPU reference

Package [mrender.mesh](../modules/mesh). What [mrender.scene](../modules/scene) extracted, as pixels: colour, depth, normal, velocity and ids. It has the same bits on every machine; the device pass ([mesh-gpu.md](mesh-gpu.md)) is held to it, and a test or an agent without a GPU looks at it.

| the yard | with shadows | who drew each pixel |
|---|---|---|
| ![a floor, a red box, a blue ball, a yellow post, a lamp](../modules/mesh/media/yard.png) | ![the same with shadows](../modules/mesh/media/yard-shadows.png) | ![coloured by instance and cluster](../modules/mesh/media/yard-ids.png) |

[mesh_test](../modules/mesh/tests/mesh_test.cpp) draws them with no window and no device.

## Outputs and filling

- Colour (rgba8 sRGB, and linear light), depth, world normal, velocity in pixels since the last frame, ids (draw, cluster, triangle).
- Triangles are clipped to the view volume with a guard band, snapped to 1/256 pixel and filled by the top-left rule in whole numbers: shared edges leave no gap and no overlap.
- IEEE arithmetic in a fixed order without fused multiply-add; the sRGB table is made with `mlibs.math`. Depth with 0 nearest or 1 nearest gives the same picture.
- `Options::samples = 4` takes four looks at a pixel at the places a device's multisampling takes.
- Rows are shared among threads in bands of eight; the bits do not depend on the thread count.

## Geometry

- A mesh is drawn cluster by cluster (`mlibs.geom`'s `ClusteredMesh`); clusters outside the view or facing away are left out without changing a pixel.
- `Shapes::cut` gives each instance that is a `mlibs.geom` `Shape` the mesh this view needs of it; shapes alike at about the same distance share one. `part(scene, id, ray)` names the part a ray meets.
- `bend(rest, skin, out)` is glTF's linear blend skinning; `morph(rest, weights, out)` glTF's morph targets. Neither allocates after the first frame. Morph before bending.
- An instance placed with a negative scale is drawn the right way round.

## Surfaces

- Matt by default. `roughness` below 1 or `metallic` adds a microfacet highlight (GGX, Smith, Schlick).
- Light kept between a rough surface's small faces is given back (`share`, `kept`): a white metal sends back all of an even light.
- Textures (`Material::texture`) are made once into light at every size; a pixel mixes two sizes and takes up to eight places along a slanted strip. Each picture has its own edge modes (repeat, mirror, stop), placing (`KHR_texture_transform`) and coordinate set.
- Pictures for roughness and metal, normal (by the mesh's tangents, else worked out per triangle), emission and shade.
- `two_sided`, `cutout` (cut pixels neither draw, shade nor cast), `see_through` (laid farthest to nearest whatever the draw order; `Targets::through` names each pane and its share), `unlit`, corner colours.
- `transmission`, `thickness`, `attenuation`, `ior`: the frame behind is read where the bent ray leaves, the way through found on the mesh's tree; along rays it is followed exactly.
- Clear coat, sheen, iridescence, anisotropy and their pictures.

## Lights

- Suns, lamps and spots, a constant light from everywhere and emission.
- **Shadows by rays**: with a tree of each mesh (`Assets::trees`), a light reaches a surface only where a ray meets nothing, exact to the triangle.
- **Lamps with a size** (`Light::radius`): shadows with soft edges, rays spread over the ball; `Light::radiance` mirrors the lamp as a ball.
- **A picture of the surroundings** (`Environment::picture`, a `Surroundings` made once from an HDR picture): the picture, its blur at each roughness, the light falling on a matt surface and the mirrored shares, each one lookup. Its distance from the light followed way by way is measured by the tests. `behind` shows it where nothing is drawn.
- **Reflections**: with `reflection_rays`, a smooth surface mirrors the scene by rays; a surface rougher than `reflection_rough` shows nothing of it.
- **Open places**: `occlusion_rays` scales the light from everywhere by the share of rays that met nothing within reach.

![the yard lit by the sky, the sun and a lamp, followed along rays](../modules/mesh/media/yard-traced.png)

## Followed along rays

`traced(scene, view, assets, out, options, how)` is the reference of what the pass stands in for: per pixel `samples` rays, each surface's light and one more way followed `bounces` times, with the same pictures and layers. The same seed gives the same bits.

## Effects of the air and the lens

- **Fog**: colour, density and falloff with height, integrated exactly along the ray; `clear` and `into_background` fade into the backdrop.
- **Developing** (`Glow::show`, `Develop`): the light before the display's curve, with bloom (threshold, radius; `wide` as in a lens), vignette, grade, grain, exposure and tone (`filmic`, or Khronos' neutral), dither.

![a quay at night: lamps, a wet ground that throws them back, fog, glow](../modules/mesh/media/harbour.png)

## Frames gathered over time

`Options::jitter` samples beside a pixel's middle; `Temporal::resolve` mixes each pixel with the last result where its surface was, unless another instance was there.

![one frame's edges beside gathered frames'](../modules/mesh/media/edges.png)

## Asking the picture

| Call | Answers |
|---|---|
| `at(targets, x, y)` | instance, mesh, material, cluster, triangle, depth, normal |
| `pick(scene, view, assets, x, y, w, h)` | the same before anything is drawn, by a ray |
| `shown(targets, out)` | each instance that reached the frame, its pixels and their box |
| `Pass::last()` | draws, clusters and triangles drawn and left out, pixels |

## Not yet

Levels of detail and an optimiser's clusters; a frame's triangles are set up on one thread; a pixel drawn over is shaded again; a thing seen in a mirror mirrors nothing itself.
