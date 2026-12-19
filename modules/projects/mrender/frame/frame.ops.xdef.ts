// A frame's operations as a subject of the agent kernel (D-162, D-173): what
// an Agent does with the picture a program draws, whoever made its content —
// see which layers it is made of, take its pixels, and go from a pixel back to
// the layer and the object that drew it. ops-gen makes the table
// (src/catalog.cppm) and the listings (src/frame.ops.json, frame.ops.md);
// effects are openas's, admission is meng.agent.control's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "frame",
  module: "mrender.frame",
  namespace: "mrender",
  generated: "src",
  doc: "See which layers a frame is made of, take its pixels, and go from a pixel back to what drew it. Ask `subjects` first: the subject `frame` says what it can do (observation, the source of what it puts out) and what it cannot, control and time, which are its producers' (`ui`, `world`) and so is changing what is drawn. Vectors (a layer as SVG) are the display list's: `mrender.vector`'s SVG writer, and omui's `ui.capture` with `format: \"svg\"`.",
  operations: [
    {
      name: "frame.layers",
      effect: "read",
      summary: "The frame's size, its pixels' hash, and its layers from the back: each one's name, how much it drew, what it could not draw, whether it keeps what drew each pixel",
      result: "json",
    },
    {
      name: "frame.capture",
      effect: "read",
      summary: "The pixels as drawn — the whole frame or a region of it — as a PNG in base64; at most 4 megapixels a request",
      params: [{ name: "region", type: "json", doc: "[x, y, width, height] in the frame's pixels (the whole frame when none is given)", optional: true }],
      result: "json",
      cost: "frame",
    },
    {
      name: "frame.at",
      effect: "read",
      summary: "What drew a pixel: its colour, and the chain from it back — the topmost layer that keeps what drew each pixel, and that layer's object there; of a layer in three dimensions also the instance, its mesh and material, the cluster, the triangle, the depth and the normal",
      params: [{ name: "at", type: "json", doc: "[x, y] in the frame's pixels" }],
      result: "json",
    },
  ],
  tasks: [
    {
      name: "see-what-the-frame-is-made-of",
      summary: "Read the frame's size and its layers from the back",
      doc: "`frame.layers` gives the size, the pixels' hash and the layers from the back. A layer that reports missing images or glyphs, or effects skipped, did not draw all it was asked to: say so before judging the picture. Compare by hash first: two frames with the same hash are the same picture, and no pixels need be read. After a change made through a producer's subject, the frame's hash changes only if the picture did.",
      steps: [
        { op: "frame.layers" },
      ],
    },
    {
      name: "look-at-the-pixels",
      summary: "Take a corner of the frame as a picture",
      doc: "Read the part in question: `frame.capture` with a `region`; the whole frame only when the whole is in question (at most 4 megapixels a request). What an agent reviews is what a person sees: the capture is the target's own pixels, not a second rendering.",
      steps: [
        { op: "frame.layers" },
        { op: "frame.capture", region: [0, 0, 8, 8] },
      ],
    },
    {
      name: "ask-what-drew-a-pixel",
      summary: "Go from a pixel back to the layer and the object that drew it",
      doc: "For \"what is this?\", `frame.at` a pixel gives its colour and the chain back: the layer, and that layer's object. Take the object to its producer: an interface's object is a node (`ui.drew` at the same place says which, and where it was built), a world's an entity. An empty chain means no object drew there (a background, or a layer that keeps no ids); `frame.layers` says which layers keep them.",
      steps: [
        { op: "frame.at", at: [30, 70] },
      ],
    },
  ],
});
