// The formula designer's cases, as an agent asks them, over their fixture (`fixtures/`: a hanim document with the
// equation 2x + 3 = 7 and a 2 × 2 matrix) with hanim's documents beside it: the formulas and the equation's terms read;
// one term written in place, the source and the picture changing with it, taken back; the whole source written, the
// terms following, taken back; one cell of the matrix written (its term `0.body.cell.1.1.0`: the parentheses' body,
// row 1, column 1); a derivation of two steps laid out (each step's formula, and a copy of the first step for the second
// morph) and taken back.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "read-the-equation",
      steps: [
        { ask: { op: "formula.designer.formulas", of: "equation" }, gives: { rows: [{ id: "eq", latex: "2x + 3 = 7" }, { id: "m" }] } },
        { ask: { op: "formula.designer.terms", of: "equation/objects/eq" }, gives: { rows: [{ address: "0", latex: "2" }, { address: "1" }, { address: "2", latex: "+" }, { address: "3", latex: "3" }, { address: "4", latex: "=" }, { address: "5", latex: "7" }] } },
        { ask: { op: "formula.designer.terms" }, gives: { rows: [] } },
        { ask: { op: "formula.designer.written", of: "equation/objects/eq" }, gives: { rows: [{ latex: "2x + 3 = 7" }] } },
        { ask: { op: "formula.designer.written" }, gives: { rows: [] } },
      ],
    },
    {
      name: "a-term-in-place-then-undo",
      steps: [
        { ask: { op: "formula.designer.term", term: "equation/objects/eq/3", latex: "5" }, gives: { latex: "2x + 5 = 7" } },
        { ask: { op: "formula.designer.terms", of: "equation/objects/eq" }, gives: { rows: [{ latex: "2" }, {}, { latex: "+" }, { latex: "5" }, { latex: "=" }, { latex: "7" }] } },
        { ask: { op: "undo" } },
        { ask: { op: "formula.designer.formulas", of: "equation" }, gives: { rows: [{ id: "eq", latex: "2x + 3 = 7" }, { id: "m" }] } },
      ],
    },
    {
      name: "the-source-then-undo",
      steps: [
        { ask: { op: "formula.designer.source", at: "equation/objects/eq", latex: "x^2 = 9" }, gives: { latex: "x^2 = 9" } },
        { ask: { op: "formula.designer.terms", of: "equation/objects/eq" }, gives: { rows: [{ address: "0", kind: "scripts" }, { address: "0.base", latex: "x" }, { address: "0.sup", latex: "2" }, { address: "1", latex: "=" }, { address: "2", latex: "9" }] } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "a-cell-of-the-matrix",
      steps: [
        { ask: { op: "formula.designer.term", term: "equation/objects/m/0.body.cell.1.1.0", latex: "5" }, gives: { latex: "\\begin{pmatrix} 1 & 2 \\\\ 3 & 5 \\end{pmatrix}" } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "derive-then-undo",
      steps: [
        { ask: { op: "formula.designer.derive", at: "equation/objects/eq", steps: ["2x = 4", "x = 2"] }, gives: { steps: 2, last: "eq-3" } },
        { ask: { op: "formula.designer.formulas", of: "equation" }, gives: { rows: [{ id: "eq" }, { id: "m" }, { id: "eq-2", latex: "2x = 4" }, { id: "eq-3", latex: "x = 2" }, { id: "eq-2-from", latex: "2x = 4" }] } },
        { ask: { op: "undo" } },
        { ask: { op: "formula.designer.formulas", of: "equation" }, gives: { rows: [{ id: "eq" }, { id: "m" }] } },
      ],
    },
  ],
});
