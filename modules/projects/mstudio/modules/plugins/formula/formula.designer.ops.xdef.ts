// formula.designer's operations: what the formula designer reads to show a formula as its terms and its source, and the
// edits it makes — each the domain's own request (a property's write, the objects' and the steps' inserts), taken back
// by the answer's `undo`.
import { defineOps } from "mlibs/define";

const subject = { name: "subject", type: "string", doc: "the designed subject the formula is in (none: document, hanim's)", optional: true };
const at = { name: "at", type: "string", doc: "the formula object's address, as an area of the view names it (hanim: `<doc>/objects/<id>`)" };

export default defineOps({
  product: "formula.designer",
  module: "formula.designer",
  namespace: "formula_designer",
  doc: "The formula designer: `formula.designer.formulas` lists a document's formula objects with their LaTeX, `formula.designer.written` gives one formula's source, `formula.designer.terms` its terms as a tree, a row each (its address, kind, depth and own LaTeX); `formula.designer.term` writes one term's LaTeX in place, `formula.designer.source` the whole source, and the other follows; `formula.designer.preview` is the picture's identity at a moment, which changes with them; `formula.designer.derive` lays a derivation out as steps, each a formula object of its own, the program morphing one into the next by structure. Each change answers the requests that take it back (`undo`).",
  operations: [
    {
      name: "formula.designer.formulas", effect: "read", summary: "A document's formula objects, a row each: its address, id and LaTeX",
      params: [subject, { name: "of", type: "string", doc: "the document (hanim: its name)", optional: true }], result: "json",
      examples: [{ op: "formula.designer.formulas", of: "equation" }],
    },
    {
      name: "formula.designer.written", effect: "read", summary: "A formula's whole LaTeX source, one row",
      params: [subject, { name: "of", type: "string", doc: "the formula object's address (hanim: `<doc>/objects/<id>`)", optional: true }], result: "json",
      examples: [{ op: "formula.designer.written", of: "equation/objects/eq" }],
    },
    {
      name: "formula.designer.terms", effect: "read", summary: "A formula's terms as a tree, a row each in reading order: its address, kind, depth and own LaTeX",
      params: [subject, { name: "of", type: "string", doc: "the formula object's address (hanim: `<doc>/objects/<id>`)", optional: true }], result: "json",
      examples: [{ op: "formula.designer.terms", of: "equation/objects/eq" }],
    },
    {
      name: "formula.designer.term", effect: "reversible", summary: "One term's LaTeX written in place (`latex`): the formula's source changes there alone, and its picture with it",
      params: [subject, { name: "term", type: "string", doc: "the term's address, as formula.designer.terms gives it (`equation/objects/eq/0`)" }, { name: "latex", type: "string" }],
      result: "json", undo: "the formula's source before (the answer's `undo`)",
      examples: [{ op: "formula.designer.term", term: "equation/objects/eq/0", latex: "3" }],
    },
    {
      name: "formula.designer.source", effect: "reversible", summary: "The formula's whole LaTeX source written: its terms follow",
      params: [subject, at, { name: "latex", type: "string" }], result: "json", undo: "the source before (the answer's `undo`)",
      examples: [{ op: "formula.designer.source", at: "equation/objects/eq", latex: "2x + 5 = 9" }],
    },
    {
      name: "formula.designer.preview", effect: "read", summary: "The document's picture at a moment, by its identity (a hash) and size: what an edit of a term or the source changes",
      params: [subject, { name: "of", type: "string", doc: "the document" }, { name: "time", type: "number", doc: "the moment (none: 0)", optional: true }], result: "json",
      examples: [{ op: "formula.designer.preview", of: "equation" }],
    },
    {
      name: "formula.designer.derive", effect: "reversible",
      summary: "A derivation laid out: each step a formula object of its own (`<id>-<n>`, a morph's target, at the formula's place) and, from the second step on, a copy of the step before (`<id>-<n>-from`) that takes it over unseen, since a formula morphs with one other; the program holds each step `hold` seconds, then morphs it into the next by structure over `change` seconds",
      params: [
        subject, at,
        { name: "steps", type: "json", doc: "the steps after the formula, each its LaTeX: [\"2x = 4\", \"x = 2\"]" },
        { name: "hold", type: "number", doc: "seconds each step is held (none: 0.6)", optional: true },
        { name: "change", type: "number", doc: "seconds of each morph (none: 1)", optional: true },
      ],
      result: "json", undo: "the steps and objects removed, the last first (the answer's `undo`)",
      examples: [{ op: "formula.designer.derive", at: "equation/objects/eq", steps: ["2x = 4", "x = 2"] }],
    },
  ],
  tasks: [
    {
      name: "change-one-term",
      summary: "Change one term of a formula and see that the picture changed",
      doc: "`formula.designer.terms` lists a formula's terms with their addresses; `formula.designer.term` writes one, the rest of the source untouched; `formula.designer.preview` answers a hash of the picture, another one now.",
      steps: [
        { op: "formula.designer.terms", of: "equation/objects/eq" },
        { op: "formula.designer.term", term: "equation/objects/eq/0", latex: "3" },
        { op: "formula.designer.preview", of: "equation" },
      ],
    },
  ],
});
