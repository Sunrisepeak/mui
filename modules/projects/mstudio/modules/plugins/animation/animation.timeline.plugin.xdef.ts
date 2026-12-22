// animation.timeline: the timeline designer (the design 2026-12-20 §17's plugins/animation) — a timeline's clips, their start and
// length dragged or typed, what plays at the area's moment. Written live by an agent through the plugin's design; `mstudio plugin check`
// runs it through Meng Studio's suite (mstudio.plugin.cts); `mstudio plugin dev` serves it, its changes at once.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "animation.timeline",
  summary: "The timeline designer: clips, keys and curves",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["animation.timeline.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "animation-timeline", opens: ["timeline"], view: "ui/animation-timeline.view.xdef.ts" }] },
  activation: { kinds: ["timeline"], operations: ["animation.timeline.*"] },
  requires: ["hanim.documents@^0.1"],  // its subject `timeline`, which it reads and each edit is a request of
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
