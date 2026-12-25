# glTF import

Package [mrender.asset](../modules/asset): a glTF 2.0 document (`.gltf` or `.glb`) as what the scene and the mesh pass are given, with a list of what was not carried.

```cpp
import mrender.asset;
namespace asset = mrender::asset;

const auto model = asset::gltf_file("lantern.glb");          // or asset::gltf(bytes)
if (!model) return fail(model.error());                      // "not a glTF document: its JSON does not parse"
asset::place(*model, world, {.mesh = first_mesh, .material = first_material});
for (const asset::Note& note : model->notes)                 // where (a JSON pointer), what, instead
    log(note.where, note.what, note.instead);
```

## What is made

- **Meshes** in clusters, one a primitive (`mlibs.geom`'s `ClusteredMesh`: positions, normals, tangents, texture coordinates, indices; triangles, strips and fans), with `KHR_mesh_quantization`.
- **Materials** with glTF's defaults: base colour, roughness, metal and emission with their pictures (base, metal-roughness, normal, occlusion, emission), emissive strength, transmission, volume, ior, specular, clear coat, sheen, anisotropy, iridescence, unlit, two-sided, alpha modes, texture transforms, a second coordinate set and corner colours.
- **Pictures**: PNG, JPEG, WebP (`EXT_texture_webp`) and KTX2 (`KHR_texture_basisu`), in a buffer, as base64 or in a file beside the document. `Options::blocks` keeps a KTX2 picture as a device's blocks.
- **Instances** for each primitive of each node, and `KHR_lights_punctual` lights.
- **Ids** are the file's places: an instance is `base + (node + 1) * 65536 + primitive + 1`, a light `base + node + 1`, the same in every run. `Options::base` keeps two documents apart; `Imported::placed` names each.
- **What moves**, as numbers: nodes, skins (joints, inverse binds) and animations (linear, step, cubic). They are read and not played: [hanim.skeleton](https://github.com/Sunrisepeak/hanim) makes skeletons and clips. A skinned mesh keeps its joints and weights and is posed by `mrender.mesh`'s `bend`; morph targets are kept and morphed by `morph`.
- **Ordered for drawing**: `optimised(mesh)` orders triangles for a vertex cache and cuts clusters of up to 124 that lie together and face alike.
- **Smaller files**: `packed` makes one `.glb` of a body and the named clips of files with the same skeleton, keeping each source's name, hash, author and licence.

## Notes and refusals

What is in the document and not in what was made is a `Note`, never dropped in silence: its place (a JSON pointer), what it is and what was done instead. The notes include specular and sheen-roughness pictures, specular-glossiness, diffuse transmission and dispersion, a third coordinate set, points and lines, cameras, pictures of another format, and Draco and meshopt packing.

What cannot be read is refused and nothing is made: JSON that does not parse, a number naming what is not there, accessors past their buffers, a missing file beside the document, a document that requires Draco or meshopt. The parser's validation runs first, then `mlibs.geom`'s `check` on every mesh. Files are read from the document's directory only, or through `Options::read`.

## Measured

Khronos' sample models read from their `.glb` in a debug build (2026-11-14):

| Model | Triangles | Clusters | Instances | Notes |
|---|---|---|---|---|
| Box | 12 | 1 | 1 | none |
| BoxTextured | 12 | 1 | 1 | none |
| Duck | 4,212 | 35 | 1 | a camera |
| Fox | 576 | 7 | 1 | a skin, its bones and weights, 3 animations; no normals (worked out) |
| Avocado | 682 | 6 | 1 | none (3 textures) |
| Lantern | 5,394 | 46 | 3 | none (4 textures) |
| AntiqueCamera | 20,066 | 167 | 2 | none (6 textures) |
| DamagedHelmet | 15,452 | 130 | 1 | none (5 textures, each a JPEG) |
| AlphaBlendModeTest | 61 | 9 | 6 | none (5 textures) |
| FlightHelmet (its KTX2 variant) | 94,722 | 782 | 6 | one `KHR_materials_*` model (15 textures, each a KTX2 file: ETC1S and UASTC) |

## Parsers

Parsing is cgltf and ordering meshoptimizer, each through its module wrap ([cgltf-m](https://github.com/mcpplibs/cgltf-m), [meshoptimizer-m](https://github.com/mcpplibs/meshoptimizer-m)), each named in one native unit (`src/native`). Pictures are `mlibs.image`'s.

![AlphaBlendModeTest drawn from what was brought in](../modules/asset/media/alpha-modes.png)

| | | |
|---|---|---|
| ![Lantern](../modules/asset/media/lantern.png) | ![AntiqueCamera](../modules/asset/media/antique-camera.png) | ![DamagedHelmet](../modules/asset/media/damaged-helmet.png) |

![FlightHelmet with KTX2 textures](../modules/asset/media/flight-helmet.png)

How the pictures compare with model-viewer: [fidelity.md](fidelity.md).
