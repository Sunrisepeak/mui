# Editing on a surface

**Why a package of its own.** The closure it keeps out: `omui.ui.base`'s, which every application carries. Meng Studio's direct manipulation over a preview and omui's own design mode both draw their handles with it, and an application that edits no boxes does not.

- **The model.** `manipulate::Item` is {id, name, box, locked}; `Box` is x, y, width, height in the node's own units. The arithmetic (`omui.ui.manipulate:geometry`) is `handle_point`, `edges_of`, `resize` (a corner keeps its proportions with `keep_ratio`, `from_centre` mirrors the opposite edges, a box dragged past the other side flips and is never below `min_width`, `min_height`), `Targets::of` (the edges and centres of other items, a frame's, guides, a grid), `snap_move` and `snap_resize` (the nearest line within `distance` on each axis, then the grid; the `Guide`s of the lines the box now lies on, drawn from the box to the item the line came from), `align`, `distribute`, `inside` and `between`.
- **Its units.** Boxes, the frame, the guides and the grid are in the node's units, or, with `fit: { width, height }`, in a picture's of that size as a preview shows it: whole, fitted and centred in the node, or, with `scale`, `x` and `y` too, nearer, that point of it at the node's middle (Meng Studio's direct manipulation over its preview); the snapping distance stays in the node's pixels.
- **What it shows.** Over the picture, nothing of the boxes themselves: a faint outline on each (`outlines`), a lighter accent one on the box under the pointer, a strong one with the handles on the chosen, the union of several with no handles, the frame's outline, the guides across the node and those a snap meets, the marquee while it is dragged. Locked boxes have a dashed outline.
- **A person edits it.**
  - A press on a box chooses it (Shift adds or takes it out) and a drag moves it and the rest of the choice; a press on a handle of the one chosen box resizes it (Shift: proportions kept, Alt: about the centre); a press on the background and a drag is a marquee, choosing what it touches (`marquee: contain`: what it encloses), Shift adding to the choice.
  - Boxes meet other boxes' edges and centres, the frame's, the guides and the grid within `snap_distance`, with the guides drawn; Ctrl (Cmd on Apple platforms) held, or `snap` false: free. Shift while moving locks the axis.
  - **The keyboard.** The arrows move the choice by 1 (by the grid when there is one), Shift tenfold; Tab and Shift+Tab choose the next and the previous box alone; Ctrl+A chooses all; Escape ends a gesture under way, else chooses nothing.
  - A drag, a nudge, an align is one `perform` of `transform`: one entry of the window's history, and undone it puts back the very numbers it replaced. An editor that must claim what a person drags listens for `grab` and `released`; the boxes' preview rides `changing`.
- **An agent edits it** through the same actions (`transform`, `move_by`, `set_bounds`, `resize`, `align`, `distribute`, `select`, `select_all`, `select_in`, `next_item`, `previous_item`, `deselect`), on the node, or as an item: every box (`<id>/<box>`) is a node of its own with its bounds, `select`, `nudge`, `move_to` and `set_bounds`.
- **No document, no history, no animation.** It holds the boxes its `items` property gives it and writes the edited ones back; the history is the window's. It draws state only: how a handle or a guide appears is the style's motion.

## The dock area

`dock_area` wraps one area of a window: a head at its top (`handle` high) and what it shows. A person drags the head, or a tab in it, onto another dock area: that one shows its five places — its head or its middle among its tabs, else its left, right, top or bottom half — and the one under the pointer filled. Let go, the area dragged from says `docked {from, onto, side}` (`from`: the path of the node pressed, so a tab is known from the area whole); `dock` says the same for an agent. It arranges nothing: the layout is its owner's (Meng Studio asks the workbench's `area.move`). A press that does not travel is a press: the head's buttons and tabs do what they did. Escape lets go of nothing.

## The point brush

