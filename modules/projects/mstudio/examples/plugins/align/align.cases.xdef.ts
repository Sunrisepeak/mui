// The align plugin's cases over its fixture: three shapes in a crooked row, by their boxes (one 40 square about
// (30, 60), a disc of 30 about (90, 100), a bar 60 by 20 about (250, 140)).
import { defineCases } from "mstudio/define";

const nodes = ["row/objects/one", "row/objects/two", "row/objects/three"];

export default defineCases({
  cases: [
    {
      name: "middle-then-undo",
      steps: [
        { ask: { op: "align.to", edge: "middle", nodes }, gives: { moved: 3 } },
        { ask: { op: "props", subject: "document", at: "row/objects/one", names: ["at"] }, gives: { properties: [{ name: "at", value: [30, 95] }] } },
        { ask: { op: "props", subject: "document", at: "row/objects/three", names: ["at"] }, gives: { properties: [{ value: [250, 95] }] } },
        { ask: { op: "undo" } },
        { ask: { op: "props", subject: "document", at: "row/objects/one", names: ["at"] }, gives: { properties: [{ value: [30, 60] }] } },
      ],
    },
    {
      name: "spread-then-undo",
      steps: [
        { ask: { op: "align.spread", along: "x", nodes }, gives: { moved: 1 } },
        { ask: { op: "props", subject: "document", at: "row/objects/two", names: ["at"] }, gives: { properties: [{ value: [135, 100] }] } },
        { ask: { op: "undo" } },
      ],
    },
    { name: "one-alone", steps: [{ ask: { op: "align.to", edge: "left", nodes: ["row/objects/one"] }, fails: "failed" }] },
  ],
});
