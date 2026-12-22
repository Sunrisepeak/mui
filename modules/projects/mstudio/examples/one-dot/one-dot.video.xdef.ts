// The film One Dot, whole: its shots one after another, the music laid under them. `meng video render one-dot.video.xdef.ts`.
import { defineVideo } from "omui/define";
import { BAR, BARS } from "./shots/stage";

const shots = Object.entries(BARS).map(([name, bars], index) => ({ animation: `shots/${String(index + 1).padStart(2, "0")}-${name}.animation.xdef.ts`, seconds: bars * BAR }));
/** When a shot begins. */
const begins = (name: keyof typeof BARS) => Object.keys(BARS).slice(0, Object.keys(BARS).indexOf(name)).reduce((sum, one) => sum + BARS[one as keyof typeof BARS] * BAR, 0);
const silence = begins("flight") - 0.4;  // the light has left the hand
const lands = begins("light");

export default defineVideo({
  doc: "One dot: a word lacks its dot; someone made of light gives it the only light there is.",
  width: 1920,
  height: 804,
  fps: 24,
  from: { cut: shots },
  audio: {
    rate: 48000,
    // "Wildflowers" by Scott Buckley, released under CC-BY 4.0, www.scottbuckley.com.au: four parts of it (assets.md).
    laid: [
      { file: "wildflowers.weba", at: 0, from: 0.64, to: 31.4, fade_in: 0.05, fade_out: 0.5 },
      { file: "wildflowers.weba", at: begins("missing"), from: 33.2, to: 33.2 + (silence - begins("missing")), fade_in: 0.12, fade_out: 0.3 },
      { file: "wildflowers.weba", at: lands + 0.05, from: 48.5, to: 60.5, fade_in: 0.04, fade_out: 2.6 },
      { file: "wildflowers.weba", at: lands + 9.2, from: 63.5, to: 71.6, gain: 2.2, fade_in: 1.4, fade_out: 2 },
    ],
  },
});
