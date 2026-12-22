// The part designer's cases, as an agent asks them, over their fixture (`fixtures/plate.part.xdef.json`: a plate 120 by
// 80 with four holes, 6 thick) with the subject `part` beside it: the plate shown as a scene with nothing chosen; a hole
// picked, shown with the dimension that holds it, its radius changed and taken back; a parameter set and taken back; the
// sketch drawn flat and a hole's middle dragged there, taken back.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "read-the-plate",
      steps: [
        { ask: { op: "part.designer.show", of: "plate" }, gives: { rows: [{ key: "shown", part: "plate", selected: "" }] } },
        { ask: { op: "part.designer.face", of: "plate" }, gives: { rows: [] } },
        { ask: { op: "part.designer.parameters", of: "plate" }, gives: { rows: [{ key: "width", value: 120 }, { key: "height", value: 80 }, { key: "hole-radius", value: 4 }] } },
        { ask: { op: "part.designer.sketch", of: "plate" }, gives: { rows: [{ key: "drawn", step: 1 }] } },
        { ask: { op: "part.designer.show", of: "nothing" }, fails: "failed" },
        { ask: { op: "part.designer.show" }, gives: { rows: [] } },
      ],
    },
    {
      name: "pick-a-hole-and-size-it",
      steps: [
        { ask: { op: "part.designer.pick", of: "plate", item: "object.plate/hole-1" }, gives: { chosen: "hole-1" } },
        { ask: { op: "part.designer.show", of: "plate" }, gives: { rows: [{ key: "shown", selected: "object.plate/hole-1" }] } },
        { ask: { op: "part.designer.face", of: "plate" }, gives: { rows: [{ key: "hole-1" }] } },
        { ask: { op: "part.designer.dimensions", of: "plate" }, gives: { rows: [{ key: "plate/steps/2/3", value: 4 }] } },
        { ask: { op: "part.designer.sketch", of: "plate" }, gives: { rows: [{ key: "drawn", step: 2 }] } },
        { ask: { op: "part.designer.dimension", of: "plate", step: 2, constraint: 3, value: 5 } },
        { ask: { op: "part.designer.parameters", of: "plate" }, gives: { rows: [{ key: "width" }, { key: "height" }, { key: "hole-radius", value: 5 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "part.designer.dimensions", of: "plate" }, gives: { rows: [{ key: "plate/steps/2/3", value: 4 }] } },
        { ask: { op: "part.designer.pick", of: "plate", item: "" }, gives: { chosen: "" } },
      ],
    },
    {
      name: "set-then-undo",
      steps: [
        { ask: { op: "part.designer.parameter", of: "plate", parameter: "width", value: 140 } },
        { ask: { op: "part.designer.parameters", of: "plate" }, gives: { rows: [{ key: "width", value: 140 }, { key: "height" }, { key: "hole-radius" }] } },
        { ask: { op: "undo" } },
        { ask: { op: "part.designer.parameters", of: "plate" }, gives: { rows: [{ key: "width", value: 120 }, { key: "height" }, { key: "hole-radius" }] } },
      ],
    },
    {
      name: "drag-then-undo",
      steps: [
        { ask: { op: "part.designer.drag", of: "plate", step: 2, changes: [{ id: "p1", x: 8.5, y: 48.5, width: 3, height: 3 }], view: { left: 0, top: 80, size: 3 } } },
        { ask: { op: "part.measure", part: "plate", face: "hole-1", to: "hole-4" }, gives: { between_middles: 40 } },
        { ask: { op: "undo" } },
        { ask: { op: "part.measure", part: "plate", face: "hole-1", to: "hole-4" }, gives: { between_middles: 60 } },
      ],
    },
  ],
});
