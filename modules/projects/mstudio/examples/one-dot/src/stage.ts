// The film's one stage, shared by every shot: the word standing in the water, the sea of light, the moon, the one who
// carries the dot, and a few words of camera language. A shot says only what happens in it.
import { parallel, sequence, wait, type Animation, type Step, type Vec3, type WorldNode } from "hanim";
export { parallel, sequence, wait };

const cut = (value: number) => Math.round(value * 1e4) / 1e4;

// ── time: the music's (Wildflowers, 103.5 beats a minute) ──
export const BEAT = 60 / 103.5;
export const BAR = 4 * BEAT;
/** How long each shot is, in bars: what `film.ts` cuts by. */
export const BARS = {
  fall: 2, wake: 3, touch: 2, walk: 3, reveal: 3, missing: 1.2, run: 2.4, throws: 1.6, flight: 1.2, light: 2.6, gone: 1.7, home: 4,
};

// ── the word: stones ten times a person's height, the ı without its dot ──
const SIZE = 19.3, DEPTH = 6, BACK = -30;
export const BACK_OF_WORD = BACK;
const ADVANCE: { [letter: string]: number } = { h: 635.5, a: 588.5, n: 635.3, "ı": 283.2, m: 927 };
export const LETTERS = [..."hanım"];
const width = LETTERS.reduce((sum, letter) => sum + (ADVANCE[letter] * SIZE) / 1000, 0);
export const X = LETTERS.map((letter, index) => {
  const before = LETTERS.slice(0, index).reduce((sum, one) => sum + (ADVANCE[one] * SIZE) / 1000, 0);
  return before + (ADVANCE[letter] * SIZE) / 2000 - width / 2;
});
/** The stem: its middle, its top, and where its dot belongs. */
export const STEM = { x: X[3], top: 0.546 * SIZE, front: BACK + DEPTH };
export const DOT: Vec3 = [STEM.x, 0.7 * SIZE + 0.4, BACK + DEPTH / 2];
export const DOT_RADIUS = 0.103 * SIZE;
export const COLOURS = ["#ff5c8a", "#d95cff", "#8a5cff", "#4d7bff", "#35d0ff"];
export const ORANGE = "#ff8a3d";

/** A lit letter gives off a little of its colour; most of its light is a lamp before it, unseen, on its face and the water. */
export const GLOWS = 0.24;
export const lamps = (lit = true): WorldNode[] =>
  LETTERS.map((_, index) => ({ id: `lamp-${index}`, mesh: { sphere: 0.02 }, hidden: true, color: lit ? COLOURS[index] : "#000000", glow: 1.7, reach: 24, at: [X[index], 5, STEM.front + 7] }));

export const word = (lit = false, colour = "#434960"): WorldNode[] =>
  LETTERS.map((letter, index) => ({
    id: `letter-${index}`,
    mesh: { text: { text: letter, size: SIZE, weight: 800, thickness: DEPTH } },
    color: lit ? COLOURS[index] : colour,
    ...(lit ? { glow: GLOWS } : {}),
    roughness: 0.6,
    at: [X[index], 0, BACK],
  }));

// ── the sea: grains of light on black water ──
export const NIGHT = ["#142060", "#2b5cff", "#8fb6ff"];
export const sea = (id: string, options: { count?: number; light?: number; size?: number; x?: [number, number]; z?: [number, number]; colours?: string[]; dark?: boolean; waves?: string } = {}): WorldNode => ({
  id,
  color: options.dark ? "#000000" : "#ffffff",
  mesh: {
    cloud: {
      count: options.count ?? 160000, size: options.size ?? 0.028, light: options.light ?? 0.2, color: options.colours ?? NIGHT, along: [0, 0, 1],
      form: { surface: { y: `0.05*sin(1.3*(x+0.4*t))*cos(1.1*(z+0.2*t))${options.waves ?? ""}`, x: options.x ?? [-45, 45], z: options.z ?? [-60, 10] } },
    },
  },
});
/** A ring that goes out over the sea from where something struck it: what `waves` takes. */
export const ring = ([x, z]: [number, number], from: number, { speed = 5, height = 0.3, width = 0.45 } = {}): string => {
  const off = `sqrt((x-(${cut(x)}))^2+(z-(${cut(z)}))^2)`;
  return `+${height}*exp(-((${off}-${speed}*(t-${from}))/${width})^2-${cut(0.9 / speed)}*${off})`;
};
export const water: WorldNode = { id: "water", mesh: { box: [600, 0.1, 600] }, color: "#05070f", roughness: 0.16, at: [0, -0.1, -40] };

// ── the one who carries it ──
export const figure = (at: Vec3, turn: number, character: NonNullable<WorldNode["character"]>, hidden = false): WorldNode => ({
  id: "one", mesh: { gltf: "assets/figure.glb" }, at, rotation: { axis: [0, 1, 0], degrees: turn }, hidden, character,
});
/** The grains the one is made of; from nothing when `form` is not its skin. */
export const grains = (light = 0.24, form: unknown = { character: "one" }, count = 34000, dark = false): WorldNode => ({
  id: "grains", color: dark ? "#000000" : "#ffffff",
  mesh: { cloud: { count, size: 0.01, light, color: ["#7a5cff", "#ff5c8a", "#ffb27a"], along: [0, 1, 0], form: form as never } },
});
/** A place beside the one, said as it stands: right, up, forward. */
export const beside = (at: Vec3, turn: number, [right, up, ahead]: Vec3): Vec3 => {
  const a = (turn * Math.PI) / 180;
  return [at[0] - right * Math.cos(a) + ahead * Math.sin(a), at[1] + up, at[2] + right * Math.sin(a) + ahead * Math.cos(a)];
};
/** Where its right hand holds a lantern. */
export const LANTERN: Vec3 = [0.28, 1.4, 0.46];
export const spark = (at: Vec3, glow = 7, reach = 16, radius = 0.07): WorldNode => ({ id: "dot", mesh: { sphere: radius }, color: ORANGE, glow, reach, at });

