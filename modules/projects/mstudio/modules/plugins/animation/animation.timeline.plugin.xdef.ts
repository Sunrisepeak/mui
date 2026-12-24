// animation.timeline: the timeline designer (the design 2026-12-20 §17's plugins/animation) — a timeline's clips, their start and
// length dragged or typed, what plays at the area's moment. Written live by an agent through the plugin's design; `mstudio plugin check`
// runs it through Meng Studio's suite (mstudio.plugin.cts); `mstudio plugin dev` serves it, its changes at once.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "animation.timeline",
  summary: "The timeline designer: clips, keys and curves",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["animation.timeline.ops.xdef.ts"],
  entry: "main.ts",
  contributes: {
    editors: [
      {
        id: "animation-timeline",
        opens: ["timeline"],
        view: "ui/animation-timeline.view.xdef.ts",
        layout: {
          split: "column",
          sizes: [3, 2],
          children: [
            { area: "preview", editor: "preview", of: "@" },
            { area: "animation-timeline", editor: "animation-timeline", of: "@" },
          ],
        },
      },
    ],
    messages: {
      en: {
        editor: { "animation-timeline": "Animation designer" },
        title: "{$of} at {$moment} s",
        start: "start",
        length: "length",
        playing: "playing",
        keys: "the keys of every clip",
        curves: "{$clip}: its values over time",
        choose: "Choose a clip: its keyed values show here as curves.",
        values: "the chosen clip's values over time",
      },
      "zh-Hans": {
        editor: { "animation-timeline": "动画设计器" },
        title: "{$of} · 第 {$moment} 秒",
        start: "开始",
        length: "时长",
        playing: "播放中",
        keys: "每个片段的关键帧",
        curves: "{$clip}：数值随时间的变化",
        choose: "选一个片段，它的关键帧数值会在这里显示为曲线。",
        values: "选中片段的数值随时间的变化",
      },
    },
  },
  activation: { kinds: ["timeline"], operations: ["animation.timeline.*"] },
  requires: ["hanim.documents@^0.1"],  // its subject `timeline`, which it reads and each edit is a request of
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
