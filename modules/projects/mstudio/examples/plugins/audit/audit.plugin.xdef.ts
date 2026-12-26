import { definePlugin } from "mstudio/define";

// A view for whoever reviews (the role `reviewer`): what is likely wrong in an animation document, each finding with its
// node, pressed to select it. It reads and changes nothing but the selection.
export default definePlugin({
  name: "audit",
  summary: "What is likely wrong in an animation document",
  version: "0.1.0",
  role: "view",
  tier: "script",
  design: "meng.agent.design@1",
  catalogs: ["audit.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "audit", opens: ["document"], view: "ui/audit.view.xdef.ts" }] },
  activation: { kinds: ["document"], operations: ["audit.*"] },
  requires: ["hanim.documents@^0.1", "contrast@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "200ms", memory: "16MB" },
});
