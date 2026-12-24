// The status bar's making: designed by three agents in an open window, played again from the record of their work.
// `mstudio render` (out/making.webm).
import { film } from "meng/video";
import { closes, opens } from "./shots/words";

const TITLE = 3.6, DRAWN = 27.1, WRITTEN = 9, CLOSES = 3.6, OVER = 0.4;
/** The window they worked in, at a size its words are read at. */
const seen = { size: [1280, 720] as [number, number], scale: 1.5, theme: "dark" as const };

export default film({
  doc: "How Meng Studio's status bar was designed in its own window, from the record of the work.",
  size: [1920, 1080],
  fps: 60,
  cut: [
    { animation: opens, seconds: TITLE },
    { work: "data/drawn.timeline.xdef.ts", seconds: DRAWN, dissolve: OVER, with: seen },
    { work: "data/written.timeline.xdef.ts", seconds: WRITTEN, dissolve: OVER, with: seen },
    { animation: closes, seconds: CLOSES, dissolve: OVER },
  ],
});
