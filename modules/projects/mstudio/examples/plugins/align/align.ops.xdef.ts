import { defineOps } from "mlibs/define";

const of = { name: "of", type: "string", doc: "the picture they are in: a document (none: the first node's)", optional: true } as const;
const nodes = { name: "nodes", type: "json", doc: "their addresses (the align view hands the person's selection; none: nothing to line up)", optional: true } as const;
const subject = { name: "subject", type: "string", doc: "the domain (none: `document`)", optional: true } as const;

export default defineOps({
  product: "align",
  doc: "Line up and spread out what a picture draws: nodes by their boxes at the picture's start, moved by the properties their domain says move them. A gesture is one change with one `undo`.",
  operations: [
    {
      name: "align.boxes", effect: "read", summary: "Where the nodes are drawn, a row each", result: "json", params: [of, nodes, subject],
      examples: [{ op: "align.boxes", nodes: ["row/objects/one", "row/objects/two"] }],
    },
    {
      name: "align.to", effect: "reversible", summary: "Line the nodes up on an edge or a middle of the box that holds them all", result: "json", undo: "the answer's `undo`",
      params: [{ name: "edge", type: "string", values: ["left", "center", "right", "top", "middle", "bottom"] }, of, nodes, subject],
      examples: [{ op: "align.to", edge: "middle", nodes: ["row/objects/one", "row/objects/two", "row/objects/three"] }],
    },
    {
      name: "align.spread", effect: "reversible", summary: "Spread the nodes so that the gaps between them are the same, the first and the last where they are", result: "json", undo: "the answer's `undo`",
      params: [{ name: "along", type: "string", values: ["x", "y"] }, of, nodes, subject],
      examples: [{ op: "align.spread", along: "x", nodes: ["row/objects/one", "row/objects/two", "row/objects/three"] }],
    },
  ],
  tasks: [
    {
      name: "make-a-row",
      summary: "Put three nodes on one line, the same gap between them",
      doc: "align.boxes tells where they are drawn; align.to brings their middles to one line, and align.spread makes the gaps equal. Each answers one `undo` for all it moved.",
      steps: [
        { op: "align.boxes", nodes: ["row/objects/one", "row/objects/two", "row/objects/three"] },
        { op: "align.to", edge: "middle", nodes: ["row/objects/one", "row/objects/two", "row/objects/three"] },
        { op: "align.spread", along: "x", nodes: ["row/objects/one", "row/objects/two", "row/objects/three"] },
      ],
    },
  ],
});
