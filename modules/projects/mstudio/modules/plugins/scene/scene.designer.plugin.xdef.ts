// scene.designer: the 3D designer (the plan's DS4) — a world a domain places in three dimensions (meng.agent.design@1's
// facet `world`: hanim's documents, meng's worlds) seen and edited through omui.ui.viewport: its nodes moved, turned and sized by their handles (the
// kernel's `place`), new nodes added by the world's own kind, a node's material painted, the camera aimed at a node.
// Every change is the domain's own request, so the domain records it and takes it back. `mstudio plugin check` runs it
// through Meng Studio's suite, hanim's documents beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "scene.designer",
  summary: "The 3D scene designer",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["scene.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: {
    editors: [
      {
        id: "scene-designer",
        opens: ["world"],
        view: "ui/scene-designer.view.xdef.ts",
        layout: {
          split: "row",
          sizes: [3, 1],
          children: [
            { area: "scene", editor: "scene-designer", of: "@" },
            { area: "properties", editor: "properties" },
          ],
        },
      },
    ],
    messages: {
      en: {
        editor: { "scene-designer": "3D designer" },
        title: "{$of} at {$moment} s",
        box: "Box",
        sphere: "Sphere",
        cylinder: "Cylinder",
        world: "The world {$of}",
        nodes: "Nodes",
        warm: "Warm",
        cool: "Cool",
        light: "Light",
        rougher: "Rougher",
        smoother: "Smoother",
        look: "Look at",
      },
      "zh-Hans": {
        editor: { "scene-designer": "三维设计器" },
        title: "{$of} · 第 {$moment} 秒",
        box: "方块",
        sphere: "球",
        cylinder: "圆柱",
        world: "世界 {$of}",
        nodes: "节点",
        warm: "暖色",
        cool: "冷色",
        light: "浅色",
        rougher: "更粗糙",
        smoother: "更光滑",
        look: "对准它",
      },
    },
  },
  activation: { kinds: ["world"], operations: ["scene.designer.*"] },
  // hanim's documents: its cases' worlds (`fixtures/`); a world of meng's opens in it too.
  requires: ["hanim.documents@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
