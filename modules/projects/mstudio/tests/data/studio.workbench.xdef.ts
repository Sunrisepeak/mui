// A workbench: the canvas its home, a window of an outline, a preview beside the source, and the properties.
import { defineWorkbench } from "mstudio/define";

export default defineWorkbench({
  home: "canvas",
  windows: [{ id: "main", title: "Meng Studio", root: { split: "row", sizes: [1, 3, 1], children: [
    { area: "outline", editor: "outline" },
    { tabs: [{ area: "preview", editor: "preview", of: "bounce" }, { area: "source", editor: "source" }], active: 0 },
    { area: "properties", editor: "properties", state: { follows: "self" } },
  ] } }],
  canvas: { cards: [{ id: "bounce-card", editor: "preview", of: "bounce", x: 0, y: 0, w: 480, h: 320 }], zoom: 0.5 },
});
