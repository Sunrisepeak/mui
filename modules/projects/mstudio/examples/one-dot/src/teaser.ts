// The film in fifteen seconds: parts of its shots, the music's quiet and its height. `mstudio render teaser`.
import { film } from "meng/video";
import { fall, strikes } from "./shots/fall";
import { wake } from "./shots/wake";
import { rests, touch } from "./shots/touch";
import { reveal } from "./shots/reveal";
import { leaves, throws } from "./shots/throws";
import { light } from "./shots/light";
import { home } from "./shots/home";
import { bank } from "./sounds";
import { BAR, BARS } from "./stage";

const shots = { fall, wake, touch, reveal, throws, light, home };
type Shot = keyof typeof shots;
/** From where in a shot, and for how long. */
const parts: { [shot in Shot]: [start: number, seconds: number] } = {
  fall: [1.5, 1.7], wake: [3.4, 2.1], touch: [2.6, 1.5], reveal: [4.2, 2.5], throws: [1.9, 1.7], light: [0, 3.4], home: [BARS.home * BAR - 2.4, 2.4],
};
const order = Object.keys(parts) as Shot[];
const begins = (shot: Shot) => order.slice(0, order.indexOf(shot)).reduce((sum, one) => sum + parts[one][1], 0);
/** A sound at a moment of a shot as the shot itself counts it. */
const heard = (shot: Shot, sound: string, moment: number, more: { gain?: number; pan?: number; pitch?: number } = {}) => ({ sound, at: begins(shot) + moment - parts[shot][0], ...more });
const lands = begins("light");

export default film({
  doc: "One dot, in fifteen seconds.",
  size: [1920, 804],
  fps: 24,
  cut: order.map((shot) => ({ animation: shots[shot], start: parts[shot][0], seconds: parts[shot][1] })),
  audio: {
    rate: 48000,
    sounds: bank,
    effects: [{ kind: "reverb", size: 0.92, damping: 0.3, predelay: 0.02, wet: 0.35, dry: 0.9 }],
    cues: [
      heard("fall", "strikes", strikes, { gain: 0.36 }), heard("touch", "rests", rests, { gain: 0.34 }), heard("throws", "leaves", leaves - 0.12), heard("light", "lands", 0, { gain: 0.6 }),
      ...[3, 2, 4, 1, 0].map((letter, index) => heard("light", "letter", 0.1 + 0.17 * Math.abs(letter - 3), { pitch: [1, 1.26, 1.5, 1.682, 2][index], pan: (letter - 2) * 0.3 })),
      heard("home", "rests", BARS.home * BAR - 1.6, { gain: 0.26 }),
    ],
    laid: [
      { file: "assets/wildflowers.weba", at: 0, from: 33.2, to: 33.2 + lands - 0.9, fade_in: 0.1, fade_out: 0.3 },
      { file: "assets/wildflowers.weba", at: lands + 0.05, from: 48.5, to: 48.5 + 5.7, gain: 0.8, fade_in: 0.04, fade_out: 1.8 },
    ],
  },
});
