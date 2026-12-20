// machine.designer's operations: what the state machine designer reads to draw a machine at a moment of its trial, the
// one edit route its graph takes (each the machine's own request), and the compound state it shows.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "machine.designer",
  module: "machine.designer",
  namespace: "machine_designer",
  doc: "The state machine designer: `machine.designer.machine` reads a machine (hanim's `machine` subject: `machine.check`, and `machine.at` for the trial at the area's moment) as a graph — the states shown as nodes (the active ones marked), the transitions between them as edges; `machine.designer.inputs` and `machine.designer.sources` are the inputs and what each layer plays then. `machine.designer.edited` turns an edit of the graph into the machine's own request (a state moved: `machine.set` of its `at`; an edge drawn: `machine.insert` of a transition; an edge or a state taken out: `machine.remove`); `machine.designer.input` tries an input at the moment, a write into the trial there; `machine.designer.scope` shows a compound state's children.",
  operations: [
    {
      name: "machine.designer.machine",
      effect: "read",
      summary: "The machine as the designer draws it: one row holding its graph (states as nodes, transitions as edges, the active states marked at the moment), the shown scope and the trial's length",
      params: [
        { name: "of", type: "string", doc: "the machine (its name, as the `machine` subject's tree has it)", optional: true },
        { name: "time", type: "number", doc: "the moment of the trial the area shows (seconds)", optional: true },
      ],
      result: "json",
      examples: [{ op: "machine.designer.machine", of: "button", time: 0.6 }],
    },
    {
      name: "machine.designer.inputs",
      effect: "read",
      summary: "The machine's inputs, a row each with its type and its value at the moment",
      params: [
        { name: "of", type: "string", optional: true },
        { name: "time", type: "number", optional: true },
      ],
      result: "json",
      examples: [{ op: "machine.designer.inputs", of: "button", time: 0.6 }],
    },
    {
      name: "machine.designer.sources",
      effect: "read",
      summary: "What each layer plays at the moment: a row a source, its state, where in it and its weight",
      params: [
        { name: "of", type: "string", optional: true },
        { name: "time", type: "number", optional: true },
      ],
      result: "json",
      examples: [{ op: "machine.designer.sources", of: "button", time: 0.6 }],
    },
    {
      name: "machine.designer.edited",
      effect: "reversible",
      summary: "An edit of the graph made the machine's own: a state moved (its `at`), an edge drawn (a transition), an edge or a state taken out",
      params: [
        { name: "of", type: "string", doc: "the machine" },
        { name: "what", type: "string", doc: "the graph's edit: move_node, connect, disconnect, remove_node" },
        { name: "item", type: "string", doc: "its item: node.<state> or edge.t<i>" },
        { name: "graph", type: "json", doc: "the graph as the edit left it" },
      ],
      result: "json",
      undo: "the machine's own request that takes it back (the answer's `undo`)",
      examples: [{ op: "machine.designer.edited", of: "button", what: "move_node", item: "node.idle", graph: { nodes: [{ id: "idle", at: [0, 0] }], edges: [] } }],
    },
    {
      name: "machine.designer.input",
      effect: "reversible",
      summary: "Tries an input at the moment: a write into the machine's trial there — a boolean turned over, a trigger fired, a number set to `value`",
      params: [
        { name: "of", type: "string", doc: "the machine" },
        { name: "time", type: "number", doc: "the moment of the trial (seconds)" },
        { name: "name", type: "string", doc: "the input" },
        { name: "value", type: "number", doc: "a number input's value (a boolean's is turned over, a trigger takes none)", optional: true },
      ],
      result: "json",
      undo: "machine.remove of the write (the answer's `undo`)",
      examples: [{ op: "machine.designer.input", of: "button", time: 1.6, name: "press" }],
    },
    {
      name: "machine.designer.scope",
      effect: "reversible",
      summary: "Shows a compound state's children (`node.<state>`, or its name), or the top states (empty)",
      params: [{ name: "state", type: "string", doc: "the compound state, or empty" }],
      result: "json",
      undo: "the same operation with the scope before (its answer's `undo`)",
      examples: [{ op: "machine.designer.scope", state: "" }],
    },
  ],
});
