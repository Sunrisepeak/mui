// animation.timeline's operations: what the timeline designer reads to draw a timeline, and its one setting.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "animation.timeline",
  module: "animation.timeline",
  namespace: "animation_timeline",
  doc: "The timeline designer: `animation.timeline.clips` reads a timeline's clips (where each starts, how long, what plays at a moment) from the design service's `timeline` subject; its view writes a clip's start and length as the person's requests (the timeline's own `timeline.edit`); `animation.timeline.snap` sets how many frames a drag steps by.",
  operations: [
    {
      name: "animation.timeline.clips",
      effect: "read",
      summary: "A timeline's clips as the designer draws them: each with its track, where it starts and how long it is (seconds), whether it plays at the moment, and the step a drag takes",
      params: [
        { name: "of", type: "string", doc: "the timeline (its name, as the `timeline` subject's tree has it)", optional: true },
        { name: "time", type: "number", doc: "the moment the area shows (seconds)", optional: true },
      ],
      result: "json",
      examples: [{ op: "animation.timeline.clips", of: "promo", time: 1 }],
    },
    {
      name: "animation.timeline.snap",
      effect: "reversible",
      summary: "How many frames a drag of a clip's start or length steps by (1: every frame)",
      params: [{ name: "frames", type: "integer", doc: "1 to 120" }],
      result: "json",
      undo: "the same operation with the frames before (its answer's `undo`)",
      examples: [{ op: "animation.timeline.snap", frames: 5 }],
    },
  ],
});
