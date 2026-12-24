// The audition's operations (convergence plan RC3.3, D-204): a composition of three projects' parts — a hanim
// timeline's keyed gain, meng.audio's mixer and bus, an omui view that shows it — so it lives with the toolchain
// whole, meng, not with any one of them. ops-gen makes the catalog (src/catalog/catalog.cppm), the listing
// (audition.ops.json) and the reference (audition.ops.md).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "audition",
  module: "meng.audition",
  namespace: "meng::audition",
  doc: "A timeline's gain automation heard and seen, offline: the curve drives a real audio bus under a reference tone, and a headless omui view shows it frame by frame — a WAV, a contact sheet, an animation and a report. The operation is `meng audition.automation FILE --track T --clip C --out PREFIX`: one report out; exit 0 done, 1 failed with why, 2 a wrong request.",
  generated: "src/catalog",
  operations: [
    {
      name: "audition.automation",
      effect: "reversible",
      summary: "One timeline gain curve auditioned on a 220 Hz reference tone, offline (no window or device): a WAV, a PNG sheet, a WebP and a report",
      params: [
        { name: "file", type: "path", doc: "a timeline: a .timeline.xdef.ts module, or its .timeline.xdef.json" },
        { name: "track", type: "string", doc: "the exact track name" },
        { name: "clip", type: "string", doc: "the exact clip name" },
        { name: "out", type: "path", doc: "the outputs' prefix; its parent directory must exist" },
        { name: "property", type: "string", doc: "the keyed gain property (gain)", optional: true },
        { name: "seconds", type: "integer", doc: "whole seconds to audition, 1 … 10 (2)", optional: true },
        { name: "fps", type: "integer", doc: "an exact timeline rate, 1 … 120 (60); the sound is the same", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "delete the files written",
    },
  ],
  tasks: [
    {
      name: "audition-a-gain-curve",
      summary: "Hear and see a clip's gain automation offline and check it follows its keys",
      doc: "Name the track and clip exactly as the timeline does; the property is `gain` unless the clip keys another. Run it with `seconds` covering the clip and `fps` at the timeline's rate. The report's `observations` give the gain at each frame's time, which follows the keys (holds where a key holds, eases where it eases). The contact sheet (`PREFIX.png`) and the animation (`PREFIX.webp`) show the playhead and the level moving as the curve does. The sound (`PREFIX.wav`, its `pcm_hash`) is the same at any `fps`: the view only reads. The timeline is the one being worked on.",
      steps: [
        { op: "audition.automation", file: "curve.timeline.xdef.ts", track: "music", clip: "fade", out: "out/fade", seconds: 2, fps: 60 },
      ],
    },
  ],
});
