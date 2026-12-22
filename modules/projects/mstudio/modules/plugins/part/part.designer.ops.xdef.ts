// part.designer's operations: what the part designer reads to show a part — the plate as a viewport's scene, the chosen
// face and the dimensions that hold it, the parameters, the sketch drawn flat with its points — and the edits it makes,
// each the subject `part`'s own request, taken back by the answer's `undo`.
import { defineOps } from "mlibs/define";

const of = { name: "of", type: "string", doc: "the part, or a node in it, as an area of the view names it", optional: true };
const time = { name: "time", type: "number", doc: "the area's moment (a part has none)", optional: true };
const part = { name: "of", type: "string", doc: "the part, or a node in it" };

export default defineOps({
  product: "part.designer",
  module: "part.designer",
  namespace: "part_designer",
  doc: "The part designer: `part.designer.show` a part as a viewport's scene (the plate, its faces named, the chosen one outlined), `part.designer.pick` chooses the face a click names, `part.designer.face` and `part.designer.dimensions` what the chosen face is and the dimensions that hold it, `part.designer.dimension` changes one, `part.designer.parameters` and `part.designer.parameter` the parameters, `part.designer.sketch` the sketch drawn flat with its points, `part.designer.drag` a point dragged there. Every change is the part's own request (part.set, part.constrain, part.edit), solved before it is written, its `undo` given.",
  operations: [
    { name: "part.designer.show", effect: "read", summary: "A part as a viewport's scene, one row: the plate drawn exactly at every distance, its faces named, the chosen face outlined, and where the camera looks", params: [of, time], result: "json", examples: [{ op: "part.designer.show", of: "plate" }] },
    { name: "part.designer.pick", effect: "reversible", summary: "The face a viewport's click names is chosen (`object.<part>/<face>`; empty: none)", params: [{ name: "of", type: "string", doc: "the part" }, { name: "item", type: "string", doc: "as the viewport's `picked` gives it" }], result: "json", undo: "the answer's `undo`: the face chosen before", examples: [{ op: "part.designer.pick", of: "plate", item: "object.plate/hole-1" }] },
    { name: "part.designer.face", effect: "read", summary: "The chosen face: its name, radius or length, as one row (none chosen: no rows)", params: [of, time], result: "json", examples: [{ op: "part.designer.face", of: "plate" }] },
    { name: "part.designer.dimensions", effect: "read", summary: "The dimensions that hold the chosen face, a row each: the constraint, its value and the parameter it names", params: [of, time], result: "json", examples: [{ op: "part.designer.dimensions", of: "plate" }] },
    {
      name: "part.designer.dimension",
      effect: "reversible",
      summary: "A dimension changed: the parameter it names set, or its own number",
      params: [part, { name: "step", type: "integer" }, { name: "constraint", type: "integer" }, { name: "value", type: "number" }],
      result: "json",
      undo: "the answer's `undo`: the part as it was",
      examples: [{ op: "part.designer.dimension", of: "plate", step: 2, constraint: 3, value: 5 }],
    },
    { name: "part.designer.parameters", effect: "read", summary: "The part's parameters, a row each", params: [of, time], result: "json", examples: [{ op: "part.designer.parameters", of: "plate" }] },
    {
      name: "part.designer.parameter",
      effect: "reversible",
      summary: "A parameter set",
      params: [part, { name: "parameter", type: "string" }, { name: "value", type: "number" }],
      result: "json",
      undo: "the answer's `undo`: the part as it was",
      examples: [{ op: "part.designer.parameter", of: "plate", parameter: "width", value: 140 }],
    },
    { name: "part.designer.sketch", effect: "read", summary: "The sketch of the chosen face's step (else the first) drawn flat: its path, its box, and its points as draggable boxes", params: [of, time], result: "json", examples: [{ op: "part.designer.sketch", of: "plate" }] },
    {
      name: "part.designer.drag",
      effect: "reversible",
      summary: "Points dragged on the flat sketch (a manipulator's `edited`): each goes where it was put as far as its constraints let it, one entry of the history",
      params: [part, { name: "step", type: "integer" }, { name: "changes", type: "json", doc: "[{id: \"p<number>\", x, y, width, height}], as the manipulator gives them" }, { name: "view", type: "json", doc: "the sketch row's `view`: what its boxes are measured in" }],
      result: "json",
      undo: "the answer's `undo`: the part as it was",
      examples: [{ op: "part.designer.drag", of: "plate", step: 2, changes: [{ id: "p1", x: 18.5, y: 63.5, width: 3, height: 3 }], view: { left: 0, top: 80, size: 3 } }],
    },
  ],
  tasks: [
    {
      name: "resize-a-hole",
      summary: "Choose a hole of a part, read what holds it, give it another radius and look at the part",
      doc: "`part.designer.pick` chooses a face by the name a viewport's click gives (`object.<part>/<face>`); `part.designer.dimensions` answers each dimension that holds it, with its step and constraint; `part.designer.dimension` writes one, and where it is a parameter every face that names it follows.",
      steps: [
        { op: "part.designer.pick", of: "plate", item: "object.plate/hole-1" },
        { op: "part.designer.dimensions", of: "plate" },
        { op: "part.designer.dimension", of: "plate", step: 2, constraint: 3, value: 5 },
        { op: "part.designer.show", of: "plate" },
      ],
    },
  ],
});
