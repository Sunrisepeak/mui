// skeleton.designer: the skeleton designer (the plan's DS5) — of a rig in the plane, its bones as a tree, added, turned
// and taken out, its weights painted, its constraints and clips; of a character in a document's world, its joints turned
// and put elsewhere by hand, what they look at and reach for, its clips one after another. Every change is the
// subject's own request (hanim's `rig` and `document`), so the subject records it and takes it back.
// `mstudio plugin check` runs it through Meng Studio's suite, hanim's rigs beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "skeleton.designer",
  summary: "The skeleton designer: bones, weights, constraints and clips",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["skeleton.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "skeleton-designer", opens: ["rig", "joints"], view: "ui/skeleton-designer.view.xdef.ts" }] },
  activation: { kinds: ["rig", "joints"], operations: ["skeleton.designer.*"] },
  // hanim's documents: their subjects `rig` and `document`, which every edit is a request of.
  requires: ["hanim.documents@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
