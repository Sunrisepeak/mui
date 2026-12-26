// world.panel: a world played from the editor (the world plan's WO15) — a world document of meng's (the domain
// `meng.world`, the one subject `world`) played and stopped, stepped, its seats listed with who sits in each and sat in
// by the person (Meng Studio's `studio.sit`, through the person's own session), and what its design leads to: the
// events of its consequences, as the timeline marks them. `mstudio plugin check` runs it through Meng Studio's suite,
// meng's worlds beside it over `fixtures/`.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "world.panel",
  summary: "A world played from the editor: seats, steps and consequences",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["world.panel.ops.xdef.ts"],
  entry: "main.ts",
  contributes: {
    editors: [{ id: "world-panel", opens: ["world"], view: "ui/world-panel.view.xdef.ts" }],
    messages: {
      en: {
        editor: { "world-panel": "World panel" },
        title: "The world {$of}",
        play: "Play",
        step: "Step",
        stop: "Stop",
        seats: "Seats",
        empty: "{$at} · {$view} · empty",
        taken: "{$at} · {$view} · {$sitter}",
        sit: "Sit",
        leave: "Leave",
        events: "Consequences",
        touch: "{$time} s · {$one} touches {$other}",
        part: "{$time} s · {$one} parts from {$other}",
      },
      "zh-Hans": {
        editor: { "world-panel": "世界面板" },
        title: "世界 {$of}",
        play: "播放",
        step: "单步",
        stop: "停止",
        seats: "席位",
        empty: "{$at} · {$view} · 空着",
        taken: "{$at} · {$view} · {$sitter}",
        sit: "入座",
        leave: "离开",
        events: "会发生什么",
        touch: "{$time} 秒 · {$one} 碰到 {$other}",
        part: "{$time} 秒 · {$one} 离开 {$other}",
      },
    },
  },
  activation: { kinds: ["world"], operations: ["world.panel.*"] },
  requires: ["meng.world@^0.1"],
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
