// machine.designer's operations: what the state machine designer reads to draw a machine at a moment of its trial, or a
// canvas's behaviour, the one edit route its graph takes (each the subject's own request), and the compound state it shows.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "machine.designer",
  module: "machine.designer",
  namespace: "machine_designer",
  doc: "The state machine designer: `machine.designer.machine` reads a statechart as a graph — the states shown as nodes, the transitions between them as edges: an animation state machine by its name (`button`; hanim's `machine` subject, `machine.check`, and `machine.at` for the trial at the area's moment, its active states marked), or a canvas's behaviour by its file and name (`note/note`; omui's `behavior` subject, `behavior.check`). `machine.designer.inputs` and `machine.designer.sources` are a machine's inputs and what each layer plays then; a behaviour's variables and what it does without leaving a state. `machine.designer.edited` turns an edit of the graph into the subject's own request (a state moved: a `set` of its `at`; an edge drawn: an `insert` of a transition; an edge or a state taken out: a `remove`), several as one `edit`; `machine.designer.input` tries a machine's input at the moment, a write into the trial there; `machine.designer.scope` shows a compound state's children.",
  operations: [
    {
      name: "machine.designer.machine",
      effect: "read",
      summary: "The machine or the behaviour as the designer draws it: one row holding its graph (states as nodes, transitions as edges, a machine's active states marked at the moment), the shown scope and the trial's length",
      params: [
        { name: "of", type: "string", doc: "a machine (`button`, as the `machine` subject's tree has it), or a canvas's behaviour (`note/note`, as `behavior`'s has it; `note`: its file's first)", optional: true },
        { name: "time", type: "number", doc: "the moment of the trial the area shows (seconds)", optional: true },
      ],
      result: "json",
      examples: [{ op: "machine.designer.machine", of: "button", time: 0.6 }, { op: "machine.designer.machine", of: "note/note" }],
    },
    {
      name: "machine.designer.inputs",
      effect: "read",
      summary: "The machine's inputs, a row each with its type and its value at the moment; a behaviour's variables with their types",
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
      summary: "What each layer plays at the moment: a row a source, its state, where in it and its weight; of a behaviour, what it does without leaving a state: a row a transition with no `to`",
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
      summary: "An edit of the graph made the machine's or the behaviour's own: a state moved (its `at`), an edge drawn (a transition), an edge or a state taken out",
      params: [
        { name: "of", type: "string", doc: "the machine or the behaviour the graph shows" },
        { name: "what", type: "string", doc: "the graph's edit: move_node, connect, disconnect, remove_node" },
        { name: "item", type: "string", doc: "its item: node.<state> or edge.t<i>" },
        { name: "graph", type: "json", doc: "the graph as the edit left it" },
      ],
      result: "json",
      undo: "the subject's own request that takes it back (the answer's `undo`)",
      examples: [
        { op: "machine.designer.edited", of: "button", what: "move_node", item: "node.idle", graph: { nodes: [{ id: "idle", at: [0, 0] }], edges: [] } },
        { op: "machine.designer.edited", of: "note/note", what: "disconnect", item: "edge.t3", graph: {} },
      ],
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
      name: "machine.designer.choose",
      effect: "read",
      summary: "What is chosen in the graph chosen in the machine or the behaviour (`select`): its properties show, and others see it",
      params: [
        { name: "of", type: "string", doc: "the machine or the behaviour the graph shows" },
        { name: "item", type: "string", doc: "node.<state> or edge.t<i>; empty: nothing", optional: true },
      ],
      result: "json",
      examples: [{ op: "machine.designer.choose", of: "button", item: "node.hover" }],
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
  tasks: [
    {
      name: "try-an-input",
      summary: "See which state a machine is in, try an input at a moment, and read what plays then",
      doc: "`machine.designer.machine` marks the active states at the moment; `machine.designer.input` writes an input into the trial there; `machine.designer.sources` says what each layer plays after it.",
      steps: [
        { op: "machine.designer.machine", of: "button", time: 0.6 },
        { op: "machine.designer.input", of: "button", time: 1.6, name: "press" },
        { op: "machine.designer.sources", of: "button", time: 1.7 },
      ],
    },
  ],
});
