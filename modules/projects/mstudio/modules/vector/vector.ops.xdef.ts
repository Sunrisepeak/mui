// The vector operations (the plan's ED9): what an Agent or a vector tool computes on a shape's outline — SVG path data
// in, path data out — through the subject `vector` of Meng Studio's workbench. Each is a function of what it is given:
// it writes nothing; a tool writes the result into a domain through the property's own `write` (a property of type
// `path`, meng.agent.design@1), so the domain records and takes it back. ops-gen makes the catalog
// (src/catalog/catalog.cppm), the listing (vector.ops.json) and the reference (vector.ops.md); effects are openas's.
import { defineOps } from "mlibs/define";

const d = { name: "d", type: "string", doc: "SVG path data: M L H V C S Q T A Z, absolute or relative" };

export default defineOps({
  product: "vector",
  module: "mstudio.vector",
  namespace: "mstudio::vector",
  doc: "Compute shapes' outlines as SVG path data: a shape or a pen's clicks made into a path; a path's anchors and handles read; an anchor moved, its handle turned (the other mirrored or not), one put on a segment without changing the curve, one taken out, one made a corner or smooth; two paths united, subtracted, intersected or excluded with their curves kept; a path offset. Each answers the new path data (`d`) and writes nothing: a tool writes it where it goes through the property's own `write` (a property of type `path`), which the domain records and takes back. Anchors and segments are numbered through the path; a closed contour's closing segment is its last.",
  generated: "src/catalog",
  operations: [
    {
      name: "vector.anchors",
      effect: "read",
      summary: "A path's anchors — each place, its in and out handles, its kind (corner, smooth, symmetric) and its contour — and how many segments it has",
      params: [d],
      result: "json",
      examples: [{ op: "vector.anchors", d: "M0 0 C10 0 20 10 20 20" }],
      keywords: "nodes points handles read",
    },
    {
      name: "vector.shape",
      effect: "read",
      summary: "A shape as a path: a rectangle (`at` its top left, `size`, corners rounded by `radius`), an ellipse (`at` its centre, `size` its radii), a regular polygon (`sides`) or a star (`points`, `inner` its inner radius), the last two about `at` with `radius`, `turn` in degrees",
      params: [
        { name: "shape", type: "string", doc: "rectangle, ellipse, polygon or star" },
        { name: "at", type: "json", doc: "[x, y]" },
        { name: "size", type: "json", doc: "a rectangle's [width, height]; an ellipse's radii [x, y]", optional: true },
        { name: "radius", type: "number", doc: "a rectangle's corner radius; a polygon's or a star's outer radius", optional: true },
        { name: "inner", type: "number", doc: "a star's inner radius", optional: true },
        { name: "sides", type: "integer", doc: "a polygon's sides (3 … 1024)", optional: true },
        { name: "points", type: "integer", doc: "a star's points (2 … 512)", optional: true },
        { name: "turn", type: "number", doc: "degrees, clockwise from the top", optional: true },
      ],
      result: "json",
      examples: [{ op: "vector.shape", shape: "star", at: [50, 50], radius: 40, inner: 16, points: 5 }],
      keywords: "rectangle ellipse circle polygon star draw make",
    },
    {
      name: "vector.pen",
      effect: "read",
      summary: "A pen's path: each point a click (`at`), a drag from it its `out` handle and the `in` handle opposite at the same length; `closed` joins the last to the first",
      params: [
        { name: "points", type: "json", doc: "[{ at: [x, y], out?: [x, y] }, …]" },
        { name: "closed", type: "boolean", doc: "joined back to the first", optional: true },
      ],
      result: "json",
      examples: [{ op: "vector.pen", points: [{ at: [0, 0] }, { at: [40, 0], out: [60, 20] }, { at: [40, 40] }], closed: true }],
      keywords: "draw bezier curve click drag",
    },
    {
      name: "vector.move",
      effect: "read",
      summary: "An anchor moved to `to`, its handles with it",
      params: [d, { name: "anchor", type: "integer", doc: "its number (vector.anchors)" }, { name: "to", type: "json", doc: "[x, y]" }],
      result: "json",
      examples: [{ op: "vector.move", d: "M0 0 L10 0 L10 10", anchor: 1, to: [12, -2] }],
      keywords: "drag node point",
    },
    {
      name: "vector.handle",
      effect: "read",
      summary: "An anchor's handle (`side` in or out) moved to `to`; the other turned opposite (`mirror` angle), turned and given its length (angle_and_length), or left (none)",
      params: [
        d,
        { name: "anchor", type: "integer", doc: "its number" },
        { name: "side", type: "string", doc: "in or out" },
        { name: "to", type: "json", doc: "[x, y]" },
        { name: "mirror", type: "string", doc: "none, angle or angle_and_length (none when absent)", optional: true },
      ],
      result: "json",
      examples: [{ op: "vector.handle", d: "M0 0 C0 10 10 10 10 0 C10 -10 20 -10 20 0", anchor: 1, side: "out", to: [14, -3], mirror: "angle" }],
      keywords: "bezier control tangent",
    },
    {
      name: "vector.insert",
      effect: "read",
      summary: "An anchor put on segment `segment` at `t` (between 0 and 1): the segment split there, the curve unchanged",
      params: [d, { name: "segment", type: "integer", doc: "its number" }, { name: "t", type: "number", doc: "where along it, 0 … 1 excluded" }],
      result: "json",
      keywords: "add node point split",
    },
    {
      name: "vector.remove",
      effect: "read",
      summary: "An anchor taken out: the segments around it become one, from the handle before the one and after the other; a contour keeps two anchors",
      params: [d, { name: "anchor", type: "integer", doc: "its number" }],
      result: "json",
      examples: [{ op: "vector.remove", d: "M0 0 L10 0 L10 10 L0 10 Z", anchor: 2 }],
      keywords: "delete node point",
    },
    {
      name: "vector.kind",
      effect: "read",
      summary: "An anchor made a corner (its handles taken in), smooth (handles opposite along the line between its neighbours) or symmetric (also of one length)",
      params: [d, { name: "anchor", type: "integer", doc: "its number" }, { name: "kind", type: "string", doc: "corner, smooth or symmetric" }],
      result: "json",
      examples: [{ op: "vector.kind", d: "M0 0 L10 0 L10 10 L0 10 Z", anchor: 1, kind: "smooth" }],
      keywords: "convert corner smooth tangent",
    },
    {
      name: "vector.transform",
      effect: "read",
      summary: "A path moved, scaled and turned: each point scaled by `scale` and turned by `turn` degrees about `about`, then moved `by`",
      params: [
        d,
        { name: "by", type: "json", doc: "[x, y] (none: not moved)", optional: true },
        { name: "scale", type: "json", doc: "[x, y] or a number (none: 1)", optional: true },
        { name: "turn", type: "number", doc: "degrees, clockwise in a y-down plane (none: 0)", optional: true },
        { name: "about", type: "json", doc: "[x, y] the scale and turn are about (none: the origin)", optional: true },
      ],
      result: "json",
      examples: [{ op: "vector.transform", d: "M0 0 L10 0 L10 10 Z", by: [5, 5], turn: 90, about: [5, 5] }],
      keywords: "translate move scale rotate flip place",
    },
    {
      name: "vector.combine",
      effect: "read",
      summary: "Two paths combined — unite, subtract (the second from the first), intersect or exclude — under the nonzero or even_odd rule, the result's curves cut from the originals' (each piece traced to where it came from), each contour from its top-left anchor",
      params: [
        d,
        { name: "with", type: "string", doc: "the second path's data" },
        { name: "how", type: "string", doc: "unite, subtract, intersect or exclude" },
        { name: "rule", type: "string", doc: "nonzero or even_odd (nonzero when absent)", optional: true },
      ],
      result: "json",
      examples: [{ op: "vector.combine", d: "M0 0 L20 0 L20 20 L0 20 Z", with: "M10 10 L30 10 L30 30 L10 30 Z", how: "unite" }],
      keywords: "boolean union difference intersection xor pathfinder",
    },
    {
      name: "vector.offset",
      effect: "read",
      summary: "A path moved `distance` outward (inward below 0), its corners joined as `join` says (miter, round, bevel, square); an open path made a band with `ends` (butt, square, round); each contour from its top-left anchor",
      params: [
        d,
        { name: "distance", type: "number", doc: "units outward; below 0 inward" },
        { name: "join", type: "string", doc: "miter, round, bevel or square (miter when absent)", optional: true },
        { name: "ends", type: "string", doc: "closed (an outline grown or shrunk), joined, butt, square or round (closed when absent)", optional: true },
      ],
      result: "json",
      examples: [{ op: "vector.offset", d: "M0 0 L20 0 L20 20 L0 20 Z", distance: 4, join: "round" }],
      keywords: "grow shrink outline stroke expand inset",
    },
  ],
  tasks: [
    {
      name: "edit-a-path",
      summary: "Read a path's anchors, put one on a curve and make it a corner",
      doc: "`vector.anchors` numbers the anchors and segments. `vector.insert` splits a segment where `t` says without changing the curve; `vector.kind` makes the new anchor a corner (its handles taken in, so lines meet there) or smooth again. Each answers the new `d`: write it through the shape's own `write` (its property of type `path`), which the domain takes back with its undo.",
      steps: [
        { op: "vector.anchors", d: "M0 0 C10 0 20 10 20 20" },
        { op: "vector.insert", d: "M0 0 C10 0 20 10 20 20", segment: 0, t: 0.5 },
      ],
    },
    {
      name: "combine-two-shapes",
      summary: "Make two shapes and unite them, curves kept",
      doc: "`vector.shape` makes each outline; `vector.combine` unites them (or subtracts, intersects, excludes), the result's curves cut from the originals', so a circle stays a circle where it shows.",
      steps: [
        { op: "vector.shape", shape: "ellipse", at: [20, 20], size: [20, 20] },
        { op: "vector.combine", d: "M0 0 L30 0 L30 30 L0 30 Z", with: "M20 0 C31.046 0 40 8.954 40 20 C40 31.046 31.046 40 20 40 C8.954 40 0 31.046 0 20 C0 8.954 8.954 0 20 0 Z", how: "unite" },
      ],
    },
  ],
});
