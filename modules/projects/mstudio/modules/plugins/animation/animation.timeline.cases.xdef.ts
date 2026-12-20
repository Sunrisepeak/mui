// The timeline designer's cases: as an agent asks them, without a `timeline` subject beside it (a check holds the
// plugin alone) — the clips of nothing, the snap set and taken back.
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
      name: "snap-then-undo",
      steps: [
        { ask: { op: "animation.timeline.snap", frames: 5 }, gives: { frames: 5 } },
        { ask: { op: "undo" } },
        { ask: { op: "animation.timeline.snap", frames: 0 }, fails: "failed" },
      ],
    },
  ],
});
