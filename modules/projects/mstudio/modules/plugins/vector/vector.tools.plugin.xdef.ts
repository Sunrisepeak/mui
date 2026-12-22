// vector.tools: the vector tools (the plan's ED9) — shapes and a pen's path drawn into a domain, a shape's anchors and
// handles edited, shapes combined (unite, subtract, intersect, exclude) and offset. The outlines are computed by
// Meng Studio's `vector` service (mstudio.vector, over mlibs.geom); every change is written through the domain's own
// property of type `path` (meng.agent.design@1), so the domain records it and takes it back. `mstudio plugin check`
// runs it through Meng Studio's suite, hanim's documents beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "vector.tools",
  summary: "The vector tools: shapes, pen paths, anchors and combinations",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["vector.tools.ops.xdef.ts"],
  entry: "main.ts",
  contributes: { editors: [{ id: "vector-tools", opens: ["object"], view: "ui/vector-tools.view.xdef.ts" }] },
  activation: { kinds: ["object"], operations: ["vector.tools.*"] },
  // hanim's documents: the shapes it draws into and edits; the vector service: the outlines it computes.
  requires: ["hanim.documents@^0.1", "mstudio.vector@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
