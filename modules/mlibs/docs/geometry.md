# Geometry

[`mlibs.geom`](../../base/geom) is the geometry every module shares. The standard library only; value operations and path validation are constexpr. Conventions are `mlibs.math`'s: right-handed, +Y up, triangles counter-clockwise seen from their front, depth 0 … 1. It holds no player, renderer, UI, device, logging or agent transport. Objects get their identity and revision from their owner; a source command index does not become a persistent id by itself.

## Two dimensions

- **Values**: points, sizes, rectangles, insets, corner radii (CSS fitting), colours (`#rrggbb` and CSS's 148 names, one implementation), affine transforms, edge-based pixel snapping.
- **Paths** (`PathVerb`, `PathView`, `FillRule`) are the one encoding: renderer and raster names alias these types. `inspect_path` and `PathReader::make` check finite coordinates, operand counts, contour starts and budgets and report the command and point index; a draw after `close` starts a new contour at the previous start. They do not prove simplicity or manifold topology. `flatten_path` is the rasterizer's curve-to-chord algorithm, with a cap of 256 chords a curve: an approximation policy, not an error bound at every scale.
- **Curves**: `ArcTable` (length along a curve and back, plane or space); `sample_curve` and `sample_function` (a polyline within a stated error, broken at poles, gaps and steps, the same points everywhere); `Delaunay` (shares of the nearest points among scattered ones, continuous, 1 in total).
- **Editing** (`:edit`): anchors with handles and kinds, moving anchors and handles, splitting and removing by de Casteljau in double, `pen`, shape paths, `format_path_data` that reads back to the same points.

## Regions

`:region` is a part of the plane by its exact edges: contours of lines, arcs and quadratic and cubic Béziers in doubles, each edge of a named part; a contour within another is a hole. `check` says what is wrong and what to do; `area`, `centroid`, `length`, `radius` and `holds` measure on the edges (Green's theorem, closed for lines and arcs, Gauss's rule exact for Béziers). As text a region is SVG path data with the shortest digits that read back to the same double and a name for each edge; written, read and written is the same text.

`combine` works on the exact edges, any number of regions at once: crossings and touches are one place, edges are cut there, a piece stays where the answer differs across it, and pieces are walked into contours, so an arc stays an arc and parts keep names. Edges nearer than 10⁻¹⁰ of the drawing's size are one. The tests hold 24,000 seeded cases to Clipper2's polygons and 64 to Skia's PathOps (the worst area error 1.3 × 10⁻⁷ for both); two outlines of 200 cubics combine in 0.25 ms at the median and 0.32 ms at worst (release, i9-13900K, loaded).

`shape_of(region, thickness)` is the region as a `Shape`, a plate or flat at thickness 0; `mesh_of(region, thickness, within)` the same to a length. Edges are cut at halves of halves where the view asks, faces are a constrained Delaunay triangulation in doubles with exact predicates, and walls stand on the sides with nothing within, so a mesh is closed however it is cut: within 0.1 px at distances from 10⁴ to 10⁻⁷ of the plate's size (at most 6,224 triangles); a mesh for a view 0.18 ms at the median and 0.69 ms at the 99th in a hundred (release).

`:turned` is a region turned about the y axis; `capsule` and `cone` are its profiles (within 0.1 px at distances 3 × 10⁴ to 3 × 10⁻⁷, at most 72,864 triangles; 0.25–0.45 ms at the median and 7–13.5 ms at the 99th, release, under load). `:ribbon` is a line along points, as wide at each as said, as one closed contour.

## Three dimensions

| Partition | What it holds |
|---|---|
| `:solid` | `Box3`, `Sphere`, `Plane`, `Ray` with `meet`, and `Frustum::of(world_to_clip)`, conservative: it never drops what is seen |
| `:mesh` | `Mesh` (positions, normals, tangents, two uv sets, colours, skinning), `check`, `bounds`, `compute_normals`, `ClusteredMesh` (clusters of up to 124 triangles with bounding sphere and normal cone), `volume`, `box`, `sheet`, `sphere`, `cylinder`, `surface` of a graph y = f(x, z) |
| `:form` | `Shape`: `bounds`, `drawn_for(view)` and `part_name`; meshes and the forms box, sphere, cylinder and sheet kept as functions and cut where the view has them |
| `:stored` | a clustered mesh as bytes (`OMSH`: version, a table of sections, little-endian); unknown sections are passed over, nothing is trusted, the same mesh is the same bytes |
| `:bvh` | `Bvh`: a tree of boxes, built at once or a part at a time, `nearest` along a ray and `each_within`; the same things make the same tree |
| `:walk` | a ray stepped through a lattice of cells, each once and in order, allocating nothing |
| `:handle` | `on_axis` and `on_plane` for dragging: exact for whole numbers, refused near parallel (`DragRefusal`), never a jump or a NaN |
| `:points` | `NearestRuns` for points in order (a clip's moments), `nearest_by_search` as reference |
| `:combine` | `unite`, `subtract`, `intersect`, `exclude`: one set of names for regions and solids |

`Shape` is what a view and whoever keeps a shape agree on: a mesh near enough to the shape for this view, and names that a view's change does not move. A kernel of solids would be another `Shape` and nothing else would change. The forms are within 0.089 px at most from 10⁴ times their size to 10⁻⁷ of it, at most 67,694 triangles in a zoom onto a ball at 1080 lines, a view in 0.4 ms at the median and 2.3 at most (release).

`:points` at 10,684 points of 27 numbers: `NearestRuns` 14.7 µs at the median and 40.1 at p99, the k-d tree 11.2 and 75.4, every point 79.6 and 87.1.

## Features

| Feature | Module | What |
|---|---|---|
| `boolean` | `mlibs.geom.boolean` | closed meshes combined with Manifold: the result is closed, its attributes carried, the same bytes on every machine (corners and triangles put in the result's own order); `exclude` is refused |
| `nearest` | `mlibs.geom.nearest` | a k-d tree (nanoflann): the k nearest and those within a radius, equal distances in index order; `digest()` is pinned |
| `offset` | `mlibs.geom.offset` | grow or shrink an outline or band a line (miter, round, bevel, square; Clipper2): curves cut into chords within a tolerance first |

Design of the mesh combine: a result is a value with one form, so it can be a key or a pinned test, which the library alone does not give; its attributes ride through the cut as vertex properties. Not offered: hulls, offsets, level sets and 2D outlines of solids.
