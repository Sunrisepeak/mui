// An icon of the style by its name ("undo", "search"), or one of its own as path data in a square of 24: drawn at its
// size in one of the theme's colours, among words and numbers — in a tool's button, a row, a head.
import { defineContract } from "openmui/define";

export default defineContract({
  icon: {
    role: "image",
    spec: "0.1",
    doc: "An icon of the style by its name, at its size, in one of the theme's colours.",
    props: {
      name: { type: "string", default: "", doc: "The style's icon, or path data in a square of 24." },
      size: { type: "f64", default: 16, doc: "Its side." },
      color: { type: "string", default: "text_muted", doc: "A theme token or #rrggbb." },
      label: { type: "string", default: "", doc: "What it says to a reader; empty: decoration, not in the tree's words." },
    },
    parts: { shape: {} },
  },
});
