// The vector tools' cases, as an agent asks them, over their fixtures (`fixtures/`: three shapes of a hanim document,
// a square and a disc drawn as paths, a ball as a circle) with hanim's documents and the vector service beside them: an
// outline read and one there is not, an anchor put on a segment and taken back, the disc united into the square and
// both taken back, a star drawn and taken out again, the square grown and taken back.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "read-the-square",
      steps: [
        { ask: { op: "vector.tools.path", subject: "document", node: "shapes/objects/square" }, gives: { rows: [{ key: "path", count: 4, segments: 4 }] } },
        { ask: { op: "vector.tools.anchors", of: "shapes/objects/square" }, gives: { rows: [{ key: "anchor.0", kind: "corner" }, { key: "anchor.1" }, { key: "anchor.2" }, { key: "anchor.3" }] } },
        { ask: { op: "vector.tools.path", subject: "document", node: "shapes/objects/ball" }, fails: "failed" },
        { ask: { op: "vector.tools.path" }, gives: { rows: [] } },
      ],
    },
    {
      name: "split-then-undo",
      steps: [
        { ask: { op: "vector.tools.edit", subject: "document", node: "shapes/objects/square", what: "insert", segment: 0, t: 0.5 }, gives: { d: "M-30 -30 L0 -30 L30 -30 L30 30 L-30 30 Z" } },
        { ask: { op: "vector.tools.path", of: "shapes/objects/square" }, gives: { rows: [{ count: 5 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "vector.tools.path", of: "shapes/objects/square" }, gives: { rows: [{ count: 4 }] } },
      ],
    },
    {
      name: "unite-then-undo",
      steps: [
        { ask: { op: "vector.tools.combine", subject: "document", node: "shapes/objects/square", with: "shapes/objects/disc", how: "unite" } },
        { ask: { op: "vector.tools.path", of: "shapes/objects/disc" }, fails: "failed" },
        { ask: { op: "undo" } },
        { ask: { op: "vector.tools.path", of: "shapes/objects/disc" }, gives: { rows: [{ count: 4 }] } },
      ],
    },
    {
      name: "draw-then-undo",
      steps: [
        { ask: { op: "vector.tools.draw", subject: "document", into: "shapes/objects", shape: { shape: "star", radius: 20, inner: 8, points: 5 }, at: [180, 40] }, gives: { id: "star" } },
        { ask: { op: "vector.tools.path", of: "shapes/objects/star" }, gives: { rows: [{ count: 10 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "vector.tools.path", of: "shapes/objects/star" }, fails: "failed" },
      ],
    },
    {
      name: "grow-then-undo",
      steps: [
        { ask: { op: "vector.tools.offset", of: "shapes/objects/square", distance: 4 }, gives: { d: "M-34 -34 L34 -34 L34 34 L-34 34 Z" } },
        { ask: { op: "undo" } },
      ],
    },
  ],
});
