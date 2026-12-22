// vector.tools' operations: what the vector tools read to show a shape's outline and its anchors, and the edits they
// make of it — each computed by the `vector` service and written through the shape's own property of type `path`.
import { defineOps } from "mlibs/define";

const where = [
  { name: "subject", type: "string", doc: "the designed subject the shape is in (none: document, hanim's)", optional: true },
  { name: "node", type: "string", doc: "the shape's address, as `tree` gives it (or `of`, as a view names it)", optional: true },
  { name: "of", type: "string", doc: "the shape's address, as an area of the view names it", optional: true },
  { name: "property", type: "string", doc: "its property of type `path` (none: its first)", optional: true },
];

export default defineOps({
  product: "vector.tools",
  module: "vector.tools",
  namespace: "vector_tools",
  doc: "The vector tools: `vector.tools.path` reads a shape's outline (its property of type `path`), its anchors and the box they lie in, `vector.tools.anchors` the anchors a row each; `vector.tools.draw` draws a shape or a pen's path into a domain as a new shape (hanim's documents: an object of `shape.path`); `vector.tools.edit` moves an anchor, turns a handle, puts an anchor on a segment, takes one out or makes it a corner or smooth; `vector.tools.combine` unites, subtracts, intersects or excludes a second shape into the first and takes the second out; `vector.tools.offset` grows or shrinks one. The outlines are computed by the `vector` service; every change is the domain's own request (the property's `write`, the kind's `remove`), and the answer's `undo` takes it back.",
  operations: [
    {
      name: "vector.tools.path",
      effect: "read",
      summary: "A shape's outline: its path data, its anchors (place, handles, kind) and segments, as one row",
      params: where,
      result: "json",
      examples: [{ op: "vector.tools.path", subject: "document", node: "shapes/objects/square" }],
    },
    {
      name: "vector.tools.anchors",
      effect: "read",
      summary: "A shape's anchors, a row each: its number, place and kind (corner, smooth, symmetric)",
      params: where,
      result: "json",
      examples: [{ op: "vector.tools.anchors", subject: "document", node: "shapes/objects/square" }],
    },
    {
      name: "vector.tools.draw",
      effect: "reversible",
      summary: "A new shape drawn into `into` (hanim: a document's objects): a shape (`shape` rectangle, ellipse, polygon or star, as `vector.shape` takes it) or a pen's `points`, its outline about the shape's own origin, placed at `at`",
      params: [
        { name: "subject", type: "string", doc: "the designed subject (document: hanim's)" },
        { name: "into", type: "string", doc: "where it goes: a document's objects (`<doc>/objects`)" },
        { name: "id", type: "string", doc: "its id (none: the shape's kind, numbered to be new)", optional: true },
        { name: "shape", type: "json", doc: "as vector.shape takes it: { shape: \"star\", radius: 30, inner: 12, points: 5 }", optional: true },
        { name: "points", type: "json", doc: "a pen's clicks: [{ at: [x, y], out?: [x, y] }, …]", optional: true },
        { name: "closed", type: "boolean", doc: "a pen's path joined back to its first", optional: true },
        { name: "at", type: "json", doc: "where it stands, [x, y]", optional: true },
        { name: "fill", type: "string", doc: "its fill (#rrggbb; none: a grey)", optional: true },
      ],
      result: "json",
      undo: "the domain's remove of the shape (the answer's `undo`)",
      examples: [{ op: "vector.tools.draw", subject: "document", into: "shapes/objects", shape: { shape: "star", radius: 30, inner: 12, points: 5 }, at: [160, 60] }],
    },
    {
      name: "vector.tools.edit",
      effect: "reversible",
      summary: "An edit of a shape's anchors: `what` move (`anchor` to `to`), handle (`anchor`'s `side` to `to`, `mirror`), insert (on `segment` at `t`), remove (`anchor`) or kind (`anchor` made `kind`: corner, smooth, symmetric)",
      params: [
        ...where,
        { name: "what", type: "string", doc: "move, handle, insert, remove or kind" },
        { name: "anchor", type: "integer", doc: "the anchor's number (vector.tools.path)", optional: true },
        { name: "segment", type: "integer", doc: "insert's segment", optional: true },
        { name: "t", type: "number", doc: "insert's place along it, 0 … 1 excluded", optional: true },
        { name: "to", type: "json", doc: "move's and handle's [x, y]", optional: true },
        { name: "side", type: "string", doc: "handle's: in or out", optional: true },
        { name: "mirror", type: "string", doc: "handle's: none, angle or angle_and_length", optional: true },
        { name: "kind", type: "string", doc: "kind's: corner, smooth or symmetric", optional: true },
      ],
      result: "json",
      undo: "the property's write with the path before (the answer's `undo`)",
      examples: [{ op: "vector.tools.edit", subject: "document", node: "shapes/objects/square", what: "insert", segment: 0, t: 0.5 }],
    },
    {
      name: "vector.tools.combine",
      effect: "reversible",
      summary: "A second shape (`with`) combined into the first — unite, subtract, intersect or exclude, the second moved into the first's space by their `at` — and taken out",
      params: [
        ...where,
        { name: "with", type: "string", doc: "the second shape's address" },
        { name: "how", type: "string", doc: "unite, subtract, intersect or exclude" },
        { name: "keep", type: "boolean", doc: "the second left where it is (none: taken out)", optional: true },
      ],
      result: "json",
      undo: "the first's write with its path before, then the second put back (the answer's `undo`)",
      examples: [{ op: "vector.tools.combine", subject: "document", node: "shapes/objects/square", with: "shapes/objects/disc", how: "unite" }],
    },
    {
      name: "vector.tools.offset",
      effect: "reversible",
      summary: "A shape grown `distance` outward (shrunk below 0), its corners joined as `join` says",
      params: [
        ...where,
        { name: "distance", type: "number", doc: "units outward; below 0 inward" },
        { name: "join", type: "string", doc: "miter, round, bevel or square (miter when absent)", optional: true },
      ],
      result: "json",
      undo: "the property's write with the path before (the answer's `undo`)",
      examples: [{ op: "vector.tools.offset", subject: "document", node: "shapes/objects/square", distance: 4, join: "round" }],
    },
  ],
  tasks: [
    {
      name: "draw-and-join",
      summary: "Draw a star, then make one shape of two",
      doc: "`vector.tools.draw` puts a shape where it is asked; `vector.tools.combine` unites two (or takes one from the other), curves kept as curves; `vector.tools.path` reads the outline that came out.",
      steps: [
        { op: "vector.tools.draw", subject: "document", into: "shapes/objects", shape: { shape: "star", radius: 30, inner: 12, points: 5 }, at: [160, 60] },
        { op: "vector.tools.combine", subject: "document", node: "shapes/objects/square", with: "shapes/objects/disc", how: "unite" },
        { op: "vector.tools.path", subject: "document", node: "shapes/objects/square" },
      ],
    },
  ],
});
