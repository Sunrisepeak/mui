# mlibs.geom

The geometry the independent modules share (module `mlibs.geom`): points, sizes,
rectangles, insets, corner radii (with CSS fitting), colours (`#rrggbb` read and written, `Color::parse`, `hex_text`; CSS's
148 names, `css_color`: the one implementation), affine transforms,
normative edge-based pixel snapping, and neutral 2D path data. Standard library
only; value operations and path validation/reading are constexpr. Curve
flattening is compiled once in this library.

`PathVerb`, `PathView`, `MutablePathView` and `FillRule` are the common path
encoding. Renderer and raster public names alias these exact types, so their
boundary neither copies command arrays nor depends on matching enum ordinals.
`inspect_path` and `PathReader::make` preflight finite coordinates, operand
counts, contour starts and budgets, reporting the original command/point index.
The reader borrows arrays that must stay alive and unchanged; it allocates
nothing. A draw after `close` starts a new contour at the previous start.
These checks do not prove simplicity, winding compatibility or manifold topology.

`PathPolylines` and `flatten_path` hold the existing rasterizer's curve-to-chord
algorithm. It appends contours in the requested affine space, retains open/
closed flags and preserves the prior numeric operation order. This low-level
operation requires valid input and a finite positive tolerance; use the shared
validator at untrusted boundaries. Its existing 256-chord cap is an approximation
policy, not a guaranteed error bound at arbitrary scales. Certified adaptive
flattening of paths, generated-vertex provenance and 3D mesh conversion remain future work.

