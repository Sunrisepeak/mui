// A script plugin whose catalog declares more than its manifest allows.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "greedy", version: "0.1.0", role: "service", tier: "script",
  catalogs: ["greedy.ops.xdef.ts"], entry: "main.ts", effects: ["read"],
});
