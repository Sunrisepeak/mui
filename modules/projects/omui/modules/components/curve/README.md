# omui.ui.curve

Curves edited by hand: keys with the easing to the next key (hanim's `Ease`), the Bézier handles of each easing, several curves at once, zoom, snapping and the keyboard, every gesture one action of the person's (`curve_editor`).

```cpp
import omui.ui.curve;

// An easing picker: one curve of two keys over the unit square, its Bézier handles to drag.
Value curves = Value::List{Value{}.set("id", "ease").set("name", "Ease").set("keys", Value::List{
    Value{}.set("at", 0).set("value", 0).set("ease", "cubic-bezier(0.2, 0, 0, 1)"),
    Value{}.set("at", 1).set("value", 1)})};
Element picker = curve_editor({.id = "ease", .curves = curves, .snap_x = 0.05, .snap_y = 0.05});
picker.on("edited", [](const Value& v) { use(v.get("curves")); });
```

**Why a package of its own (D-99).** The dependency it isolates: hanim's easing (its core) and the one drawing of a curve with its handles, which the curve editor of Meng Studio and an application's easing picker share; the applications that make no curves do not carry it.

- **The model.** `curve::Curve` is a list of `curve::Key` {at, value, ease}; the `ease` of a key is the stretch from it to the next key, hanim's `Ease` (its text is "out_cubic" or "cubic-bezier(0.2, 0, 0, 1)"). `curve::read` and `curve::write` turn a `Value` into curves and back, a problem coming with its place (`curves[1].keys[2].ease: …`); `value_at` reads a curve; `bezier_of`, `fit_bezier` and `with_handle` are the arithmetic of an easing's controls, in the stretch's own square (x along the time, 0 to 1; y along the change, free), and `handle_position` and `handle_square` carry a control between that square and the curves' units. The editor draws and edits nothing the model cannot say.
- **What it shows.** A grid at round numbers with its labels, every curve a line (a cubic easing drawn as the Bézier it is, any other easing sampled), a round handle on each key, and on a cubic easing its two controls as small squares joined to their keys by stems. The chosen curve is full, the others dimmed; what is under the pointer has a soft disc of its curve's colour (a line under it is drawn full and heavier); the chosen item has the focus ring. A curve that names no colour takes the theme's in turn. A curve that is `locked` shows its handles dimmed and takes no edit.
- **A person edits it.**
  - A press on a handle, a key or a curve chooses it; a drag moves a key (its time stays between its neighbours') or a control (its x stays between 0 and 1); a double click on a curve adds a key on it, the line staying where it was (a cubic Bézier easing is cut exactly, the two halves drawing what the one drew). A drag on the background pans, the wheel zooms about the pointer (Shift: time only, Alt: value only).
  - Time and value snap to `snap_x` and `snap_y` (Ctrl, Cmd on Apple platforms, held: free). The view's `x_min` … `y_max` write back, so a binding keeps them.
  - **The keyboard.** Tab and Shift+Tab go from key to handle to key of the chosen curve (past the ends the page's order goes on); PageUp and PageDown change the curve; the arrows nudge the chosen item by the snap step (a hundredth of the view without one), Shift tenfold; Delete removes a key, Insert adds one half-way along the easing after it, `0` fits the view to every curve, `+` and `-` zoom about its middle, Escape chooses nothing.
  - One drag, one nudge, one key is one `perform`: one entry of the window's history, and undone it puts back the very numbers it replaced.
- **An agent edits it** through the same actions (`move_key`, `set_handle`, `set_ease`, `to_bezier`, `add_key`, `remove_key`, `nudge`, `select`, `zoom`, `pan`, `fit`), on the node, or as an item: every key (`<id>/<curve>.k1`) and handle (`<id>/<curve>.h1.2`) is a node of its own with its name, its value and `increment`, `decrement`, `nudge`, `remove_key` and `set_value`, so a screen reader steps a key's value as it steps a slider's.
- **Events.** `changing` while a gesture is under way (what it would make; one a frame at most), `edited` once for each edit made, by whoever made it, with the curves as they now are.
- **No document, no history, no animation.** It holds the curves its `curves` property gives it and writes the edited ones back; the history is the window's (S-12). It draws state only: how a handle appears or a curve settles is the style's motion, not its own.

## Agent surface

The part of the curve editor an agent reaches (the package is `agent = { part = "omui.agent" }`: the application's interface is its subject).

- **Subject and addresses.** The node `<id>` (role `canvas`) and the items under it: `<id>/<curve>` a curve, `<id>/<curve>.k<i>` a key, `<id>/<curve>.h<i>.<n>` a control (n 1 or 2) of the easing after key i. The `selected` property holds the same addresses.
- **Observation.** The node's value is the curves as data (`curves`, as `curve::write` says them); its description names a `curves` that did not read, with the place. A key's value is its number (the value; `min` and `max` the view's), its description says its time; a handle says its x and y in its stretch's square; each is placed where it is drawn.
- **Operations and effects.** All `reversible`, each with its inverse in the window's history: `move_key`, `set_handle`, `set_ease`, `to_bezier`, `add_key`, `insert_key`, `remove_key`, `delete_key`, `nudge`, and `set_keys` (what takes a key's adding or removing back to the byte); the view's `zoom`, `pan`, `fit` and the choosing `select`, `deselect`, `next_item`, `previous_item`, `next_curve`, `previous_curve` change no curve and keep no inverse. The arguments of an action are all required (the contract's), so an action that works from the choice has a twin with none: `insert_key` and `delete_key` for `add_key` and `remove_key`. A `locked` curve refuses an edit, naming the curve.
- **Causes.** A gesture is one `perform` of the person's, an agent's request is the agent's action: the journal tells which; `edited` carries what was made and where.
- **Preview and time.** `describe` and a dry run of an action state what it would make; nothing here depends on time.
- **Budgets and tiers.** Drawing is a path per curve and a part per handle; nothing is cached across frames but the labels' shaping. No frame budget is measured for it yet (the plan's evidence for OM2 is the cases, the images, the keyboard and the screen reader's reading; a bench belongs to the integration in Meng Studio's ED1).
- **What it cannot do.** Edit keys of a curve it does not hold (the application maps its document to `curves` and an edit back); draw a spring, a fall or a steps easing's handles (they have none: `to_bezier` makes a Bézier of them first); more than two controls a stretch; rotate or scale a selection of keys (a selection is one item).

Tests (`mcpp test -p omui.ui.curve`):
- the model: read and write exactly, the arithmetic of controls, snapping;
- an agent's edits, each undone and redone to the very curves;
- a person's presses, drags, the wheel and the keys;
- the screen reader's reading of every key and handle;
- the picture pinned.
