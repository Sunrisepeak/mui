// animation.timeline's operations: what the animation designer reads to draw a timeline — its clips, every clip's keyed
// properties, the chosen clip's curves and properties, what the views are fitted to — and its two settings.
import { defineOps } from "mlibs/define";

const of = { name: "of", type: "string", doc: "the timeline (its name, as the `timeline` subject's tree has it)", optional: true } as const;

export default defineOps({
  product: "animation.timeline",
  module: "animation.timeline",
  namespace: "animation_timeline",
  doc: "The animation designer: `animation.timeline.clips` reads a timeline's clips (where each starts, how long, what plays at a moment) from the design service's `timeline` subject; `keyed`, `curves` and `properties` read every clip's keyed properties, the chosen clip's as curves and its other properties; its view writes as the person's requests (a clip's start and length the timeline's own `timeline.edit`, keys through `studio.keys`); `choose` picks the clip whose curves and properties show and `snap` sets how many frames a drag steps by.",
  operations: [
    {
      name: "animation.timeline.clips",
      effect: "read",
      summary: "A timeline's clips as the designer draws them: each with its track, where it starts and how long it is (seconds), whether it plays at the moment, whether it is the chosen one, and the step a drag takes",
      params: [of, { name: "time", type: "number", doc: "the moment the area shows (seconds)", optional: true }],
      result: "json",
      examples: [{ op: "animation.timeline.clips", of: "promo", time: 1 }],
    },
    {
      name: "animation.timeline.keyed",
      effect: "read",
      summary: "Every clip's keyed properties, a row each on the timeline's time (a key at the clip's start plus its own time), with where it is written (`at`, `property`, `offset`): the dope sheet's rows",
      params: [of],
      result: "json",
      examples: [{ op: "animation.timeline.keyed", of: "promo" }],
    },
    {
      name: "animation.timeline.curves",
      effect: "read",
      summary: "The chosen clip's keyed properties as curves of value over the timeline's time: the curve editor's rows",
      params: [of],
      result: "json",
      examples: [{ op: "animation.timeline.curves", of: "promo" }],
    },
    {
      name: "animation.timeline.properties",
      effect: "read",
      summary: "The chosen clip's other properties: each name and value, and whether it is a number written by its request",
      params: [of],
      result: "json",
      examples: [{ op: "animation.timeline.properties", of: "promo" }],
    },
    {
      name: "animation.timeline.view",
      effect: "read",
      summary: "What the views are fitted to: the timeline's end and frames a second, the chosen clip's start and end, the range of its values",
      params: [of],
      result: "json",
      examples: [{ op: "animation.timeline.view", of: "promo" }],
    },
    {
      name: "animation.timeline.choose",
      effect: "reversible",
      summary: "Chooses the clip whose curves and properties the designer shows (empty: none)",
      params: [{ name: "clip", type: "string", doc: "a clip's address, as the `timeline` subject's tree has it (`promo/picture/fight`)" }],
      result: "json",
      undo: "the same operation with the clip chosen before (its answer's `undo`)",
      examples: [{ op: "animation.timeline.choose", clip: "promo/picture/fight" }],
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
  tasks: [
    {
      name: "look-at-the-timing",
      summary: "See what plays when: the clips as they stand at a moment, and the curves behind them",
      doc: "`animation.timeline.clips` gives a row a clip, with its address, start and end; `animation.timeline.choose` shows one, and `animation.timeline.curves` its keys. A clip is moved by the document's own `timeline.edit`, on the grid `animation.timeline.snap` sets.",
      steps: [
        { op: "animation.timeline.clips", of: "promo", time: 1 },
        { op: "animation.timeline.choose", clip: "promo/picture/fight" },
        { op: "animation.timeline.curves", of: "promo" },
        { op: "animation.timeline.snap", frames: 5 },
      ],
    },
  ],
});
