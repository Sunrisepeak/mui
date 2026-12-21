// The state machine designer's cases, as an agent asks them, over its fixtures (`fixtures/`: hanim's example button, a
// canvas's behaviour) with the project's documents beside it: a machine drawn and one there is not, an edit refused with
// what to name, a state placed and taken back, the scope set and taken back; a behaviour drawn, a transition of it
// drawn and taken back, a state taken out with what goes to it.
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
      name: "draw-a-behaviour",
      steps: [
        {
          ask: { op: "machine.designer.machine", of: "note/note" },
          gives: { rows: [{ title: "note/note", inputs: "Variables", graph: { nodes: [{ id: "idle", kind: "initial", at: [40, 40] }, { id: "carrying" }], edges: [{ id: "t0", from: "idle", to: "carrying" }, { id: "t2" }, { id: "t3" }] } }] },
        },
        { ask: { op: "machine.designer.inputs", of: "note/note" }, gives: { rows: [{ name: "locked", shown: "boolean", write: "" }] } },
        { ask: { op: "machine.designer.sources", of: "note" }, gives: { rows: [{ shown: "carrying on pointer_move: move(hit.node, delta.world)" }] } },
        { ask: { op: "machine.designer.input", of: "note/note", time: 0, name: "locked" }, fails: "failed" },
      ],
    },
    {
      name: "edit-a-behaviour-then-undo",
      steps: [
        { ask: { op: "machine.designer.edited", of: "note/note", what: "connect", item: "edge.e1", graph: { nodes: [], edges: [{ id: "e1", from: "idle.out", to: "carrying.in" }] } } },
        { ask: { op: "machine.designer.machine", of: "note/note" }, gives: { rows: [{ graph: { edges: [{ id: "t0" }, { id: "t1", label: "on tap" }, { id: "t3" }, { id: "t4" }] } }] } },
        { ask: { op: "undo" } },
        { ask: { op: "machine.designer.edited", of: "note/note", what: "remove_node", item: "node.carrying", graph: {} } },
        { ask: { op: "machine.designer.machine", of: "note/note" }, gives: { rows: [{ graph: { nodes: [{ id: "idle" }], edges: [] } }] } },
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
