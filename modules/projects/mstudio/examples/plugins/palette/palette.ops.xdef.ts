import { defineOps } from "mlibs/define";

const name = { name: "name", type: "string", doc: "the colour's name: a word" } as const;

export default defineOps({
  product: "palette",
  doc: "A project's colours by name — an ink, a paper, an accent — in one place: named, changed, checked against each other. Each change answers `undo`.",
  operations: [
    {
      name: "palette.set", effect: "reversible", summary: "Set a colour, or name a new one", result: "json", undo: "the answer's `undo`",
      params: [name, { name: "value", type: "string", doc: "#rrggbb" }, { name: "index", type: "integer", doc: "where a new one goes, from 0 (none: last)", optional: true }],
      examples: [{ op: "palette.set", name: "accent", value: "#1d4ed8" }],
    },
    {
      name: "palette.remove", effect: "reversible", summary: "Take a colour out", result: "json", undo: "the answer's `undo`",
      params: [name], examples: [{ op: "palette.remove", name: "accent" }],
    },
    {
      name: "palette.pairs", effect: "read", summary: "Every colour on every other, with its contrast and what it is enough for", result: "json", params: [],
      examples: [{ op: "palette.pairs" }],
    },
  ],
  tasks: [
    {
      name: "make-the-accent-readable",
      summary: "See which colours do not read on the paper, and take the nearest that does",
      doc: "palette.pairs lists each pair's contrast; the plugin `contrast` gives the nearest ink that is enough (contrast.fix); palette.set writes it.",
      steps: [{ op: "palette.pairs" }, { op: "palette.set", name: "accent", value: "#1d4ed8" }],
    },
  ],
});
