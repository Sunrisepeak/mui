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
        layout: { area: "scene", editor: "scene-designer", of: "@" },
      },
    ],
    messages: {
      en: {
        editor: { "scene-designer": "3D designer" },
        box: "Box",
        sphere: "Sphere",
        cylinder: "Cylinder",
        world: "The world {$of}",
        warm: "Warm",
        cool: "Cool",
        light: "Light",
        dark: "Dark",
        roughness: "Roughness",
        handles: "What the handles do",
        translate: "Move",
        rotate: "Turn",
        scale: "Size",
        look: "Look at",
      },
      "zh-Hans": {
        editor: { "scene-designer": "三维设计器" },
        box: "方块",
        sphere: "球",
        cylinder: "圆柱",
        world: "世界 {$of}",
        warm: "暖色",
        cool: "冷色",
        light: "浅色",
        dark: "深色",
        roughness: "粗糙度",
        handles: "手柄的作用",
        translate: "移动",
        rotate: "旋转",
        scale: "缩放",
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
