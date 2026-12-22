import { definePlugin } from "mstudio/define";

// A domain in a script: a project's named colours as a design, so the outline and the properties edit them; its state is
// kept with the project.
export default definePlugin({
  name: "palette",
  summary: "The project's named colours, checked on each other",
  version: "0.1.0",
  role: "domain",
  tier: "script",
  design: "meng.agent.design@1",
  catalogs: ["palette.ops.xdef.ts"],
  entry: "main.ts",
  requires: ["contrast@^0.1"],
  activation: { operations: ["palette.*"], domains: ["palette"] },
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
});
