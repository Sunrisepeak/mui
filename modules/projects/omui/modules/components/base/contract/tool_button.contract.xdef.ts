// A control of a tool bar: a quiet button made of what it holds — an icon, a word, a number, faces — lit under the
// pointer and while what it opened is open. In a row that folds what it holds takes part in the row's order: a word
// leaves before its icon, by their priorities.
import { defineContract } from "openmui/define";

export default defineContract({
  tool_button: {
    role: "button",
    spec: "0.1",
    doc: "A quiet button made of what it holds, for tool bars and the heads of areas.",
    children: "any",
    props: {
      label: { type: "string", default: "", doc: "Its name: what it holds is not read." },
      selected: { type: "bool", default: false, bindable: true, doc: "On: what it opened is open, what it turns on is on." },
      disabled: { type: "bool", default: false },
    },
    events: { activated: { args: {} } },
    actions: { activate: { effect: "reversible" } },
    keys: { "Enter|Space": "activate" },
    parts: { background: {}, focus_ring: {} },
    motion: { background: "motion.fast" },
  },
});
