// The align view: the selected nodes a row each, a button a gesture. Every node has an explicit id; each button is the
// plugin's request, sent as the person's.
import { defineView } from "openmui/define";

const gesture = (id: string, label: string, verb: string, args: Record<string, string>) => ({ type: "button", id, props: { text: label, variant: "ghost" }, on: { activated: [{ verb, args: { ...args, nodes: "selection" } }] } });

export default defineView({
  omui: "0.1",
  view: {
    name: "Align",
    signals: { of: { type: "string", provided: true }, moment: { type: "double", provided: true }, selection: { type: "list", provided: true } },
    models: { boxes: "box" },
    root: {
      type: "column",
      id: "align",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        { type: "text", id: "title", props: { text: "Line up", style: "label" } },
        {
          type: "row", id: "across", props: { gap: 8 },
          children: [gesture("left", "Left", "align.to", { edge: "'left'" }), gesture("center", "Centre", "align.to", { edge: "'center'" }), gesture("right", "Right", "align.to", { edge: "'right'" })],
        },
        {
          type: "row", id: "down", props: { gap: 8 },
          children: [gesture("top", "Top", "align.to", { edge: "'top'" }), gesture("middle", "Middle", "align.to", { edge: "'middle'" }), gesture("bottom", "Bottom", "align.to", { edge: "'bottom'" })],
        },
        { type: "text", id: "spread.title", props: { text: "Spread", style: "label" } },
        { type: "row", id: "spread", props: { gap: 8 }, children: [gesture("spread-x", "Across", "align.spread", { along: "'x'" }), gesture("spread-y", "Down", "align.spread", { along: "'y'" })] },
        { type: "text", id: "nodes.title", props: { text: "Selected", style: "label" } },
        { for: "box", in: "boxes", body: [{ type: "text", props: { text: { expr: "box.shown" }, style: "caption" } }] },
      ],
    },
  },
});
