// A script plugin: notes on a design's nodes, kept by asking the workbench (it has no store of its own).
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "notes",
  version: "0.1.0",
  role: "service",
  tier: "script",
  catalogs: ["notes.ops.xdef.ts"],
  entry: "main.ts",
  activation: { operations: ["notes.*"] },
  effects: ["read", "reversible"],
});
