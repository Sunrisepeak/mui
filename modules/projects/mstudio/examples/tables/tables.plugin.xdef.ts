import { definePlugin } from "mstudio/define";

// A domain served by a program of its own: the workbench starts `bin/tables` in the project's directory and speaks to it
// a line at a time. Any editor over a design edits the tables.
export default definePlugin({
  name: "tables",
  summary: "The project's CSV tables, edited row by row",
  version: "0.1.0",
  role: "domain",
  tier: "service",
  design: "meng.agent.design@1",
  entry: "bin/tables",
  catalogs: ["tables.ops.xdef.ts"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "256MB" },
});
