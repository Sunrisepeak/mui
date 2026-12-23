// The animation designer's cases: as an agent asks them, without a `timeline` subject beside it (a check holds the
// plugin alone) — the clips and keys of nothing, a clip chosen and the snap set, each taken back.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "clips-without-a-timeline",
      steps: [
        { ask: { op: "animation.timeline.clips" }, gives: { rows: [] } },
        { ask: { op: "animation.timeline.clips", of: "promo", time: 1 }, gives: { rows: [] } },
      ],
    },
    {
      name: "keys-without-a-timeline",
      steps: [
        { ask: { op: "animation.timeline.keyed", of: "promo" }, gives: { rows: [] } },
        { ask: { op: "animation.timeline.curves", of: "promo" }, gives: { rows: [] } },
        { ask: { op: "animation.timeline.properties", of: "promo" }, gives: { rows: [] } },
        { ask: { op: "animation.timeline.view", of: "promo" }, gives: { rows: [] } },
      ],
    },
    {
      name: "choose-then-undo",
      steps: [
        { ask: { op: "animation.timeline.choose", clip: "promo/picture/fight" }, gives: { clip: "promo/picture/fight" } },
        { ask: { op: "undo" } },
        { ask: { op: "animation.timeline.choose", clip: 3 }, fails: "failed" },
      ],
    },
    {
      name: "snap-then-undo",
      steps: [
        { ask: { op: "animation.timeline.snap", frames: 5 }, gives: { frames: 5 } },
        { ask: { op: "undo" } },
        { ask: { op: "animation.timeline.snap", frames: 0 }, fails: "failed" },
      ],
    },
  ],
});
