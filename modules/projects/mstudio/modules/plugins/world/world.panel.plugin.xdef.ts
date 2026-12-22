// world.panel: a world played from the editor (the world plan's WO15) — a world document of meng's (the domain
// `meng.world`, the one subject `world`) played and stopped, stepped, its seats listed with who sits in each and sat in
// by the person (Meng Studio's `studio.sit`, through the person's own session), and what its design leads to: the
// events of its consequences, as the timeline marks them. `mstudio plugin check` runs it through Meng Studio's suite,
// meng's worlds beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "world.panel",
  summary: "A world played from the editor: seats, steps and consequences",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["world.panel.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "world-panel", opens: ["world"], view: "ui/world-panel.view.xdef.ts" }] },
  activation: { kinds: ["world"], operations: ["world.panel.*"] },
  requires: ["meng.world@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
