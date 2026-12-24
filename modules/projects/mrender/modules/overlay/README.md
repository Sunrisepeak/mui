# mrender.overlay

What an editor lays over a 3D scene's picture: the grid of the ground, the handles that move, turn or scale what is selected, the outline that says what is (the plan's MR6). It draws nothing and owns no device: each overlay is *described* as commands of a [mrender.display](../../src/display) list, in the picture's pixels, so the CPU reference and the device draw it alike and `frame.at` answers it by node.

```cpp
import mrender.overlay;
namespace ov = mrender::overlay;

mrender::DisplayList list;                       // the scene's picture first (a draw_image of the mesh pass's colour) …
ov::grid(list, view, {width, height}, {.origin = {0, -1, 0}, .spacing = 1}, ov::Depth{width, height, targets.depth});
ov::outline(list, view, {width, height}, silhouette, {.colour = amber, .behind = 0.3f}, depth, ov::outline_node(id));   // closed ways: mlibs.geom's rims_of
ov::Manipulator manipulator{.at = math::translation(selected_at), .tool = ov::Tool::translate, .size = 96};
ov::Gizmo gizmo;  ov::layout(gizmo, manipulator, view, {width, height});
ov::draw(list, gizmo, manipulator);              // … then what goes on it; each handle is a node (handle_node)
const ov::Handle under = ov::pick(gizmo, pointer);   // none, x, y, z, xy, yz, zx, free
```

| | |
|---|---|
| **The grid** | `grid`: lines every `spacing` in the plane through `origin` whose normal is `up`, `half_cells` each side, every `major_every`-th stronger, the two through the origin coloured as their axes; each line in eight pieces whose alpha fades with the distance of its middle from the eye (to nothing at `reach`). One node, `grid_node` |
| **The grid as pixels** | `paint_grid(rgba, width, height, view, grid, depth)`: the grid laid over a picture by what each pixel of the ground is — its own ray against the plane, the distance in pixels to the nearest line of each direction (the ground's change from this pixel to the next), the fade with the distance from the eye, and the depth hiding it (`Depth::hides`; a pixel of the far end hides nothing). No list, no stroke: a picture of a scene at any size costs a pass over its pixels, not a few hundred strokes. The reference of [mrender.overlay.gpu](gpu), which draws it on a device by the same arithmetic; `tests/overlay_test.cpp` holds that it lies on the floor, is hidden by what is nearer and writes nothing else |
| **Outlines** | `outline`: closed ways through the world as one line — round what is chosen, by its silhouette (the rim of the triangles that face the eye, `mlibs.geom`'s `rims_of`) or round one of its faces —, whole where it is seen and by `LineStyle::behind` where something nearer stands. It comes from the mesh that is drawn, not from its pixels, so it is as smooth and as exact as the picture at every distance: a ball's is its circle to 0.02 of a pixel's share on average. The node `outline_node(id)` |
| **Handles** | `layout` + `draw` of a `Manipulator`. *Translate*: three arrows, three planes (`xy`, `yz`, `zx`) and a centre square (`free`). *Rotate*: three rings, the half away from the camera fainter. *Scale*: three lines ending in a cube, and the centre. They keep their size on the screen (`size` pixels from the middle to a tip: `world_length`, whatever the distance) and are along the world's axes or the object's own (`local`). A handle is a node (`handle_node`): the object-id buffer names the handle drawn at a pixel, and `handle_of_node` reads it back. The hovered one is lighter, the one being dragged is yellow |
| **Picking** | `pick(gizmo, pointer, reach)`: the handle under the pointer — the nearest part within `reach` pixels (6), a plane inside its quad; a plane seen edge-on (less than 16 pixels across) is no handle. The pointer's ray is `omui.ui.viewport`'s; its projection onto an axis or a plane is `mlibs.geom`'s `on_axis` and `on_plane` |
| **What hides what** | With the pass's depth (`Depth`: width, height, the values, `reversed`) a grid line is not drawn where a nearer surface stands and an outline is dimmer there (`LineStyle::behind`; 0: not drawn). A line ends `half its width + 3` pixels short of the surface that hides it — the sampling's step, the depth's tolerance beside a silhouette and the antialiasing would else lie over it. Handles are always on top |
| **The invariant** | Over the scene's picture the overlay changes **no pixel it does not cover**: every pixel outside the overlay's own coverage is the scene's, byte for byte (`tests/overlay_test.cpp`: 13,200 of 57,600 pixels covered, none outside changed) — on the CPU reference, on lavapipe and on the machine's own GPU (an RTX 4080), where the device's bytes equal the reference's (worst difference 0 of 255) |

**Why a package of its own.** The scene's closure rule has no display list and the display list's no scene (lint `closure`); an overlay needs both, and only an editor does.

## Agent surface

| | |
|---|---|
| State and addresses | A handle is one of `x y z xy yz zx free`, its node `handle_node(handle)`; the grid `grid_node`; an outline `outline_node(instance id)` |
| Observation | `layout` fills a `Gizmo`: where each part is on the picture (points, facing), the length of an axis in the world; `pick` says which handle is at a point; `project` and `world_length` say where a world point is and how large a pixel is there |
| Causes | `frame.at` on a pixel names the node, so a pixel of the interface traces back to the handle or outline that drew it |
| Control | None of its own: a list is built, not edited. What a handle does is the viewport's action |
| Time | A pure function of the view, the manipulator and the depth: the same list (`DisplayList::hash`) for the same arguments |
| Not here | Pixels (a renderer's), the pointer's ray and the drag (`omui.ui.viewport`, `mlibs.geom`), what is selected |

```sh
mcpp test -p mrender.overlay
```
