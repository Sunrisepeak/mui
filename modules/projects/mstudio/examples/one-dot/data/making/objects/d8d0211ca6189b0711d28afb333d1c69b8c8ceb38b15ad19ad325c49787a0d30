// The film One Dot, whole: its shots one after another, the music laid under them, what is heard beside it.
// `mstudio render film`.
import { film } from "meng/video";
import { fall, strikes } from "./shots/fall";
import { wake } from "./shots/wake";
import { rests, shies, touch } from "./shots/touch";
import { walk } from "./shots/walk";
import { reveal } from "./shots/reveal";
import { missing } from "./shots/missing";
import { run } from "./shots/run";
import { leaves, throws } from "./shots/throws";
import { flight } from "./shots/flight";
import { light } from "./shots/light";
import { gone } from "./shots/gone";
import { home } from "./shots/home";
import { bank } from "./sounds";
import { BAR, BARS } from "./stage";

const shots = { fall, wake, touch, walk, reveal, missing, run, throws, flight, light, gone, home };
type Shot = keyof typeof shots;
/** When a shot begins. */
const begins = (name: Shot) => Object.keys(shots).slice(0, Object.keys(shots).indexOf(name)).reduce((sum, one) => sum + BARS[one as Shot] * BAR, 0);
const silence = begins("throws") + leaves - 0.05;  // the light has left the hand
const lands = begins("light");

/** A sound at a moment of a shot. */
const heard = (shot: Shot, sound: string, after: number, more: { gain?: number; pan?: number; pitch?: number } = {}) => ({ sound, at: begins(shot) + after, ...more });
/** Feet on the water: a step every `every` seconds, no two alike. */
const steps = (shot: Shot, every: number, gain: number, from = 0.2) =>
  Array.from({ length: Math.floor((BARS[shot] * BAR - from) / every) }, (_, index) => heard(shot, "step", from + index * every, { gain: gain * (index % 2 ? 0.85 : 1), pitch: [1, 1.12, 0.94, 1.06][index % 4], pan: index % 2 ? 0.12 : -0.12 }));
/** The letters in the order the light reaches them from the stem, a note each: E♭ G B♭ C E♭. */
const letters = [3, 2, 4, 1, 0].map((letter, index) => heard("light", "letter", 0.1 + 0.17 * Math.abs(letter - 3), { pitch: [1, 1.26, 1.5, 1.682, 2][index], pan: (letter - 2) * 0.3 }));

export default film({
  doc: "One dot: a word lacks its dot; someone made of light gives it the only light there is.",
  size: [1920, 804],
  fps: 24,
  cut: Object.entries(shots).map(([name, animation]) => ({ animation, seconds: BARS[name as Shot] * BAR })),
  audio: {
    rate: 48000,
    sounds: bank,
    effects: [{ kind: "reverb", size: 0.92, damping: 0.3, predelay: 0.02, wet: 0.35, dry: 0.9 }],  // one wide place, all water
    cues: [
      heard("fall", "falls", 0.5), heard("fall", "strikes", strikes, { gain: 0.36 }),
      heard("wake", "gathers", 0.4, { gain: 1.5 }),
      heard("touch", "shies", shies), heard("touch", "rests", rests, { gain: 0.34 }),
      ...steps("walk", 0.667, 1.7), heard("missing", "dark", 0, { gain: 0.5 }), ...steps("run", 0.333, 2.2, 0.1),
      heard("throws", "leaves", leaves - 0.12), heard("light", "soars", -3.5),
      heard("light", "lands", 0, { gain: 0.72 }), ...letters,
      heard("gone", "scatters", 0.95), heard("home", "gathers", 0.2, { gain: 1.2 }), heard("home", "rests", 2.4, { gain: 0.26 }),
    ],
    // "Wildflowers" by Scott Buckley, released under CC-BY 4.0, www.scottbuckley.com.au: four parts of it (assets/README.md).
    laid: [
      { file: "assets/wildflowers.weba", at: 0, from: 0.64, to: 31.4, fade_in: 0.05, fade_out: 0.5 },
      { file: "assets/wildflowers.weba", at: begins("missing"), from: 33.2, to: 33.2 + (silence - begins("missing")), fade_in: 0.12, fade_out: 0.3 },
      { file: "assets/wildflowers.weba", at: lands + 0.05, from: 48.5, to: 60.5, fade_in: 0.04, fade_out: 2.6 },
      { file: "assets/wildflowers.weba", at: lands + 9.2, from: 63.5, to: 73.4, gain: 2.2, fade_in: 1.4, fade_out: 2.4 },
    ],
  },
});
