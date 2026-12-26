// The view documents' operations (VD1): what an Agent does with a directory's interfaces written as data —
// `*.view.xdef.ts` and `*.view.xdef.json` — as the subject `view` (omui.viewdoc.design), a designed subject
// (meng.agent.design@1) whose tree, properties and picture a generic editor shows. A change is spliced into the
// document's own text where the value is written, and the whole document read before anything is written. ops-gen makes
// the catalog (src/design/catalog.cppm), the listing and the reference (src/design/view.ops.json, view.ops.md);
// effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "view",
  module: "omui.viewdoc.design",
  namespace: "omui::viewdoc::design",
  generated: "src/design",
  doc: "Design interfaces written as data: a directory's view documents (`*.view.xdef.ts`, `*.view.xdef.json`, and those below `ui/` and `plugins/<name>/ui/`), read as a tree of addressed elements — `<document>/<id>/…`, with `if`/`else`, `for`, `slot`, signals and models as nodes of their own kinds — each with its properties typed by its component's contract, and changed where each value is written: TypeScript kept as its author wrote it, comments and all. A document that would not read is refused whole, each problem at its place with the way out.",
  operations: [
    {
      name: "view.check",
      effect: "read",
      summary: "A document read: its kind, its elements by node with type and id, its signals and models, its warnings — or every problem at its line, column and pointer with the way out",
      params: [{ name: "file", type: "path", doc: "a <name>.view.xdef.ts or .json of the directory" }],
      result: "json",
      examples: [{ op: "view.check", file: "counter.view.xdef.ts" }],
      keywords: "read list interface layout elements validate compile",
    },
    {
      name: "view.set",
      effect: "reversible",
      summary: "Set one value: a designed node's `property` by `node`, or by `file` and a JSON `pointer`. A property given by an expression, a binding or a message takes a new text of it; an object `{expr|bind|tr|value}` or another value replaces it whole; null takes an optional member out",
      params: [
        { name: "value", type: "json", doc: "the new value (null: an optional member taken out)" },
        { name: "node", type: "string", doc: "a node's address, as `tree` gives it (with `property`)", optional: true },
        { name: "property", type: "string", doc: "the property's name, as `props` gives it (with `node`)", optional: true },
        { name: "file", type: "path", doc: "a document (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "the value's JSON pointer in what the module defines: /view/root/props/gap (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [
        { op: "view.set", node: "counter/root/go", property: "text", value: "Start" },
        { op: "view.set", file: "counter.view.xdef.ts", pointer: "/view/root/props/gap", value: 12 },
      ],
      keywords: "change edit text colour size label style property",
    },
    {
      name: "view.insert",
      effect: "reversible",
      summary: "Put an element into another (or into an if's then or else), a signal, model or interface property into its section; or a copy `from` a node. Every element put in without an `id` is given one, a button or a text without content its name",
      params: [
        { name: "value", type: "json", doc: "what to insert: an element {type, id?, props?, children?}, or a signal, model or property by `name` (or `from`)", optional: true },
        { name: "from", type: "string", doc: "a node of a document of the directory: a copy of it is put in, under an id of its own", optional: true },
        { name: "before", type: "string", doc: "the element it goes before, by its address or its last word: the same place whatever others put in meanwhile (none: at the end)", optional: true },
        { name: "index", type: "integer", doc: "in place of `before`: before which element, by its number", optional: true },
        { name: "node", type: "string", doc: "the node it goes into: an element, `…/then`, `…/else`, `<document>/signals`, `…/models`", optional: true },
        { name: "file", type: "path", doc: "a document (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "the list's JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [
        { op: "view.insert", node: "counter/root", value: { type: "button", id: "reset", props: { text: "Reset" } } },
        { op: "view.insert", node: "counter/root", before: "counter/root/go", from: "counter/root/go" },
      ],
      keywords: "add new create element button text column row copy duplicate signal model",
    },
    {
      name: "view.remove",
      effect: "reversible",
      summary: "Take out an element, an if, a for, a slot, an else, a signal, a model or an interface property; refused when what is left does not read (an expression still naming the signal)",
      params: [
        { name: "node", type: "string", doc: "its address, as `tree` gives it", optional: true },
        { name: "file", type: "path", doc: "a document (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "its JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [{ op: "view.remove", node: "counter/root/go" }],
      keywords: "delete",
    },
    {
      name: "view.move",
      effect: "reversible",
      summary: "Move an element into another, before the one at `index`; by `node` into `into`, or by `file` and `pointer` into the list `to`",
      params: [
        { name: "index", type: "integer", doc: "before which element, as they are before the move" },
        { name: "node", type: "string", doc: "its address (with `into`)", optional: true },
        { name: "into", type: "string", doc: "the node it goes into (with `node`)", optional: true },
        { name: "file", type: "path", doc: "a document (with `pointer` and `to`)", optional: true },
        { name: "pointer", type: "string", doc: "its JSON pointer (with `file`)", optional: true },
        { name: "to", type: "string", doc: "the list's JSON pointer (with `file`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [{ op: "view.move", node: "counter/root/go", into: "counter/root/bar", index: 0 }],
      keywords: "reorder nest parent layout",
    },
    {
      name: "view.edit",
      effect: "reversible",
      summary: "Several changes of one document as one: each a request of view.set, .insert, .remove or .move, worked out on the text the ones before it left; the document is read and written once, and taken back as one",
      params: [{ name: "edits", type: "json", doc: "the changes in order, each as its own request" }],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`",
      examples: [
        {
          op: "view.edit",
          edits: [
            { op: "view.insert", node: "counter/root", value: { type: "row", id: "bar", props: { gap: 8 } } },
            { op: "view.insert", node: "counter/root/bar", value: { type: "button", id: "reset", props: { text: "Reset" } } },
          ],
        },
      ],
      keywords: "batch transaction several together",
    },
  ],
  tasks: [
    {
      name: "change-an-interface",
      summary: "Read an interface, change a property or add an element, and check it",
      doc: "`tree` lists a document's elements by address; `props` gives an element's properties with the request that sets each. Set a text, a size or a colour by `view.set`; add an element with `view.insert` into the one that holds it. What would not read is refused with its place and the way out, the file as it was. The answer's `undo` is the request that takes it back.",
      steps: [
        { op: "view.check", file: "counter.view.xdef.ts" },
        { op: "view.set", node: "counter/root/go", property: "text", value: "Start" },
        { op: "view.check", file: "counter.view.xdef.ts" },
      ],
    },
    {
      name: "add-a-row-of-buttons",
      summary: "Add a row with its buttons as one change",
      doc: "Put a container and what goes in it into one `view.edit`, in the order they build on each other: the later changes address what the earlier ones made by the ids given.",
      steps: [
        {
          op: "view.edit",
          edits: [
            { op: "view.insert", node: "counter/root", value: { type: "row", id: "bar", props: { gap: 8 } } },
            { op: "view.insert", node: "counter/root/bar", value: { type: "button", id: "reset", props: { text: "Reset" } } },
          ],
        },
        { op: "view.check", file: "counter.view.xdef.ts" },
      ],
    },
  ],
});
