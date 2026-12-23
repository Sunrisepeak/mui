// The canvas behaviours' operations (CV1.9): what an Agent does with a canvas's behaviours — statecharts over a
// canvas's events, `*.behavior.xdef.ts` (the kind behavior@1, D-399–D-401) — as the subject `behavior` over a directory
// of them (omui.ui.canvas.design), a designed subject (meng.agent.design@1). A change is spliced into the module's own
// text where the value is written, and the whole file compiled before anything is written. ops-gen makes the catalog
// (src/design/catalog.cppm), the listing and the reference (src/design/behavior.ops.json, behavior.ops.md); effects are
// openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "behavior",
  module: "omui.ui.canvas.design",
  namespace: "omui::world::design",
  generated: "src/design",
  doc: "Design a canvas's behaviours: the statecharts that say what a press, a move, a tap or a key on a canvas does (`*.behavior.xdef.ts`), read as a tree of states, transitions, variables and node actions, and changed where each value is written — TypeScript kept as its author wrote it, comments and all. A file that would not compile is refused whole, each problem at its place with the way out; a canvas running a file whose process loads the directory goes on with the new one at its next event, a gesture under way kept.",
  operations: [
    {
      name: "behavior.check",
      effect: "read",
      summary: "A file's behaviours — each with its states as a tree, its transitions in order (from, on, when, to, do, each with its node), variables, node actions and priority — or every problem at its line, column and pointer with the way out",
      params: [
        { name: "file", type: "path", doc: "a <name>.behavior.xdef.ts of the directory" },
        { name: "behavior", type: "string", doc: "one of its behaviours alone", optional: true },
      ],
      result: "json",
      examples: [{ op: "behavior.check", file: "note.behavior.xdef.ts" }],
      keywords: "read list statechart gesture states transitions compile validate",
    },
    {
      name: "behavior.set",
      effect: "reversible",
      summary: "Set one value: a designed node's `property` by `node`, or by `file` and a JSON `pointer`. A transition's `from` or `on` moves it to that state or event, last there; a `name` renames; null takes an optional member out",
      params: [
        { name: "value", type: "json", doc: "the new value (null: an optional member taken out)" },
        { name: "node", type: "string", doc: "a node's address, as `tree` gives it (with `property`)", optional: true },
        { name: "property", type: "string", doc: "the property's name, as `props` gives it (with `node`)", optional: true },
        { name: "file", type: "path", doc: "a <name>.behavior.xdef.ts (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "the value's JSON pointer in what the module defines: /note/states/idle/on/tap/to (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [
        { op: "behavior.set", node: "note/note/transitions/0", property: "to", value: "held" },
        { op: "behavior.set", file: "note.behavior.xdef.ts", pointer: "/note/priority", value: 50 },
      ],
      keywords: "change edit condition when do operation event state priority",
    },
    {
      name: "behavior.insert",
      effect: "reversible",
      summary: "Insert a state ({name, …}; the first in its parent is its initial one), a transition ({from, on, …}) at `index`, a variable ({name, type}), a node action ({name, do, …}) or a behaviour ({name, states, …}) into the node that holds its kind; or a value into the list at `file` and `pointer`",
      params: [
        { name: "value", type: "json", doc: "what to insert, with its name (a transition: with its `from` and `on`) (or `from`)", optional: true },
        { name: "from", type: "string", doc: "a behaviour, state, transition, variable or action of the same file: a copy of it is put in, under a name of its own", optional: true },
        { name: "index", type: "integer", doc: "before which transition: earlier ones of a state win on the same event (none: at the end; what is named has no order)", optional: true },
        { name: "node", type: "string", doc: "the node it goes into: `<file>/<behaviour>/states` or a state, `…/transitions`, `…/vars`, `…/actions`, `<file>`", optional: true },
        { name: "file", type: "path", doc: "a <name>.behavior.xdef.ts (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "the list's JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [
        { op: "behavior.insert", node: "note/note/transitions", value: { from: "idle", on: "tap", when: "hit != null", do: ["select(hit.node)"] } },
        { op: "behavior.insert", node: "note/note/states", value: { name: "held", at: [240, 40] } },
      ],
      keywords: "add new create state transition variable action behaviour",
    },
    {
      name: "behavior.remove",
      effect: "reversible",
      summary: "Take out a state, a transition, a variable, a node action or a behaviour by `node`, or the value at `file` and `pointer`; refused when what is left does not compile (a transition still going to the state)",
      params: [
        { name: "node", type: "string", doc: "its address, as `tree` gives it", optional: true },
        { name: "file", type: "path", doc: "a <name>.behavior.xdef.ts (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "its JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [{ op: "behavior.remove", node: "note/note/transitions/2" }],
      keywords: "delete",
    },
    {
      name: "behavior.move",
      effect: "reversible",
      summary: "Move a transition before another of its state on the same event (their order is their priority), or a state into another parent; by `node` into `into` at `index`, or by `file` and `pointer` into the list `to`",
      params: [
        { name: "index", type: "integer", doc: "before which transition, as they are before the move (none: last; a state has no order)", optional: true },
        { name: "node", type: "string", doc: "its address (with `into`)", optional: true },
        { name: "into", type: "string", doc: "the node it goes into (with `node`)", optional: true },
        { name: "file", type: "path", doc: "a <name>.behavior.xdef.ts (with `pointer` and `to`)", optional: true },
        { name: "pointer", type: "string", doc: "its JSON pointer (with `file`)", optional: true },
        { name: "to", type: "string", doc: "the list's JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [{ op: "behavior.move", node: "note/note/transitions/1", into: "note/note/transitions", index: 0 }],
      keywords: "reorder priority nest parent",
    },
    {
      name: "behavior.rename",
      effect: "reversible",
      summary: "Give a state, a variable, a node action or a behaviour another name, with what names it in its behaviour: transitions' `to`, `initial`, a variable in every expression",
      params: [
        { name: "to", type: "string", doc: "the new name" },
        { name: "node", type: "string", doc: "its address", optional: true },
        { name: "file", type: "path", doc: "a <name>.behavior.xdef.ts (with `pointer`: the key alone is renamed)", optional: true },
        { name: "pointer", type: "string", doc: "the member's JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [{ op: "behavior.rename", node: "note/note/states/held", to: "pressed" }],
      keywords: "name refactor",
    },
    {
      name: "behavior.edit",
      effect: "reversible",
      summary: "Several changes of one file as one: each a request of behavior.set, .insert, .remove, .move or .rename, worked out on the text the ones before it left; the file is compiled and written once, and taken back as one",
      params: [{ name: "edits", type: "json", doc: "the changes in order, each as its own request" }],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [
        {
          op: "behavior.edit",
          edits: [
            { op: "behavior.insert", node: "note/note/states", value: { name: "held" } },
            { op: "behavior.insert", node: "note/note/transitions", value: { from: "idle", on: "pointer_down", when: "hit != null", to: "held", do: ["capture()"] } },
            { op: "behavior.insert", node: "note/note/transitions", value: { from: "held", on: "pointer_up", to: "idle" } },
          ],
        },
      ],
      keywords: "batch transaction several together",
    },
  ],
  tasks: [
    {
      name: "change-a-gesture",
      summary: "Read a behaviour, change what a transition does, and check it",
      doc: "`behavior.check` answers each behaviour's states and transitions in order, each transition with its `node`. A transition is taken when its event comes in its state (or a state inside it) and its `when` holds, the first of them that does; `do` is an operation or a list of them (`move(hit.node, delta.world)`), `to` the state it goes to (none: it stays). Set a property by the transition's `node`; what does not compile is refused with its place and the way out, the file as it was. The answer's `undo` is the request that takes it back.",
      steps: [
        { op: "behavior.check", file: "note.behavior.xdef.ts" },
        { op: "behavior.set", node: "note/note/transitions/0", property: "when", value: "hit != null && mods.alt" },
        { op: "behavior.check", file: "note.behavior.xdef.ts" },
      ],
    },
    {
      name: "add-a-state",
      summary: "Add a state with the transitions into and out of it, as one change",
      doc: "A state alone is reached by nothing, and a transition to a state that is not there does not compile: put both in one `behavior.edit`, in the order they build on each other. A press is the behaviour's only if a `pointer_down` transition does `capture()`; it holds it until `pointer_up` or `pointer_cancel`, so answer both.",
      steps: [
        {
          op: "behavior.edit",
          edits: [
            { op: "behavior.insert", node: "note/note/states", value: { name: "held", at: [240, 40] } },
            { op: "behavior.insert", node: "note/note/transitions", value: { from: "idle", on: "pointer_down", when: "hit != null", to: "held", do: ["capture()"] } },
            { op: "behavior.insert", node: "note/note/transitions", value: { from: "held", on: "pointer_up", to: "idle" } },
            { op: "behavior.insert", node: "note/note/transitions", value: { from: "held", on: "pointer_cancel", to: "idle" } },
          ],
        },
        { op: "behavior.check", file: "note.behavior.xdef.ts" },
      ],
    },
  ],
});
