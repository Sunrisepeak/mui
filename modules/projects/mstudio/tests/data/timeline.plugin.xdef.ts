// A view plugin's manifest, as the design's §9.1 writes one.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "animation.timeline",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  design: "meng.agent.design@1",
  catalogs: ["timeline.ops.xdef.ts"],
  entry: "main.ts",
  contributes: {
    editors: [{ id: "timeline", opens: ["timeline"], view: "ui/timeline.ts" }],
    panels: [{ id: "keys", view: "ui/keys.ts", place: "right" }],
    widgets: [{ type: "ease", view: "ui/ease-widget.ts" }],
    settings: { snap: { type: "duration", default: 0.0166 } },
  },
  activation: { kinds: ["timeline"], operations: ["timeline.*"] },
  requires: ["hanim.design@^0.1"],
  effects: ["read", "reversible"],
});
