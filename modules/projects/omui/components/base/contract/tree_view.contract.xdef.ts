// A hierarchy (files, a table of contents, an organisation) from a model's rows, or a list of them (`rows`), each naming
// its parent (its `parent` field; none: a root) and its label (`label`, else `title`, else its key), and, where it has
// them, an `icon` before it (the style's by its name), a quieter `note` at its end, `dots` after that (a list of colours,
// or of participants by the number they came in) and a `doc`, what an item says of itself; a row whose rows are not given
// yet says how many (`children`), and they are given when it is opened (`toggled`). Each row an item of its own
// (`<id>/<key>`), a tree item expanded and collapsed, chosen by a press, the arrows (Right opens, Left closes or goes up)
// or an agent; several (`multiple`) with Ctrl and Shift; a right press outside the choice chooses first, so that a menu
// asked for there is about that row. Rows it holds are drawn as they come into view.
import { defineContract } from "openmui/define";

export default defineContract({
  tree_view: {
    role: "tree",
    spec: "0.1",
    doc: "A hierarchy from a model's rows, each a tree item opened, closed and chosen.",
    props: {
      model: { type: "string", default: "", doc: "The model whose rows it shows: each row's `parent` field names its parent's key." },
      rows: { type: "any", default: null, doc: "The rows themselves, where no model has them: a list of { key, parent, label, icon, note, dots, children, doc }." },
      value: { type: "string", default: "", bindable: true, doc: "The chosen row's key: of several, the one chosen last." },
      multiple: { type: "bool", default: false, doc: "Several rows chosen at once: Ctrl adds one or takes it out, Shift the rows up to one." },
      selected: { type: "list<string>", default: [], bindable: true, doc: "The chosen rows' keys, where several may be." },
      expanded: { type: "list<string>", default: [], bindable: true, doc: "The keys of the rows open." },
      label: { type: "string", default: "" },
    },
    events: {
      changed: { args: { value: "string" }, doc: "The choice changed: the row chosen last (`selected` has them all)." },
      activated: { args: { key: "string" } },
      hovered: { args: { key: "string" }, doc: "The row under the pointer changed (empty: none)." },
      toggled: { args: { key: "string", open: "bool" }, doc: "A row was opened or closed." },
    },
    actions: {
      set_value: { effect: "reversible", args: { value: "string" } },
      set_selected: { effect: "reversible", args: { keys: "any" }, doc: "Chooses these rows, a list of their keys." },
      set_expanded: { effect: "reversible", args: { key: "string", open: "bool" } },
    },
    keys: { Down: "next", Up: "previous", "Shift+Down": "extend_next", "Shift+Up": "extend_previous", Right: "open", Left: "close", "Enter|Space": "activate" },
    commands: {
      next: { doc: "Choose the row below." },
      previous: { doc: "Choose the row above." },
      extend_next: { doc: "Choose the row below too." },
      extend_previous: { doc: "Choose the row above too." },
      open: { doc: "Open the chosen row, or go to its first child." },
      close: { doc: "Close the chosen row, or go to its parent." },
      activate: { doc: "Activate the chosen row." },
    },
    parts: { row: {}, toggle: {}, icon: {}, label: {}, note: {}, dot: {} },
  },
});
