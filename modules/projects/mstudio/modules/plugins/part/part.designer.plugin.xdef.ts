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
  contributes: {
    editors: [
      {
        id: "part-designer",
        opens: ["part"],
        view: "ui/part-designer.view.xdef.ts",
        layout: {
          split: "row",
          sizes: [3, 1],
          children: [
            { area: "part", editor: "part-designer", of: "@" },
            { area: "properties", editor: "properties" },
          ],
        },
      },
    ],
    messages: {
      en: {
        editor: { "part-designer": "Part designer" },
        title: "{$part} · {$thickness} mm thick",
        title_face: "{$part} · {$thickness} mm thick · {$face}",
        part: "The part {$of}",
        face: { radius: "{$face} · radius {$size} mm", area: "{$face} · area {$size} mm²", length: "{$face} · length {$size} mm" },
        relation: { distance: "distance", radius: "radius", angle: "angle" },
        parameters: "Parameters",
        sketch: "Sketch {$step}: drag a point",
        sketch_named: "Sketch {$step} ({$name}): drag a point",
        lines: "the sketch",
        points: "the sketch's points",
      },
      "zh-Hans": {
        editor: { "part-designer": "零件设计器" },
        title: "{$part} · 厚 {$thickness} mm",
        title_face: "{$part} · 厚 {$thickness} mm · {$face}",
        part: "零件 {$of}",
        face: { radius: "{$face} · 半径 {$size} mm", area: "{$face} · 面积 {$size} mm²", length: "{$face} · 长 {$size} mm" },
        relation: { distance: "距离", radius: "半径", angle: "角度" },
        parameters: "参数",
        sketch: "草图 {$step}：拖动一个点",
        sketch_named: "草图 {$step}（{$name}）：拖动一个点",
        lines: "草图",
        points: "草图的点",
      },
    },
  },
  activation: { kinds: ["part"], operations: ["part.designer.*"] },
  requires: ["mstudio.part@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
