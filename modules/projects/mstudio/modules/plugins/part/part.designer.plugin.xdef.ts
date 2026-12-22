// part.designer: a part designed (D-417, acceptance 5) — the plate in the 3D viewport, its faces named under the pointer
// and chosen by a click; the chosen face's name, radius or length and the dimension that holds it, changed there and seen
// the next frame; the parameters; and the sketch drawn flat, its points dragged through the solver. Every change is the
// subject `part`'s own request, solved before it is written and taken back by the session's undo.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "part.designer",
  summary: "The part designer",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["part.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "part-designer", opens: ["part"], view: "ui/part-designer.view.xdef.ts" }] },
  activation: { kinds: ["part"], operations: ["part.designer.*"] },
  requires: ["mstudio.part@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
