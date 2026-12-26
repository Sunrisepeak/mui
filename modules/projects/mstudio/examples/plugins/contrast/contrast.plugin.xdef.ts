import { definePlugin } from "mstudio/define";

// A service in a script: no face, no state; what a person or another plugin asks of two colours.
export default definePlugin({
  name: "contrast",
  summary: "Whether an ink reads on a paper, and the nearest one that does",
  version: "0.1.0",
  role: "service",
  tier: "script",
  catalogs: ["contrast.ops.xdef.ts"],
  entry: "main.ts",
  activation: { operations: ["contrast.*"] },
  effects: ["read"],
  budget: { time: "20ms", memory: "4MB" },
});
