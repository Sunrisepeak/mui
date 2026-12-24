# omui.ui.manipulate

Boxes moved, resized, aligned and chosen by hand: handles, snapping to the edges and centres of the boxes about them with the guides it meets, align and distribute, a marquee; every gesture one action of the person's (`manipulator`, and the arithmetic alone as `manipulate::`). Points with a value each, painted by a round brush (`point_brush`). A window's areas carried by their heads to another place (`dock_area`).

```cpp
import omui.ui.manipulate;

// Over a preview: the boxes of what it shows, a page to snap to, an 8-unit grid.
Element over = manipulator({.id = "stage", .items = boxes, .frame = page, .grid_x = 8, .grid_y = 8});
over.on("edited", [](const Value& v) { use(v.get("changes")); });  // [{ id, x, y, width, height }]

// Or the arithmetic by itself, for boxes drawn some other way.
auto targets = omui::manipulate::Targets::of(others, &page);
auto snapped = omui::manipulate::snap_move({x + dx, y + dy, w, h}, targets, 6);  // .box, .guides

// Points that hold a value from 0 to 1 (a bone's weight on a mesh): a stroke handed out whole.
Element weights = point_brush({.id = "weights", .points = points, .radius = 12, .triangles = triangles});
weights.on("painted", [](const Value& v) { paint(v.get("stroke"), v.get("radius"), v.get("strength"), v.get("erase")); });
```

**Why a package of its own (D-99).** The closure it keeps out: `omui.ui.base`'s, which every application carries. Meng Studio's direct manipulation over a preview and omui's own design mode both draw their handles with it, and an application that edits no boxes does not.

- **The model.** `manipulate::Item` is {id, name, box, locked}; `Box` is x, y, width, height in the node's own units. The arithmetic (`omui.ui.manipulate:geometry`) is `handle_point`, `edges_of`, `resize` (a corner keeps its proportions with `keep_ratio`, `from_centre` mirrors the opposite edges, a box dragged past the other side flips and is never below `min_width`, `min_height`), `Targets::of` (the edges and centres of other items, a frame's, guides, a grid), `snap_move` and `snap_resize` (the nearest line within `distance` on each axis, then the grid; the `Guide`s of the lines the box now lies on, drawn from the box to the item the line came from), `align`, `distribute`, `inside` and `between`.
- **Its units.** Boxes, the frame, the guides and the grid are in the node's units, or, with `fit: { width, height }`, in a picture's of that size as a preview shows it: whole, fitted and centred in the node, or, with `scale`, `x` and `y` too, nearer, that point of it at the node's middle (Meng Studio's direct manipulation over its preview); the snapping distance stays in the node's pixels.
- **What it shows.** Over the picture, nothing of the boxes themselves: a faint outline on each (`outlines`), a lighter accent one on the box under the pointer, a strong one with the handles on the chosen, the union of several with no handles, the frame's outline, the guides across the node and those a snap meets, the marquee while it is dragged. Locked boxes have a dashed outline.
- **A person edits it.**
  - A press on a box chooses it (Shift adds or takes it out) and a drag moves it and the rest of the choice; a press on a handle of the one chosen box resizes it (Shift: proportions kept, Alt: about the centre); a press on the background and a drag is a marquee, choosing what it touches (`marquee: contain`: what it encloses), Shift adding to the choice.
  - Boxes meet other boxes' edges and centres, the frame's, the guides and the grid within `snap_distance`, with the guides drawn; Ctrl (Cmd on Apple platforms) held, or `snap` false: free. Shift while moving locks the axis.
  - **The keyboard.** The arrows move the choice by 1 (by the grid when there is one), Shift tenfold; Tab and Shift+Tab choose the next and the previous box alone; Ctrl+A chooses all; Escape ends a gesture under way, else chooses nothing.
  - A drag, a nudge, an align is one `perform` of `transform`: one entry of the window's history, and undone it puts back the very numbers it replaced. An editor that must claim what a person drags listens for `grab` and `released`; the boxes' preview rides `changing`.
- **An agent edits it** through the same actions (`transform`, `move_by`, `set_bounds`, `resize`, `align`, `distribute`, `select`, `select_all`, `select_in`, `next_item`, `previous_item`, `deselect`), on the node, or as an item: every box (`<id>/<box>`) is a node of its own with its bounds, `select`, `nudge`, `move_to` and `set_bounds`.
- **No document, no history, no animation.** It holds the boxes its `items` property gives it and writes the edited ones back; the history is the window's (S-12). It draws state only: how a handle or a guide appears is the style's motion.

