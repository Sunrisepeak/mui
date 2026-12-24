// Keys over time on rows, a dope sheet: each row a property's keys (a clip's opacity, a bone's angle), each key a
// mark at its time. Keys are chosen alone, with Shift, or by a box dragged over them, then moved together (their
// times snapped to frames) or their times scaled about the earliest chosen one (Alt held while dragging). Every
// gesture is performed as the person's one action, so it is one entry of the window's history, and `edited` hands
// out the rows as they now are. It moves times only: a key's other members (its value, its ease) ride along.
import { defineContract } from "openmui/define";

export default defineContract({
  dope_sheet: {
    role: "canvas",
    spec: "0.1",
    doc: "Keys over time on rows: chosen alone or by a box, moved together, their times scaled; every gesture one action.",
    props: {
      rows: {
        type: "any",
        default: [],
        bindable: true,
        doc: "[{ id, name?, locked?, keys: [{ at, … }] }]: each key's time `at` in seconds, in order; its other members ride along unchanged.",
      },
      selected: { type: "any", default: [], bindable: true, doc: "The chosen keys' addresses (`<row>.k<i>`, the key's index on its row)." },
      start: { type: "f64", default: 0, bindable: true, doc: "The time at the left edge of the keys, in seconds." },
      end: { type: "f64", default: 4, bindable: true, doc: "The time at the right edge, in seconds." },
      rate: { type: "f64", default: 30, doc: "Frames a second: a moved key's time goes to a frame; 0: free. Ctrl (Cmd on Apple platforms) held while dragging: free." },
      disabled: { type: "bool", default: false, doc: "Shown, not edited." },
      label: { type: "string", default: "Keys", doc: "Its name." },
    },
    events: {
      changing: { args: { what: "string", item: "string" }, coalesce: "frame", doc: "While a gesture is under way: what it would make (`move_keys`, `scale_keys`) and the key held." },
      edited: { args: { what: "string", rows: "any" }, doc: "An edit was made (a gesture's end, a key, an agent): what, and the rows as they now are." },
    },
    actions: {
      select: { effect: "reversible", args: { items: "any" }, doc: "Chooses keys by their addresses (a list; empty: none)." },
      select_box: {
        effect: "reversible",
        args: { from: "f64", to: "f64", first_row: "i32", last_row: "i32" },
        doc: "Chooses the keys between two times (seconds, both included) on the rows from `first_row` to `last_row` (their indices).",
      },
      select_all: { effect: "reversible", doc: "Chooses every key of the rows that are not locked." },
      deselect: { effect: "reversible", doc: "Chooses no key." },
      move_keys: { effect: "reversible", args: { by: "f64" }, doc: "Moves the chosen keys by seconds (none before 0), each row kept in time order." },
      scale_keys: {
        effect: "reversible",
        args: { factor: "f64", about: "f64" },
        doc: "Scales the chosen keys' times about a time: each goes to about + (at − about) × factor (a factor above 0).",
      },
      nudge: { effect: "reversible", args: { frames: "i32" }, doc: "Moves the chosen keys by whole frames at `rate` (a 30th of a second at 0)." },
      set_rows: { effect: "reversible", args: { rows: "any" }, doc: "Replaces every row: what takes an edit back exactly." },
      zoom: { effect: "reversible", args: { factor: "f64", at: "f64" }, doc: "Scales the view about a time (a factor above 1 zooms in)." },
      fit: { effect: "reversible", doc: "Shows every key, with room round them." },
    },
    keys: { Escape: "deselect", "0": "fit" },
    parts: { ruler: {}, row: {}, key: {}, box: {}, label: {} },
  },
});
