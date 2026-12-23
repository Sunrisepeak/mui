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
  contributes: {
    editors: [{ id: "vector-tools", opens: ["object"], view: "ui/vector-tools.view.xdef.ts" }],
    messages: {
      en: {
        editor: { "vector-tools": "Vector tools" },
        title: "{$of}: {$count} anchors, {$segments} segments",
        grow: "Grow 4",
        shrink: "Shrink 4",
        outline: "The outline of {$of}",
        anchors: "Anchors",
        anchor: "{$index} · {$place} · {$kind}",
        kind: { corner: "corner", smooth: "smooth", symmetric: "symmetric" },
        to_smooth: "Smooth",
        to_corner: "Corner",
        split: "Split after",
        remove: "Remove",
      },
      "zh-Hans": {
        editor: { "vector-tools": "矢量工具" },
        title: "{$of}：{$count} 个锚点，{$segments} 段",
        grow: "外扩 4",
        shrink: "内缩 4",
        outline: "{$of} 的轮廓",
        anchors: "锚点",
        anchor: "{$index} · {$place} · {$kind}",
        kind: { corner: "尖角", smooth: "平滑", symmetric: "对称" },
        to_smooth: "改为平滑",
        to_corner: "改为尖角",
        split: "在后面分割",
        remove: "删除",
      },
    },
  },
  activation: { kinds: ["object"], operations: ["vector.tools.*"] },
  // hanim's documents: the shapes it draws into and edits; the vector service: the outlines it computes.
  requires: ["hanim.documents@^0.1", "mstudio.vector@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
