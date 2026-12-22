// The film One Dot, whole: its shots one after another, the music laid under them. `meng video render one-dot.video.xdef.ts`.
import { defineVideo } from "omui/define";
import { BAR, BARS } from "./shots/stage";

const shots = Object.entries(BARS).map(([name, bars], index) => ({ animation: `shots/${String(index + 1).padStart(2, "0")}-${name}.animation.xdef.ts`, seconds: bars * BAR }));
/** When a shot begins. */
const begins = (name: keyof typeof BARS) => Object.keys(BARS).slice(0, Object.keys(BARS).indexOf(name)).reduce((sum, one) => sum + BARS[one as keyof typeof BARS] * BAR, 0);
const silence = begins("flight") - 1.15;  // the light has left the hand
const lands = begins("light");

/** A sound at a moment of a shot. */
const heard = (shot: keyof typeof BARS, sound: string, after: number, more: { gain?: number; pan?: number; pitch?: number } = {}) => ({ sound, at: begins(shot) + after, ...more });
/** Feet on the water: a step every `every` seconds, no two alike. */
const steps = (shot: keyof typeof BARS, every: number, gain: number, from = 0.2) =>
  Array.from({ length: Math.floor((BARS[shot] * BAR - from) / every) }, (_, index) => heard(shot, "step", from + index * every, { gain: gain * (index % 2 ? 0.85 : 1), pitch: [1, 1.12, 0.94, 1.06][index % 4], pan: index % 2 ? 0.12 : -0.12 }));
/** The letters in the order the light reaches them from the stem, a note each: E♭ G B♭ C E♭. */
const letters = [3, 2, 4, 1, 0].map((letter, index) => heard("light", "letter", 0.1 + 0.17 * Math.abs(letter - 3), { pitch: [1, 1.26, 1.5, 1.682, 2][index], pan: (letter - 2) * 0.3 }));

export default defineVideo({
  doc: "One dot: a word lacks its dot; someone made of light gives it the only light there is.",
  width: 1920,
  height: 804,
  fps: 24,
  from: { cut: shots },
  audio: {
    rate: 48000,
    sounds: "one-dot.sound.xdef.ts",
    effects: [{ kind: "reverb", size: 0.92, damping: 0.3, predelay: 0.02, wet: 0.35, dry: 0.9 }],  // one wide place, all water
    cues: [
      heard("fall", "falls", 0.5), heard("fall", "strikes", 2.3, { gain: 0.36 }),
      heard("wake", "gathers", 0.4, { gain: 1.5 }),
      heard("touch", "shies", 1.35), heard("touch", "rests", 3.45, { gain: 0.34 }),
      ...steps("walk", 0.667, 1.7), heard("missing", "dark", 0, { gain: 0.5 }), ...steps("run", 0.333, 2.2, 0.1),
      heard("throw", "leaves", 2.5), heard("flight", "soars", 0.15),
      heard("light", "lands", 0, { gain: 0.72 }), ...letters,
      heard("gone", "scatters", 0.95), heard("home", "gathers", 0.2, { gain: 1.2 }), heard("home", "rests", 2.4, { gain: 0.26 }),
    ],
    // "Wildflowers" by Scott Buckley, released under CC-BY 4.0, www.scottbuckley.com.au: four parts of it (assets.md).
    laid: [
      { file: "wildflowers.weba", at: 0, from: 0.64, to: 31.4, fade_in: 0.05, fade_out: 0.5 },
      { file: "wildflowers.weba", at: begins("missing"), from: 33.2, to: 33.2 + (silence - begins("missing")), fade_in: 0.12, fade_out: 0.3 },
      { file: "wildflowers.weba", at: lands + 0.05, from: 48.5, to: 60.5, fade_in: 0.04, fade_out: 2.6 },
      { file: "wildflowers.weba", at: lands + 9.2, from: 63.5, to: 71.6, gain: 2.2, fade_in: 1.4, fade_out: 2 },
    ],
  },
});
