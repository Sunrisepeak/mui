// machine.designer: the state machine designer (plan 2026-12-21 DS2, CV1.9) — a statechart's states and transitions
// drawn as a graph (omui.ui.graph's `graph_editor`): an animation state machine (hanim's `machine` subject), with what is
// active at the area's moment of its trial, the inputs and what each layer plays then; or a canvas's behaviour (omui's
// `behavior`), with its variables and what it does without leaving a state. Every edit is the subject's own request.
// `mstudio plugin check` runs it through Meng Studio's suite (mstudio.plugin.cts), the project's documents beside it over
// `fixtures/` (the example button, a card carried on a canvas).
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "machine.designer",
  summary: "The state machine designer",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  catalogs: ["machine.designer.ops.xdef.ts"],
  entry: "main.ts",
  contributes: {
    editors: [
      {
        id: "machine-designer",
        opens: ["machine", "behavior"],
        view: "ui/machine-designer.view.xdef.ts",
        layout: {
          split: "row",
          sizes: [3, 1],
          children: [
            { area: "machine", editor: "machine-designer", of: "@" },
            { area: "properties", editor: "properties" },
          ],
        },
      },
    ],
    messages: {
      en: {
        editor: { "machine-designer": "State machine designer" },
        title: "{$of} at {$moment} s",
        top: "Top",
        states: "The states of {$of}",
        inputs: "Inputs",
        variables: "Variables",
        sources: "Playing",
        stays: "Without leaving",
        source: "{$source} ({$state}) at {$time} s × {$weight}",
        fired: "fired",
        fire: "Fire",
        turn: "Turn over",
      },
      "zh-Hans": {
        editor: { "machine-designer": "状态机设计器" },
        title: "{$of} · 第 {$moment} 秒",
        top: "回到顶层",
        states: "{$of} 的状态",
        inputs: "输入",
        variables: "变量",
        sources: "正在播放",
        stays: "不离开状态的",
        source: "{$source}（{$state}）· 第 {$time} 秒 × {$weight}",
        fired: "已触发",
        fire: "触发",
        turn: "翻转",
      },
    },
  },
  activation: { kinds: ["machine", "behavior"], operations: ["machine.designer.*"] },
  requires: ["hanim.documents@^0.1", "omui.behaviors@^0.1"],  // their subjects `machine` and `behavior`, which every edit is a request of
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },
  author: "agent:claude",
});
