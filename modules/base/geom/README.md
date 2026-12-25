# mlibs.geom

The geometry every module shares: 2D values and paths, exact regions, 3D bounds, meshes and shapes a view cuts for itself.

```cpp
import mlibs.geom;
namespace geom = mlibs::geom;

const auto plate = geom::rectangle({0, 0}, {100, 60});
const auto holed = geom::combine(plate, geom::disc({20, 20}, 4, "hole"), geom::Combine::subtract);   // std::expected
```

| | |
|---|---|
| Plane | points, rectangles, colours, affine transforms, pixel snapping, path data (the one encoding), arc tables, sampled curves, Delaunay shares, path editing |
| Regions | contours of lines, arcs and Béziers in doubles: measured on the edges, combined exactly, written as SVG path data, turned into solids of revolution and ribbons |
| Space | boxes, rays, frusta, clustered meshes and their stored form, `Shape`, a BVH, lattice walks, drag handles, nearest points |
| Features | `boolean` ([src/boolean](src/boolean)), `nearest` ([src/nearest](src/nearest)), `offset` ([src/offset](src/offset)) |

Right-handed, +Y up, depth 0 … 1. The standard library only; no renderer, UI or device. `flatten_path` caps a curve at 256 chords: an approximation, not an error bound at every scale.

Details and measurements: [geometry](../../mlibs/docs/geometry.md). Test: `mcpp test -p mlibs.geom`.
