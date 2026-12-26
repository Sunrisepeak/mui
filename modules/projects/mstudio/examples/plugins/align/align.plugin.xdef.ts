import { definePlugin } from "mstudio/define";

// A view for whoever arranges (the role `author`): the selected nodes of any domain that says where it draws them,
// lined up and spread out. Each gesture is the domain's own writes, taken back as one.
export default definePlugin({
  name: "align",
  summary: "The selected nodes lined up and spread out",
  version: "0.1.0",
  role: "view",
  tier: "script",
  design: "meng.agent.design@1",
  catalogs: ["align.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "align", opens: ["space"], view: "ui/align.view.xdef.ts" }] },
  activation: { kinds: ["space"], operations: ["align.*"] },
  requires: ["hanim.documents@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "100ms", memory: "8MB" },
});
