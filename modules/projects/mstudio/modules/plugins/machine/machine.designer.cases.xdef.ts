// The state machine designer's cases, as an agent asks them, over its fixtures (`fixtures/`: hanim's example button)
// with hanim's documents beside it: a machine drawn and one there is not, an edit refused with what to name, a state
// placed and taken back, the scope set and taken back.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "draw-the-button",
      steps: [
        { ask: { op: "machine.designer.machine", of: "button", time: 1 }, gives: { rows: [{ key: "machine", of: "button", scope: "", active: ["hover"] }] } },
        { ask: { op: "machine.designer.machine", of: "absent", time: 1 }, gives: { rows: [] } },
        { ask: { op: "machine.designer.machine" }, gives: { rows: [] } },
      ],
    },
    {
      name: "an-edit-names-its-machine",
      steps: [{ ask: { op: "machine.designer.edited", of: "", what: "move_node", item: "node.idle", graph: {} }, fails: "failed" }],
    },
    {
      name: "place-then-undo",
      steps: [
        { ask: { op: "machine.designer.edited", of: "button", what: "move_node", item: "node.idle", graph: { nodes: [{ id: "idle", at: [40, 80] }], edges: [] } } },
        { ask: { op: "machine.designer.machine", of: "button", time: 0 }, gives: { rows: [{ graph: { nodes: [{ id: "idle", at: [40, 80] }, { id: "hover" }, { id: "pressed" }] } }] } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "scope-then-undo",
      steps: [
        { ask: { op: "machine.designer.scope", state: "node.on" }, gives: { scope: "on" } },
        { ask: { op: "undo" } },
      ],
    },
  ],
});
