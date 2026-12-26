// Points that each hold a value from 0 to 1 — a bone's weight on a mesh's vertices, a mask, a density — painted by hand:
// a round brush drawn along them adds to the values within its radius or takes from them. It shows the points, the
// triangles between them shaded by value, lines given for orientation (a rig's bones), and, while a stroke is drawn,
// the values it would leave. It holds no document: a stroke is handed out whole (`painted`), and who holds the values
// answers with new `points`. A stroke counts each point once, by how near the stroke's line came to it, so the
// result does not depend on how often the pointer was heard.
import { defineContract } from "openmui/define";

export default defineContract({
  point_brush: {
    role: "canvas",
    spec: "0.1",
    doc: "Points with a value each, painted by a round brush: a stroke drawn, handed out whole, its result shown while it is drawn.",
    props: {
      points: { type: "any", default: [], doc: "[[x, y, value], …]: the points in their own coordinates (y down), each with its value from 0 to 1." },
      triangles: { type: "any", default: [], doc: "[a, b, c, …]: triangles between the points, by their places in `points`, shaded by value." },
      lines: { type: "any", default: [], doc: "[{ from: [x, y], to: [x, y], strong? }]: lines drawn over them for orientation; a strong one in the accent." },
      view: { type: "any", default: null, doc: "{ x, y, width, height }: the part shown, fitted and centred in the node; null: everything, with the brush's radius about it." },
      radius: { type: "f64", default: 10, bindable: true, doc: "The brush's radius, in the points' units; `[` and `]` make it a fifth smaller or a quarter larger." },
      strength: { type: "f64", default: 0.5, bindable: true, doc: "How much a stroke adds at its line, 0 to 1, falling to 0 at the radius." },
      erase: { type: "bool", default: false, bindable: true, doc: "A stroke takes from the values instead. Alt held as it begins: the other of the two." },
      disabled: { type: "bool", default: false, doc: "Shown, not painted." },
      label: { type: "string", default: "Values", doc: "Its name." },
    },
    events: {
      grab: { doc: "A stroke began: an editor claims the points for the person here." },
      painted: {
        args: { stroke: "any", radius: "f64", strength: "f64", erase: "bool" },
        doc: "A stroke was made (by the pointer, a key, an agent): the places it went through, [[x, y], …], and the brush. A point at a distance d from the stroke's line, nearer than the radius, takes strength × (1 − d / radius) of what it lacks — of what it has, erasing.",
      },
      released: { args: { cancelled: "bool" }, doc: "The stroke ended (handed out, or left by Escape)." },
    },
    actions: {
      stroke: {
        effect: "reversible",
        args: { through: "any", radius: "any", strength: "any", erase: "any" },
        doc: "Paints a stroke through places, [[x, y], …] (one place: a dab); the brush's own radius, strength and way where they are null. Who holds the values takes it back.",
      },
      set_brush: { effect: "reversible", args: { radius: "any", strength: "any", erase: "any" }, doc: "Changes the brush: its radius, strength and way (null leaves that one as it is)." },
      move_brush: { effect: "reversible", args: { x: "f64", y: "f64" }, doc: "Puts the brush at a place without painting." },
      dab: { effect: "reversible", doc: "Paints where the brush is." },
    },
    keys: { "Space|Enter": "dab" },
    parts: { triangle: {}, line: {}, point: {}, brush: {}, stroke: {} },
  },
});
