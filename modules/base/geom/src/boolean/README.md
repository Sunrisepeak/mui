# mlibs.geom.boolean (the feature `boolean` of mlibs.geom)

Solids combined: two closed meshes joined, one cut from the other, or what they share; a closed mesh again, with the normals, tangents and texture coordinates both carry, the same bytes on every machine.

```cpp
import mlibs.geom.boolean;
namespace geom = mlibs::geom;

const geom::Mesh block = geom::box({1, 1, 1});
const auto drilled = geom::combine(block, geom::cylinder(0.5f, 4, 48), geom::Combine::subtract);   // the block with a hole through it
if (!drilled) return fail(drilled.error());                              // "the second is not a solid: it is not closed, …"
```

| | |
|---|---|
| What goes in | Two solids: closed, each edge shared by two triangles, fronts outward. Corners that are one place are joined first. `closed(mesh)` says whether one is, and why not |
| What comes out | A solid again, so it can be combined again, measured (`geom::volume`), put in clusters and drawn. Nothing left: a mesh of no triangles |
| Attributes | Those both meshes have are carried; where two surfaces meet, each has its own corners there |
| Refusals | Which of the two and what is wrong: not a mesh, or not a solid; `exclude` is refused with what to do instead |

The combining is Manifold's (through its module wrap [mcpplibs/manifold-m](https://github.com/mcpplibs/manifold-m), one thread, no contraction); the corners and triangles are put in an order that is the result's own, so it is the same on every standard library (a pinned result holds on GCC and LLVM).

## Agent surface

A library of pure functions: no state, no clock. A result is a `Mesh` (its counts, `volume`, `bounds`, `closed`); a refusal names the mesh and what is wrong; `combine` is the operation; the same meshes in give the same bytes out.

`tests/boolean_test.cpp` has boxes joined, cut and shared, a bored block, refusals and pinned bytes.
