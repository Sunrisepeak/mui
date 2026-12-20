// machine.designer: the state machine designer (plan 2026-12-21 DS2) — a machine's states and transitions drawn as a
// graph (omui.ui.graph's `graph_editor`), what is active at the area's moment of its trial, the inputs and what each
// layer plays then. Every edit is the machine's own request (hanim's `machine` subject). `mstudio plugin check` runs
// it through Meng Studio's suite (mstudio.plugin.cts), hanim's documents beside it over `fixtures/` (the example button).
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "machine.designer",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["machine.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "machine-designer", opens: ["machine"], view: "ui/machine-designer.view.xdef.ts" }] },
  activation: { kinds: ["machine"], operations: ["machine.designer.*"] },
  requires: ["hanim.documents@^0.1"],  // its subject `machine`, which every edit is a request of
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
