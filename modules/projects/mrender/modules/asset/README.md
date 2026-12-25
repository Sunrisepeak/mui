# mrender.asset

glTF 2.0 brought in: meshes in clusters, materials, textures, instances and lights for the scene and the mesh pass, with a list of what was not carried.

```cpp
import mrender.asset;
namespace asset = mrender::asset;

const auto model = asset::gltf_file("lantern.glb");          // or asset::gltf(bytes): a .gltf's text or a .glb's bytes
if (!model) return fail(model.error());                      // "not a glTF document: its JSON does not parse"
asset::place(*model, world, {.mesh = first_mesh, .material = first_material});
for (const asset::Note& note : model->notes)                 // /materials/0/normalTexture: ...
    log(note.where, note.what, note.instead);
```

![AlphaBlendModeTest drawn from what was brought in](media/alpha-modes.png)

## What it offers

- `gltf`, `gltf_file`, `place`, `optimised`, `packed`.
- Stable ids from the file's places; the same bytes in give the same value out.
- Notes as data, each with a JSON pointer, in place of silent loss.

## Edges

- Animations and skins are read as numbers, not played (their owner is hanim).
- Draco and meshopt packing are not unpacked; a file that requires them is refused.
- Files are read only from the document's directory or through `Options::read`.

## Agent surface

Part of the frame's subject ([mrender.frame](../frame)).

| | |
|---|---|
| State | An instance by its id (its node and primitive); a material and a mesh by their place |
| Observation | `Imported` is data: counts, `triangles()`, `bounds()`, every note |
| Causes | A note's `where` is a JSON pointer; a refusal says what is wrong and, where there is one, the way on |
| Control | `gltf`, `gltf_file`, `place` (refused whole), `optimised` |

In depth: [docs/assets.md](../../docs/assets.md). Tests: `mcpp test -p mrender.asset`.