`point_brush` shows points that each hold a value from 0 to 1 — a bone's weight on a mesh's vertices, a mask, a density — with the triangles between them shaded by it and lines for orientation (a rig's bones), and paints them by a round brush.

- **A stroke counts each point once**, by the distance from the point to the stroke's line: nearer than the radius it takes strength × (1 − distance / radius) of what it lacks, or, erasing, of what it has. A stroke heard as 25 places and as 2 leaves the same values, so what a person paints does not depend on the frame rate or the mouse; dabs that add up, as a paint program's do, depend on both. The places a straight line passes within a fiftieth of the radius of are left out of what is handed out.
- **It holds no values of its own.** While a stroke is drawn, the values it would leave are shown; when the hand lets go, `painted` hands out the stroke and the brush, and who holds the values answers with new `points`. Escape leaves the stroke.
- **The keyboard.** The arrows move the brush by a quarter of its radius (all of it with Shift), Space or Enter paints there, `[` and `]` change its size. Alt held as a stroke begins draws it the other way.
- **An agent** paints through places (`stroke`), sets the brush (`set_brush`, with its inverse), moves it and paints there (`move_brush`, `dab`). The node's value is how many points there are, how many are above 0 and where the brush is. A point says its value by its colour and by how much of it is filled.
- **What it cannot do.** Pressure from a pen; a falloff other than an even one; a picture under the points (the caller stacks one).

## The timeline

- **What it shows.** A ruler in seconds, with frame ticks when they are far enough apart. Each track has a header with its kind's colour. Its clips show their names, their fades as shaded corners and their keyed properties as small diamonds. Markers are flags, and the playhead is a red line. A clip under the pointer has a light outline, the chosen one a strong one; a dragged clip is drawn over the others. Every colour is the theme's: video `accent`, audio `success`, animation `warning`, events `accent_pressed`, the playhead `danger`.
- **A person edits it.**
  - A click on the ruler moves the playhead; a click on a clip selects it.
  - A drag moves the clip by whole frames, or to a near end, marker or the playhead (Ctrl held: free), onto another track of the same kind.
  - A drag of the clip's edge trims it, with its source staying under its time.
  - S splits it at the playhead, Delete removes it (Shift+Delete ripples), and Ctrl+Z and Ctrl+Shift+Z undo and redo through the history.
  - Left and Right step a frame (a second with Shift), Home and End go to the start and the end, the wheel zooms about the pointer as it does a canvas (nearer turned away) and a trackpad's sideways movement goes along.
- **An agent edits it** through the same actions: `seek`, `select`, `move`, `trim`, `split`, `remove`. It undoes and redoes with the history's `undo` and `redo`. Its semantic value is the timeline as data: each track's clips in frames, the playhead, the selection, the last edit, and the document's problems.
- **Every edit undoes exactly, in the window's history.** An edit is `hanim.timeline`'s change; applying it answers its inverse, which the editor keeps. The history holds the `revert` action that makes it, so undo and redo work wherever the history does: Ctrl+Z, an agent's `undo`, a transaction rolled back. Give the editor `undo_scope` for a history of its own. Drags, trims and the Delete key are performed as the person's actions (`Services::perform`), so they join the history as keys and agents do. After each edit the `edited` event carries the document as it now is, for its owner to keep. The playhead and the zoom write back. A document that does not read shows its first problem, and its value lists them all with their lines and columns.

## Tracks

`tracks` is clips over time as data alone (rows, spans, markers, where others are), for any domain that has them. It draws and takes them by hand, changes no document, and tells what was done; its owner makes the change and gives the spans as they then are. `timeline_editor` above draws with the same code (`omui.ui.timeline:lanes`), and Meng Studio's timeline editor is `tracks` over a subject's `time`.

```cpp
tracks({.id = "cut", .rows = rows, .spans = spans, .time = playhead, .on_moved = move, .on_sought = seek});
```

- **Data.** A row is drawn whether or not a span is on it, `row_height` high, with its kind's colour or `icon` at its head; a span without a row has one of its own. A span says what may be done to it (`moves`, `begins`, `ends`, `stretches`, `splits`, `removes`, `closes`, `changes_row`); one that says nothing is shown and selected only. Markers too near to tell apart are drawn as density. Another participant is drawn in their ink on the span or the stretch of a row they are at, and marked when they hold it.
- **A person** clicks to choose (Shift adds; a box over empty rows chooses several), drags a span or either end (Alt stretches the end), drags the ruler to seek, turns the wheel to zoom about the pointer as on a canvas (nearer turned away; a trackpad's sideways movement goes along). What is dragged snaps to a frame, or to a near end, marker or the playhead, with a line where it snapped; Ctrl (Cmd) held leaves it free. S cuts at the playhead, Delete takes out (Shift+Delete closes the gap), Left and Right move the chosen spans a frame (ten with Shift), Home and End seek.
- **An agent** uses `select`, `move_spans`, `nudge`, `begin_span`, `end_span`, `stretch_span`, `split_spans`, `remove_spans`, `seek_to`, `scale_view` and `fit_view`. Each span is a slider item with its `start` and `end`, stepped a frame at a time.
- **One gesture, one event.** `changing` reports a drag while it is under way; `moved`, `begun`, `ended`, `stretched`, `split` and `removed` say what to do once it ends.

## The dope sheet

`dope_sheet` shows rows of keys, one row a property (`[{ id, name?, locked?, keys: [{ at, … }] }]`), each key a diamond at its time. It edits times only; a key's other members (its value, its ease) are carried along unchanged.

- **The names** have a column as wide as the longest needs (132 at least; at most 280 and two fifths of the sheet), a longer one cut with an ellipsis.
- **A person** sees a halo on the key under the pointer, clicks a key to choose it, Shift-clicks to add or drop one, or drags a box over keys. Dragging a chosen key moves every chosen key together, snapped to frames at `rate` (Ctrl free). Alt held while dragging scales their times about the earliest chosen key. Left and Right nudge a frame (ten with Shift), Ctrl+A chooses all, Escape none, and the wheel zooms about the pointer as `tracks` does. A locked row is shown and never moved.
- **An agent** uses the same actions: `select`, `select_box`, `select_all`, `deselect`, `move_keys`, `scale_keys`, `nudge`, `set_rows`, `zoom`, `fit`. Each key is a slider item (`<row>.k<i>`) a screen reader steps a frame at a time or sets.
- **One gesture, one entry of the history.** A drag is performed once at its end; `changing` reports it while under way and `edited` hands out the rows after it. An edit is taken back by `set_rows` with the rows and the choice before it, to the byte. Moved keys keep each row in time order and a block of keys stops at 0.
