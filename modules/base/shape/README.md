# mlibs.shape — a part drawn flat and given a thickness: a constrained sketch, combined regions, a plate with named faces

The smallest real use of the contracts a kernel of solids would use later (D-417, D-418), and useful as it is: plates with holes, washers, brackets, to cut or print. Lines and arcs stay lines and arcs from the sketch to the file, in doubles; regions, their combining, the plate's mesh and its names are [mlibs.geom](../geom)'s.

```cpp
import mlibs.shape;
namespace shape = mlibs::shape;
namespace geom = mlibs::geom;

shape::Sketch outline;                                    // points, lines, arcs and circles, by number
const auto a = outline.point({0, 0}), b = outline.point({100, 1}), c = outline.point({101, 70}), d = outline.point({1, 69});
const auto front = outline.line(a, b, "front"), right = outline.line(b, c, "right"), back = outline.line(c, d, "back"), left = outline.line(d, a, "left");
outline.constrain(shape::Relation::horizontal, front), outline.constrain(shape::Relation::horizontal, back);
outline.constrain(shape::Relation::vertical, right), outline.constrain(shape::Relation::vertical, left);
outline.constrain(shape::Relation::fixed, a);             // a corner held: sized, nothing can move
outline.dimension(shape::Relation::distance, "width", a, b), outline.dimension(shape::Relation::distance, "height", a, d);

shape::Steps steps{.steps = {{outline}, {geom::disc({20, 20}, 4, "hole"), geom::Combine::subtract}}, .thickness = 6};
steps.set("width", 120), steps.set("height", 80);
const auto part = shape::evaluate(steps);                 // or why not, and which constraints contradict
shape::volume(*part);                                     // closed form; area, centroid, radius, middle, distance
part->shape();                                            // geom::Shape: a view asks it for its mesh
shape::stl(*part, 0.01);                                  // binary STL; shape::svg and shape::dxf of the outline
```

| Part | What |
|---|---|
| `Sketch` | Points, lines, arcs (middle, start, end, which way) and circles by numbers that are never given twice, with names; constraints coincident, horizontal, vertical, parallel, equal, tangent, distance (points; point–line), radius, angle, fixed (a point, or a line's ends, held where drawn); named parameters a dimension refers to |
| `solve(sketch, from)` | Each constraint as equations in the points' places and circles' radii, their slopes exact; what no constraint joins solved apart; damped steps of least length, then toward the places drawn, from the drawn places or the last answer (`from`). Where one start does not get there, further starts about the drawn places at set distances, some with a tangency or a distance from a line taken the other side (`Effort`). Says: solved, to 10⁻¹⁰ of the sketch's size, with how many ways it can still move and the points and circles that can; or, only where every start settles short, a smallest set of constraints that cannot all hold, by number; or that it was not reached, naming the element furthest off. + − × ÷ √ and `det::` only: the same bits |
| `region_of(sketch)` | The outlines the lines, arcs and circles go round: an open chain or a point where three edges meet is refused with what to do |
| `Steps`, `evaluate` | One list: each a sketch or a region, combined (`unite`, `subtract`, `intersect`, `exclude`) with what came before (a run of steps of one kind in one combining, so many holes cost what their edges do); parameters for all sketches; a thickness (0: flat). A part's faces are "top", "bottom" and one for each element's name (or "line-3", "circle-5", behind its step's name), so a face stays the same face when a dimension changes |
| Measures | On the exact edges: `area`, `volume`, `centroid`, `radius` and `middle` of a round face, `distance` between two faces |
| `stl`, `svg`, `dxf` | Binary STL to a tolerance; SVG whose path data is the region's own (`geom::text_of`), sized in millimetres; DXF `LINE`, `ARC`, `CIRCLE` and, for curves, `LWPOLYLINE`, a layer for each part |

Cases: [sketch_test](tests/sketch_test.cpp), [part_test](tests/part_test.cpp), [exchange_test](tests/exchange_test.cpp) (each file read back).

## Experimental (release 0.1, D-199)

- **Target**: a parametric part as a program's own data — the same from a sketch to a plate to a file, its faces named for a person and an agent to point at — and the contracts (`geom::Shape`, names, regions, steps) that a kernel of solids is later given to.
- **Now**: the library above, headless; a sketch of 52 elements under 100 constraints solved as it is dragged in 0.23 ms (release, 2026-12-23, the development machine under other builds, each drag the best of three); areas and volumes to 10⁻⁹ of their closed forms.
- **Gap**: no reference dimension (one measured and shown, not solved for). Meng Studio's parts ([mstudio.part](../../projects/mstudio/modules/part)) keep these as `part@1` documents, with an operation catalog and a viewport that picks faces by name.
- **Limits**: one thickness for the whole part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings (a kernel's, to come through `geom::Shape`); sketches draw lines, arcs and circles, Béziers come only as regions; a conflict is found by leaving constraints out in turn, so naming it takes several solves for each constraint of the part; that constraints cannot all hold is told by the solves not getting there from any of their starts, not proved.
- **Graduation to preview**: a second consumer besides Meng Studio's parts, and reference dimensions.

```sh
mcpp test -p mlibs.shape
```
