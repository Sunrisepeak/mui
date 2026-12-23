// formula.designer: the formula designer (the plan's DS3) — a formula object of a designed subject (hanim's documents:
// an object whose shape is a `formula`) as its tree of terms and as its LaTeX source, each editing the other: a term's
// own LaTeX written in place, or the whole source; the picture follows. A derivation is laid out as steps: each a
// formula object of its own, the program morphing one into the next by structure. Every change is the domain's own
// request, so the domain records it and takes it back. `mstudio plugin check` runs it through Meng Studio's suite,
// hanim's documents beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "formula.designer",
  summary: "The formula designer: LaTeX, its terms and its derivations",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["formula.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: {
    editors: [{ id: "formula-designer", opens: ["object", "term"], view: "ui/formula-designer.view.xdef.ts" }],
    messages: {
      en: {
        editor: { "formula-designer": "Formula designer" },
        title: "The formula {$of}",
        latex: "LaTeX",
        source: "the formula's source",
        terms: "Terms",
        term: "the term {$address}",
      },
      "zh-Hans": {
        editor: { "formula-designer": "公式设计器" },
        title: "公式 {$of}",
        latex: "LaTeX",
        source: "公式的源码",
        terms: "各项",
        term: "项 {$address}",
      },
    },
  },
  activation: { kinds: ["term"], operations: ["formula.designer.*"] },
  // hanim's documents: the formulas it shows and edits.
  requires: ["hanim.documents@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
