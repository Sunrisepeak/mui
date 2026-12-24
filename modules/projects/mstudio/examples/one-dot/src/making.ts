// The making: how the film was finished, by three at one canvas, played again from the record of their work
// (`data/making/`). `mstudio render src/making.ts`.
import { film } from "meng/video";
import { home } from "./shots/home";
import { closes, landed, opens } from "./shots/making";
import { bank } from "./sounds";

const TITLE = 3.8, PARTS = 30.1, WHOLE = 8, HOME = 4.5, CLOSES = 3.2, OVER = 0.4;
const whole = TITLE + PARTS - OVER, end = whole + WHOLE + HOME;
/** The window they worked in, at a size its words are read at. */
const seen = { size: [1280, 720] as [number, number], scale: 1.5 };

export default film({
  doc: "The making of One Dot, from the record of the work.",
  size: [1920, 1080],
  fps: 30,
  cut: [
    opens,
    { work: "data/making.timeline.xdef.ts", seconds: PARTS, dissolve: OVER, with: seen },
    { work: "data/making-whole.timeline.xdef.ts", seconds: WHOLE, with: seen },
    { animation: home, start: 4.7, seconds: HOME },
    { animation: closes, seconds: CLOSES, dissolve: OVER },
  ],
  audio: {
    rate: 48000,
    sounds: bank,
    effects: [{ kind: "reverb", size: 0.92, damping: 0.3, predelay: 0.02, wet: 0.35, dry: 0.9 }],
    cues: [{ sound: "strikes", at: landed, gain: 0.3 }],
    laid: [
      { file: "assets/wildflowers.weba", at: 0, from: 0.64, to: 0.64 + whole - 0.1, fade_in: 0.05, fade_out: 0.5 },
      { file: "assets/wildflowers.weba", at: whole, from: 48.5, to: 48.5 + end + CLOSES - OVER - whole, gain: 0.9, fade_in: 0.04, fade_out: 3 },
    ],
  },
});
