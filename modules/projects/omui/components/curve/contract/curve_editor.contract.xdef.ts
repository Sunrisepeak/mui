// Curves to look at and edit by hand: each a run of keys (a time, a value and the easing to the next key),
// drawn over a grid with handles on the keys and on the Bézier controls of each easing; several at once,
// zoomed and panned, snapped to a grid, operated by the keys. One easing picker is one curve of two keys
// over the unit square (0, 0) to (1, 1). It holds no document and no history: a gesture is performed as
// the person's one action, so it is one entry of the window's history, and `edited` hands out what it made.
import { defineContract } from "openmui/define";

export default defineContract({
  curve_editor: {
    role: "canvas",
    spec: "0.1",
    doc: "Curves edited by hand: keys and the Bézier handles of the easing between them, several curves, zoom, snapping and the keyboard; every gesture one action.",
    props: {
      curves: {
        type: "any",
        default: [],
        bindable: true,
        doc: "[{ id, name?, color?, locked?, keys: [{ at, value, ease? }] }]: each key's `ease` (hanim's text: \"linear\", \"out_cubic\", \"cubic-bezier(0.2, 0, 0, 1)\") is the curve from it to the next key.",
      },
      selected: {
        type: "string",
        default: "",
        bindable: true,
        doc: "What is chosen: a curve (`id`), one of its keys (`id.k1`) or a handle of the easing after a key (`id.h1.1`, `id.h1.2`); empty: nothing.",
      },
      x_min: { type: "f64", default: -0.05, bindable: true, doc: "The left edge of the view, in the curves' own units." },
      x_max: { type: "f64", default: 1.05, bindable: true, doc: "The right edge." },
      y_min: { type: "f64", default: -0.25, bindable: true, doc: "The bottom edge." },
      y_max: { type: "f64", default: 1.25, bindable: true, doc: "The top edge." },
      snap_x: { type: "f64", default: 0, doc: "A key's time and a handle's x go to multiples of this; 0: free. Ctrl (Cmd on Apple platforms) held while dragging: free." },
      snap_y: { type: "f64", default: 0, doc: "A key's value and a handle's y go to multiples of this; 0: free." },
      grid: { type: "bool", default: true, doc: "Lines at round numbers, with their labels." },
      disabled: { type: "bool", default: false, doc: "Shown, not edited." },
      label: { type: "string", default: "Curves", doc: "Its name." },
    },
    events: {
      changing: { args: { what: "string", curve: "string", item: "string" }, coalesce: "frame", doc: "While a gesture is under way: what it would make (`move_key`, `set_handle`), the curve and the item." },
      edited: { args: { what: "string", curve: "string", item: "string", curves: "any" }, doc: "An edit was made (a gesture's end, a key, an agent): what, where, and the curves as they now are." },
    },
    actions: {
      select: { effect: "reversible", args: { item: "string" }, doc: "Chooses a curve, a key or a handle by its address (empty: nothing)." },
      deselect: { effect: "reversible", doc: "Chooses nothing." },
      move_key: {
        effect: "reversible",
        args: { curve: "string", key: "i32", at: "f64", value: "f64" },
        doc: "Puts a key at a time and a value; its time stays between its neighbours'.",
      },
      set_handle: {
        effect: "reversible",
        args: { curve: "string", key: "i32", handle: "i32", x: "f64", y: "f64" },
        doc: "Puts a Bézier control of the easing after a key (handle 1 or 2) at x, y in the easing's own square (x 0 to 1, y free): a curve of another kind becomes a Bézier fitted to it first.",
      },
      set_ease: {
        effect: "reversible",
        args: { curve: "string", key: "i32", ease: "string" },
        doc: "Sets the easing after a key, in hanim's text (\"out_cubic\", \"cubic-bezier(0.2, 0, 0, 1)\", \"steps(4)\").",
      },
      to_bezier: {
        effect: "reversible",
        args: { curve: "string", key: "i32" },
        doc: "Makes the easing after a key a cubic Bézier (matching its slopes at both ends), so its handles can be moved.",
      },
      add_key: {
        effect: "reversible",
        args: { curve: "string", at: "f64" },
        doc: "Adds a key on a curve at a time, on the line (a cubic Bézier easing it falls in is split exactly, the line staying where it was; any other easing is kept before it and the new one is linear); `move_key` then puts it elsewhere.",
      },
      insert_key: { effect: "reversible", doc: "Adds a key half-way along the easing after the chosen key." },
      remove_key: {
        effect: "reversible",
        args: { curve: "string", key: "i32" },
        doc: "Takes a key out, the easing before it now running to the key after; a curve keeps two keys at least.",
      },
      delete_key: { effect: "reversible", doc: "Takes the chosen key out." },
      set_keys: {
        effect: "reversible",
        args: { curve: "string", keys: "any" },
        doc: "Replaces a curve's keys ([{ at, value, ease? }], by time, two at least): what takes back adding and removing a key exactly.",
      },
      next_item: { effect: "reversible", doc: "Chooses the next key or handle of the chosen curve (the first when none is chosen)." },
      previous_item: { effect: "reversible", doc: "Chooses the one before." },
      next_curve: { effect: "reversible", doc: "Chooses the next curve." },
      previous_curve: { effect: "reversible", doc: "Chooses the curve before." },
      nudge: {
        effect: "reversible",
        args: { dx: "f64", dy: "f64" },
        doc: "Moves the chosen key or handle by dx, dy (in the curves' units).",
      },
      zoom: { effect: "reversible", args: { factor: "f64", x: "f64", y: "f64" }, doc: "Scales the view about a point (factor above 1 zooms in)." },
      pan: { effect: "reversible", args: { dx: "f64", dy: "f64" }, doc: "Moves the view by dx, dy (in the curves' units)." },
      fit: { effect: "reversible", doc: "Shows every key and handle of every curve, with room round them." },
    },
    keys: { PageUp: "previous_curve", PageDown: "next_curve", Delete: "delete_key", Backspace: "delete_key", Insert: "insert_key", "0": "fit", Escape: "deselect" },
    parts: { grid: {}, curve: {}, key: {}, handle: {}, stem: {}, axis: {} },
  },
});