/** Seen near, the light is grains too, as the sea is and the one it woke: balls of them one in another, as dense each, so
 *  that it is hotter inward and has no edge. What lights the rest is a lamp in its middle, unseen. */
const BALLS = 8;
export const BALL_PARTS = Array.from({ length: BALLS + 2 }, (_, index) => `ball-${index}`);
export const ball = (at: Vec3, radius: number): WorldNode[] => [
  { ...spark(at, 4, 34, radius * 0.5), hidden: true },
  ...BALL_PARTS.map((id, index): WorldNode => {
    // The two outermost thin, so that it ends in sparks and not in an edge.
    const inner = index - 2, part = inner < 0 ? 1.1 - 0.07 * index : 0.96 - inner / (BALLS + 1);
    const dense = inner < 0 ? 0.12 + 0.3 * index : 1;
    const color = inner < 3 ? "#ff7a08" : inner < 6 ? "#ff9a24" : "#ffbe58";
    return { id, at, color: "#ffffff", mesh: { cloud: { count: Math.round(80000 * dense * part ** 3), size: 0.028, light: 0.52, lamps: 0, color, seed: index + 1, form: { ball: radius * part } } } };
  }),
];

/** What it casts about its own feet: a lamp not seen, low and weak, the colour of its grains, going with it. */
export const feet = (glow = 2.4, reach = 3.5, color = "#ff5c8a"): WorldNode => ({ id: "feet", mesh: { sphere: 0.02 }, hidden: true, color, glow, reach, at: { node: "one", plus: [0.35, 0.12, 0.95] } });

/** The light in its right hand, just out of the fingers: a hand about it would put it out. */
export const held = (glow = 7, reach = 16, radius = 0.07): WorldNode => ({ ...spark([0, 0, 0], glow, reach, radius), at: { node: "one", joint: "hand_r", plus: [0, 0.13, 0], turned: true } });

// ── light ──
export const MOON = { toward: [0.25, -0.5, 0.8] as Vec3, color: "#8fb0ff", strength: 1.7 };
/** The moon once the word is lit: no more than a rim, and no pool of it on the water. */
export const FAINT = { ...MOON, strength: 0.35 };
export const SOFT = { toward: [0.35, -0.8, 0.5] as Vec3, color: "#8fb0ff", strength: 0.8 };

// ── words for steps ──
export const place = (at: Vec3): Vec3 => [cut(at[0]), cut(at[1]), cut(at[2])];
export const move = (node: string, to: Vec3, seconds: number, ease = "linear"): Step => ({ do: "place_to", node, to: place(to), duration: seconds, ease });
export const colour = (node: string, to: string, seconds: number, ease = "in_out_quad"): Step => ({ do: "color3_to", node, to, duration: seconds, ease });
export const grow = (node: string, to: number | Vec3, seconds: number, ease = "out_quad"): Step => ({ do: "scale3_to", node, to, duration: seconds, ease });
export const flow = (node: string, form: unknown, seconds: number, more: { [setting: string]: unknown } = {}): Step => ({ do: "flow_to", node, form, duration: seconds, ease: "in_out_cubic", ...more });
export const camera = (at: Vec3, look: Vec3, seconds: number, ease = "in_out_sine", fov?: number): Step => ({ do: "camera_to", at: place(at), look: place(look), duration: seconds, ease, ...(fov ? { fov } : {}) });
/** The camera's one way through keys, stopping at none. */
export const through = (...keys: { at?: unknown; look?: unknown; fov?: number; for: number }[]): Step => ({ do: "camera_through", keys });
/** The one who holds the camera: how far it wanders, how often; reached over `seconds`. */
export const hand = (amount: number, rate: number, seconds = 0.5): Step => ({ do: "camera_hand", amount, rate, duration: seconds });

// ── a shot ──
const NIGHT_SKY: [string, string] = ["#0b1430", "#02040a"];
/** A sky the stones stand black against. */
export const BEFORE_DAWN: [string, string] = ["#2d469a", "#060c28"];
/** The night the light goes up into: the stones still stand out from it. */
export const DEEP_NIGHT: [string, string] = ["#101c48", "#03061a"];
/** Its light and its sky, and how far off (metres) things have gone into the air. */
interface Night { light?: typeof MOON; sky?: [string, string]; fade?: number }
export const shot = (seconds: number, eye: NonNullable<NonNullable<Animation["world"]>["camera"]>, nodes: WorldNode[], steps: Step[], { light = MOON, sky = NIGHT_SKY, fade = 60 }: Night = {}): Animation => ({
  size: [1920, 804],
  background: sky,
  look: {
    like: "night", bloom: { threshold: 0.7, radius: 30, strength: 0.6 }, air: { haze: 0.035, fade }, vignette: 0.35, rate: 24,
    grade: { contrast: 1.08, saturation: 0.94, shadows: "#8fa6ff", lights: "#fff0dd" }, grain: 0.035,
  },
  objects: [],
  world: { camera: eye, light, ambient: "#0a1024", shadows: true, reflections: true, nodes },
  program: parallel(wait(seconds), ...steps),
});
