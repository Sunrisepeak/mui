// An area of a window carried by its head — or a tab of it — onto another: pressed within `handle` of its top and
// dragged, the area under the pointer shows its five places (among its tabs: its head or its middle; else its left,
// right, top or bottom half), the one the pointer is in filled; let go, the area carried from says `docked` with what
// was pressed, where it was let go and the side. It arranges nothing itself: the layout is its owner's. Escape lets
// go of nothing. `dock` says the same for an agent. By the keyboard: with its head focused, Ctrl+Shift+arrows carry it
// the same way — a side of the next area that way, among its tabs, its far side — Enter lets go there, Escape gives up.
import { defineContract } from "openmui/define";

export default defineContract({
  dock_area: {
    role: "group",
    spec: "0.1",
    children: "any",
    doc: "An area carried by its head, or a tab of it, onto another area's side or among its tabs: by the pointer, or by Ctrl+Shift+arrows, Enter and Escape with its head focused.",
    props: {
      dock_id: { type: "string", default: "", doc: "What this area is called: what `docked` names." },
      handle: { type: "f64", default: 32, doc: "The height of its head, where a drag begins." },
      several: { type: "bool", default: false, doc: "It holds several (tabs): one can be carried to a side of it." },
      over: { type: "string", default: "", doc: "Where what is carried over it would go: tab, left, right, top or bottom; empty: nowhere. Written by the area it is carried from." },
    },
    events: {
      docked: { args: { from: "string", onto: "string", side: "string" }, doc: "Let go: the path of the node pressed (empty: this area whole), the area it was let go over and where." },
    },
    actions: {
      dock: { effect: "reversible", args: { from: "string", onto: "string", side: "string" }, doc: "What carrying it there says: `docked`." },
    },
    parts: { place: {} },
  },
});
