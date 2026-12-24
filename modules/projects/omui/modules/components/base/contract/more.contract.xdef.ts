// The way to what its row has not the room for: in a row that folds (`overflow: "fold"`, openmui V-8) it is there only
// while something is left out. A press lists that, each by its name; choosing one is a press on it, and what it opens
// opens here.
import { defineContract } from "openmui/define";

export default defineContract({
  more: {
    role: "button",
    spec: "0.1",
    doc: "The way to what a row that folds left out: there while something is, a press lists it.",
    props: {
      label: { type: "string", default: "More", doc: "Its name." },
    },
    actions: { activate: { effect: "reversible", doc: "Lists what was left out, or closes the list." } },
    keys: { "Space|Enter|Down": "activate" },
    parts: { surface: {} },
  },
});