## The dock area

`dock_area` wraps one area of a window: a head at its top (`handle` high) and what it shows. A person drags the head, or a tab in it, onto another dock area: that one shows its five places — its head or its middle among its tabs, else its left, right, top or bottom half — and the one under the pointer filled. Let go, the area dragged from says `docked {from, onto, side}` (`from`: the path of the node pressed, so a tab is known from the area whole); `dock` says the same for an agent. It arranges nothing: the layout is its owner's (Meng Studio asks the workbench's `area.move`). A press that does not travel is a press: the head's buttons and tabs do what they did. Escape lets go of nothing.

## The point brush

`point_brush` shows points that each hold a value from 0 to 1 — a bone's weight on a mesh's vertices, a mask, a density — with the triangles between them shaded by it and lines for orientation (a rig's bones), and paints them by a round brush.

- **A stroke counts each point once**, by the distance from the point to the stroke's line: nearer than the radius it takes strength × (1 − distance / radius) of what it lacks, or, erasing, of what it has. A stroke heard as 25 places and as 2 leaves the same values, so what a person paints does not depend on the frame rate or the mouse; dabs that add up, as a paint program's do, depend on both. The places a straight line passes within a fiftieth of the radius of are left out of what is handed out.
- **It holds no values of its own.** While a stroke is drawn, the values it would leave are shown; when the hand lets go, `painted` hands out the stroke and the brush, and who holds the values answers with new `points`. Escape leaves the stroke.
- **The keyboard.** The arrows move the brush by a quarter of its radius (all of it with Shift), Space or Enter paints there, `[` and `]` change its size. Alt held as a stroke begins draws it the other way.
- **An agent** paints through places (`stroke`), sets the brush (`set_brush`, with its inverse), moves it and paints there (`move_brush`, `dab`). The node's value is how many points there are, how many are above 0 and where the brush is. A point says its value by its colour and by how much of it is filled.
- **What it cannot do.** Pressure from a pen; a falloff other than an even one; a picture under the points (the caller stacks one).

## Agent surface

The part of the manipulator an agent reaches (the package is `agent = { part = "omui.agent" }`: the application's interface is its subject).

- **Subject and addresses.** The node `<id>` (role `canvas`) and a node for each box, `<id>/<box id>` (the box's own id: letters, digits, `_`, `-`, `.`). The `selected` property holds the ids.
- **Observation.** The node's value is the boxes as data (`items`) and the chosen ids; its description names an `items` that did not read, with the place. A box's value is its bounds {x, y, width, height}, its state whether it is chosen or locked; each is placed where it is.
- **Operations and effects.** All `reversible`; the edits (`transform`, `move_by`, `set_bounds`, `resize`, `align`, `distribute`) each give an inverse `transform` into the window's history; choosing (`select`, `select_all`, `select_in`, `next_item`, `previous_item`, `deselect`) gives none. A locked box refuses an edit, naming it; `distribute` of fewer than three boxes that can move says how many there are.
- **Causes.** A gesture is one `perform` of the person's, an agent's request is the agent's action: the journal tells which; `edited` carries what was made and the boxes that changed, `grab` and `released` bracket a gesture so an editor can claim for the person.
- **Preview and time.** `changing` carries the boxes a gesture would make, one a frame at most; a dry run of an action states what it would make; nothing here depends on time.
- **Budgets and tiers.** Drawing is a few commands for each box and a handful for the chrome; snapping is a scan of the other boxes' nine lines, so a drag step costs the box count. No frame budget is measured for it yet (the plan's evidence for OM5 is the snapping and alignment cases; a bench with a thousand boxes belongs to the integration in Meng Studio's ED3).
- **What it cannot do.** Rotate or skew a box; resize several at once (the union has no handles: `resize` takes the one); equal-spacing guides (the gap between three boxes shown as the snap meets it); snap to a box's inner padding, a baseline or a pixel grid of the picture it overlays.

Tests (`mcpp test -p omui.ui.manipulate`):
- the arithmetic: handles, resize with ratio, centre and flipping; snapping to boxes, the frame, guides and the grid with the guides it reports; align and distribute; the marquee;
- an agent's edits, each undone and redone to the very boxes;
- a person's drags, resizes, marquee and keys, each gesture one entry of the history;
- the screen reader's reading of the boxes;
- the picture pinned;
- the point brush: its arithmetic, a stroke heard often and seldom, the keys, an agent's strokes, what a reader hears, its picture.
