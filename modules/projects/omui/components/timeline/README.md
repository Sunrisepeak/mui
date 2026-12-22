# omui.ui.timeline

The timeline every editor shares, as a component (D-86): `timeline_editor` shows and edits an [`hanim.timeline`](../../../hanim/src/timeline) document; `dope_sheet` edits keys over time on rows.

```cpp
import omui.ui.timeline;

Element edit = timeline_editor({.id = "edit", .document = text, .frame = playhead, .zoom = 120});
edit.on("edited", [](const Value& v) { save(v.get("document")->as_string()); });
```

- **What it shows.** A ruler in seconds, with frame ticks when they are far enough apart. Each track has a header with its kind's colour. Its clips show their names, their fades as shaded corners and their keyed properties as small diamonds. Markers are flags, and the playhead is a red line. A clip under the pointer has a light outline, the chosen one a strong one; a dragged clip is drawn over the others. Every colour is the theme's: video `accent`, audio `success`, animation `warning`, events `accent_pressed`, the playhead `danger`.
- **A person edits it.**
  - A click on the ruler moves the playhead; a click on a clip selects it.
  - A drag moves the clip by whole frames, onto another track of the same kind.
  - A drag of the clip's edge trims it, with its source staying under its time.
  - S splits it at the playhead, Delete removes it (Shift+Delete ripples), and Ctrl+Z and Ctrl+Shift+Z undo and redo through the history.
  - Left and Right step a frame (a second with Shift), Home and End go to the start and the end, the wheel scrolls and Ctrl+wheel zooms about the pointer.
- **An agent edits it** through the same actions: `seek`, `select`, `move`, `trim`, `split`, `remove`. It undoes and redoes with the history's `undo` and `redo`. Its semantic value is the timeline as data: each track's clips in frames, the playhead, the selection, the last edit, and the document's problems.
- **Every edit undoes exactly, in the window's history (S-12).** An edit is `hanim.timeline`'s change; applying it answers its inverse, which the editor keeps. The history holds the `revert` action that makes it, so undo and redo work wherever the history does: Ctrl+Z, an agent's `undo`, a transaction rolled back. Give the editor `undo_scope` for a history of its own. Drags, trims and the Delete key are performed as the person's actions (`Services::perform`), so they join the history as keys and agents do. After each edit the `edited` event carries the document as it now is, for its owner to keep. The playhead and the zoom write back. A document that does not read shows its first problem, and its value lists them all with their lines and columns.

## The dope sheet

`dope_sheet` shows rows of keys, one row a property (`[{ id, name?, locked?, keys: [{ at, … }] }]`), each key a diamond at its time. It edits times only; a key's other members (its value, its ease) are carried along unchanged.

- **The names** have a column as wide as the longest needs (132 at least; at most 280 and two fifths of the sheet), a longer one cut with an ellipsis.
- **A person** sees a halo on the key under the pointer, clicks a key to choose it, Shift-clicks to add or drop one, or drags a box over keys. Dragging a chosen key moves every chosen key together, snapped to frames at `rate` (Ctrl free). Alt held while dragging scales their times about the earliest chosen key. Left and Right nudge a frame (ten with Shift), Ctrl+A chooses all, Escape none, and the wheel zooms about the pointer. A locked row is shown and never moved.
- **An agent** uses the same actions: `select`, `select_box`, `select_all`, `deselect`, `move_keys`, `scale_keys`, `nudge`, `set_rows`, `zoom`, `fit`. Each key is a slider item (`<row>.k<i>`) a screen reader steps a frame at a time or sets.
- **One gesture, one entry of the history.** A drag is performed once at its end; `changing` reports it while under way and `edited` hands out the rows after it. An edit is taken back by `set_rows` with the rows and the choice before it, to the byte. Moved keys keep each row in time order and a block of keys stops at 0.

Tests (`mcpp test -p omui.ui.timeline`):
- the document as an agent sees it;
- an agent's edits each undone and redone to the document's very text;
- a person's clicks, drags, edge trims and keys;
- a document that does not read;
- the picture pinned;
- the dope sheet: rows read and written to the byte, an agent's box, move and scale undone exactly, a person's clicks, drags, Alt scale and keys, a screen reader's steps, its picture pinned.
