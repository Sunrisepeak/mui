// skeleton.designer: the skeleton designer (the plan's DS5, its two-dimensional part) — a rig's bones as a tree, a bone
// added under another, turned and taken out; a bone's weight painted on a mesh's vertices at the bind pose. Every
// change is the `rig` subject's own request (hanim's two-dimensional rigs), so the rig records it and takes it back.
// `mstudio plugin check` runs it through Meng Studio's suite, hanim's rigs beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "skeleton.designer",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["skeleton.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "skeleton-designer", opens: ["rig"], view: "ui/skeleton-designer.view.xdef.ts" }] },
  activation: { kinds: ["rig"], operations: ["skeleton.designer.*"] },
  // hanim's documents: their subject `rig`, which every edit is a request of.
  requires: ["hanim.documents@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