`ArcTable` (`:arc`) is a curve's length at even steps of its parameter, in the
plane or in space, and the parameter back from a length: what moves a thing
along a curve at the speed asked for (hanim's paths in the plane and in space).

`sample_curve` and `sample_function` (`:sample`) take a curve of the plane to a
polyline within a stated error: each chord split where the curve leaves it by more
than the tolerance at its probes (a quarter, 0.38, the middle, three quarters),
points gathered where it bends, broken where it is not finite or jumps (a pole,
a gap, a step). Double precision in a fixed order: the same points everywhere
(hanim.math's graphs).

`Delaunay` (`:delaunay`) joins points scattered over the plane by triangles and gives
a place among them as shares of the points about it: what is known at the points read
between them. The shares add to 1 and change without a jump; outside, the nearest place
on the points' edge; the points of one line are joined one after another.

`:edit` edits a path as a drawing program does (Meng Studio's vector tools, ED9). `anchors` reads each anchor with its
in and out handles and its kind (corner, smooth, symmetric); a quadratic is read as its cubic, and a closed contour's
return to its start is counted once. `move_anchor` moves an anchor with its handles. `move_handle` moves a handle and
turns the other opposite, or also gives it the same length. `insert_anchor` splits a segment at `t` by de Casteljau's
construction, in double, so the curve is unchanged to the floats' precision. `remove_anchor` joins the two segments
around an anchor from their outer handles. `set_anchor_kind` makes an anchor a corner or smooth. `pen` builds a path
from clicks and drags. `rectangle_path`, `ellipse_path`, `polygon_path` and `star_path` make shapes, the turns through
mlibs.math's deterministic sine and cosine. `top_left_starts` starts each closed contour at its top-left anchor.
`format_path_data` writes SVG path data that reads back to the same points.

Rendering, rasterization and text outlines consume this contract; Hanim's
`import_path` adapter captures its actual controls without polygonizing them.
Object identity/revision belongs to the source host. Source command indices do
not become persistent IDs by themselves. Geometry contains no player, renderer,
UI, device, logging or Agent transport dependency. Library/API consumers can
inspect the same typed data without a window.
## Regions

`:region` is a part of the plane by its exact edges: contours of lines, arcs and quadratic and cubic Béziers in doubles, each edge of a named part, a contour within another a hole in it whichever way it is drawn. `check` says what is wrong and what to do; `rectangle` (its edges "lower", "right", "upper", "left"), `disc`, `region_of` (a path's verbs, or contours as they are drawn, under either fill rule: they may cross themselves and one another) and `path_of` make and draw them; `area`, `centroid`, `length`, `radius` and `holds` measure them on the edges themselves (Green's theorem: closed for lines and arcs, Gauss's rule exact for Béziers' polynomials), so a circle's area is πr² to a double's figures. `point_at`, `direction_at`, `piece_of`, `meetings` (where two edges cross or touch) and `distance_between` are the edges as curves, for what builds on them. A region as text (`text_of`, `names_of`, `region_of(path, names)`) is SVG path data — M, L, A with rx = ry, Q, C, Z, absolute, the shortest digits that read back to the same double — with a name for each edge it draws beside it: the form documents and files of the modules above use. A whole circle is written as two halves and an arc near half or a whole turn in pieces (ends and a radius tell those middles badly), and reading joins neighbouring arcs of one circle and name again. Written, read and written is the same text; lines and Béziers come back bit for bit, arcs within 10⁻¹⁵ of the largest of the region's numbers (a short arc's middle, though not its curve, is told less well by its ends). `combine(first, second, how)` and `combine(regions, how)` — any number at once, for what their edges cost — (the same `Combine` names, no third party) work on the exact edges: every place two edges cross or touch is one place, each edge is cut there, a piece stays where the answer differs across it, and the pieces are walked into contours — an arc stays an arc, a part keeps its name (parts of one name are one), outlines go round counter-clockwise and holes clockwise. Two edges nearer than a ten thousand millionth of the drawing's size are one. tests/region_polygons_test.cpp holds 24,000 seeded cases (shared and overlapping edges, tangent circles, edges through corners, near-parallel lines, equal contours, touching holes, sizes 10⁻³ to 10⁴) to polygons combined by Clipper2 and to what the four ways must add up to, and 64 cases beside Skia's PathOps (a snapshot written by `tests/bench/competitors/js/pathops.mjs` with @napi-rs/canvas 1.1.0): the worst error of an area 1.3 × 10⁻⁷ of it for both, Skia's floats against 10⁻⁷ of the polygons' flattening. Two outlines of 200 cubics are combined in 0.25 ms at the median and 0.32 ms at worst (release, i9-13900K, 2026-12-23, loaded). `shape_of(region, thickness)` is the region as a `Shape` — a plate, or flat at thickness 0 — and `mesh_of(region, thickness, within)` the same to a length, for a file.

The plate's mesh, for a view: each edge is cut at halves of halves — finely where its bend or nearness asks and the view has it, closer and closer about the place nearest the eye on arcs and straight edges alike — the two faces are triangles between those cuts (a constrained Delaunay triangulation in doubles, which side of three places a fourth is on decided exactly), with further corners about the place under a near eye, and the walls stand on the sides of the faces that have nothing within across them, so the mesh is closed however it is cut. Held by tests/region_form_test.cpp: within 0.1 px of the plate at distances 10⁴ to 10⁻⁷ of its size (at most 6,224 triangles), a wall ten kilometres long within 1/64 px where a tenth of a millimetre of it fills the view; a mesh for a view 0.18 ms at the median and 0.69 ms at the 99th in a hundred, release, on the development machine (2026-12-23).

`:turned` is a region turned about the y axis (`turned(region)`, all of it on x ≥ 0): each edge sweeps a surface that is a part of the edge's name, what lies on the axis sweeps nothing. Each edge's surface is cut into blocks of up to 8 by 8 cells, halved only where the view has it, the eye faces it and its two bends together ask; a side two blocks or two edges share holds every corner either has there, so the mesh is closed. `capsule(radius, half_height)` and `cone(radius, height)` are its profiles. Held by tests/region_turned_test.cpp: a capsule within 0.1 px at distances 3 × 10⁴ to 3 × 10⁻⁷, at most 72,864 triangles; a mesh for a view 0.25–0.45 ms at the median and 7–13.5 ms at the 99th in a hundred (release, the development machine at load 70–97, 2026-12-23; a plate’s is 0.7 ms).

`:ribbon` is a line along points as wide at each as said, round at its ends, as one closed contour: `ribbon(along, halves, out)` gives it to anything with `move_to`, `line_to`, `cubic_to` and `close` — a trail, a way seen in depth. A half width of 0 at an end is a point there; a point nearer than 0.1 to the one before (in the points' units, meant as pixels) is passed over; fewer than two points are nothing.

## Three dimensions

| Partition | What it holds |
|---|---|
| `:solid` | `Box3` (empty as made, grown by points, `moved` by a matrix), `Sphere` and `sphere_of`, `Plane`, `Ray` and `meet` (a box, a sphere, a triangle; never behind where it starts), `Frustum::of(world_to_clip)` with `holds` — conservative: it never drops what is seen; a reversed perspective with no far plane has five planes |
| `:mesh` | `Mesh` (positions, optional normals, tangents, uvs, a second set of uvs, a colour at each corner, and what a skin bends it by — four joints and their weights a corner —, indices), `check`, `bounds`, `compute_normals`; `refit` (each cluster's bounds and cone again after its positions moved); the stored form `ClusteredMesh` (version 1): clusters of up to 124 triangles, each with a bounding sphere and the cone its triangles face within (`faces_away`), and the places a hierarchy of clusters fills later; `volume` (the space a closed mesh holds); shapes made by code — `box`, `sheet`, `sphere`, `cylinder` — with normals, tangents and uvs, closed bit for bit; `surface`: a graph y = f(x, z) over a grid, both sides, its normals from its triangles (a 3D plot's surface, §25.5 T5) |
| `:form` | `Shape`: what a view and whoever keeps a shape agree on, and all they do — `bounds()`, `drawn_for(asked, before)` (a mesh near enough to the shape for this view: `Asked` says where the eye is, how large a pixel, what the view holds) and `part_name(part)`. A mesh is one (`shape_of(mesh)`); so are the forms `box`, `sphere`, `cylinder`, `sheet`, kept as functions and cut where the view has them, by their own bend and the distance: within a tenth of a pixel at every distance from ten thousand times their size to a ten-millionth (measured: 0.089 at most), at most 67,694 triangles in a zoom onto a ball over a picture 1080 high, closed, the same mesh for the same view. A ball large in the picture has the poles of its cuts on the axis furthest from the way it is looked at, where a picture lies on it unchanged. Made for a view in 0.4 ms at the median, 2.3 at most (release). Corners are given from a middle near the eye, so a wall ten kilometres long is right to 0.00002 of a pixel where a tenth of a millimetre fills the view. A kernel of solids (NURBS, a tree of operations, a library in another process) would be another `Shape` and nothing here would change |
| `:combine` | `Combine::unite`, `subtract`, `intersect`, `exclude`: one set of names for regions of the plane and solids (the feature `boolean`) |
| `:stored` | A mesh in clusters as bytes — what a file holds: `stored(mesh)`, `read_stored(bytes)`. "OMSH", a version, a table of sections, the sections, little-endian; a section of a kind not known is passed over, so what is added later is a new kind and old readers read the rest; nothing in the bytes is trusted (every count and place checked, the mesh held to `check`, the clusters to holding the indices in order). The same mesh is the same bytes everywhere (pinned) |
| `:bvh` | `Bvh` (version 1): a tree of boxes over things that have boxes — `bvh_of` (boxes, or a mesh's triangles), `check`, `each_within` a region, `nearest` along a ray (what the caller's `meet_item` says of each thing), a mesh's `meet`. The same things make the same tree bit for bit (cut at the middle thing, by centre then by number), a query walks it in a stated order and allocates nothing; of two things as near, the lower number. `BvhBuild` makes the same tree a part at a time (`step(things)`: so many things looked at; `begin(boxes, options, room)` in the room of a tree no longer needed) — node for node the tree `bvh_of` makes, which is the same steps all at once — so a tree of many things is made over several frames, the same frames on every machine. The ray query is a capability of geometry (D-184): physics' sweeps, picking, lines of sight, sound's occlusion and a renderer's tracing stand on it. |
| `:walk` | `walk(ray, lattice, visit)`: a ray stepped through a lattice of cells, each cell it passes once and in order, with how far along it was entered and through which face — the same flat (one cell deep) and deep. A lattice is its own acceleration structure: light through a world of cells, a line of sight. From outside it enters where it meets the lattice; through an edge or a corner it steps one axis at a time, the lower first; it allocates nothing. |
| `:handle` | `on_axis(pointer_ray, origin, axis)`: where along a handle's axis the pointer's ray passes nearest (`along`, from the origin, in the axis's own direction; `gap`, how far the ray misses it; `sine`, how well the pointer sees it); `on_plane(ray, origin, first, second)`: where the ray crosses the plane the two directions span, as coordinates along them. Exact for whole-number cases, in double, the same on every machine. **Near parallel**: below `least_sine` (1e-3, about 0.057°, or the caller's own) the view is along the axis or in the plane and the answer is a refusal, `DragRefusal::parallel` — never a point that jumps away, never a NaN; a nearest point or crossing behind where the ray begins is `behind`; a ray or axis of no length, or a number that is not finite, is `degenerate`. A drag is the difference of two answers (`along` now less `along` at the press). |
| `:points` | Points in any number of dimensions and the nearest of them (`Neighbour`, equal distances in the order of the points): `NearestRuns` for points whose order is a way through them — the moments of a clip, a track of places — each run of 8 in its box and each eight of those in a larger one, a box no nearer than the worst kept passed over whole, the search begun where the caller thinks it near; `nearest_by_search`, the reference that measures every one. 10,684 points of 27 numbers, release: 14.7 µs at the median and 40.1 at p99, where the tree of the feature `nearest` takes 11.2 and 75.4 and every one 79.6 and 87.1 |

The feature `boolean` ([src/boolean](src/boolean), `import mlibs.geom.boolean;`): solids combined (`combine` with `Combine::unite`, `subtract`, `intersect`; `exclude` is refused, with what to do instead), their attributes carried, the same bytes everywhere — Manifold through its wrap, carried only by what asks for the feature.

The feature `nearest` ([src/nearest](src/nearest), `import mlibs.geom.nearest;`): the same question answered by a k-d tree, for points in no order — `NearestTree::build(points, dimensions)`, `nearest(query, out)` (the k nearest, nearest first, allocating nothing) and `within(query, radius)` (inclusive). Equal distances come in index order, so an answer equals a search of every point (`nearest_by_search`, the reference) whatever order the tree visited them in; the tree is built on one thread from the points alone, and `digest()` (its points, their order and each split) is pinned in the tests. nanoflann 2.1.1 through mwrap's wrap (at the collection's pull request until it is released). hanim's motion matching searches by `NearestRuns` instead: its points are clips' moments, in order, and what a frame feels is the longest search.

The feature `offset` ([src/offset](src/offset), `import mlibs.geom.offset;`): `offset(outline, distance, {join, ends, miter_limit})` grows or shrinks an outline (miter, round, bevel or square joins) or makes a line a band (closed, or open with butt, square or round ends). A curve moved sideways is no curve of its kind, so the outline is cut into chords first, within a tolerance, and moved on an integer grid by Clipper2 2.0.1 through mwrap: the same outline gives the same bytes.

Conventions are `mlibs.math`'s: right-handed, +Y up, triangles counter-clockwise seen from their front, depth 0 … 1. `clustered` cuts triangles in the order they are in, or by the sizes it is given: an optimiser that has put near triangles together (`mrender.asset`'s `optimised`, over meshoptimizer) names the runs, and the bounds and cones are worked out here all the same — a cluster is the same thing whoever cut it.
