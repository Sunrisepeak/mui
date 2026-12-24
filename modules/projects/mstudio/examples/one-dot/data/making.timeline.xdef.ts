// The making, cut from the record of the work (`data/making/`): which stretches of it are shown, how fast, and where the
// camera looks. Seconds are the record's; the words are the requests' own.
import { defineTimeline } from "hanim/define";

const record = "data/making/2026-12-24.requests.jsonl";
/** Where a shot lies on the canvas they worked at: its middle in the window, and how near to look. */
type Look = [x: number, y: number, zoom: number];
const all: Look = [640, 360, 1];
const card = (column: number, row: number): Look => [Math.min(199 + 294 * column, 1013), [124, 283, 442, 570][row], 2.4];
const home = card(3, 1), run = card(3, 2), walk = card(3, 3);
/** From where in the record, to where, how fast, what is said over it, and what is looked at. */
const parts: [from: number, to: number, speed: number, words: string, look: Look][] = [
  [30.4, 33.4, 1, "kit: measuring the whole film first", all],
  [53.2, 54.6, 0.6, "kit: a step heard from far away", all],
  [142, 145.8, 1, "bo: come slowly nearer as they walk", walk],
  [148.8, 150.2, 0.5, "ada: give the walk its light at the feet", walk],
  [183.8, 187.2, 1, "bo: try coming in lower, at the waist", walk],
  [191.3, 194, 1, "ada: try a stronger pool at the feet", run],
  [208.4, 209.8, 0.7, "bo takes it back", walk],
  [211.9, 219, 2, "ada: softer pool, figure keeps its grain", run],
  [311.5, 314.2, 1, "bo: one glide back, then rest, no nudge", home],
  [341.2, 344, 1, "bo: settle the word truly centred", home],
];
const ms = (seconds: number) => `${Math.round(seconds * 1000)}ms`;
let end = 0;
const placed = parts.map(([from, to, speed, words, look]) => {
  const at = end, length = Math.round(((to - from) / speed) * 1000) / 1000;
  end += length;
  return { from, speed, words, look, at, length };
});
/** The camera arrives as a part begins, having set out before the one before ends. */
const travel = 0.7;
const keys = (which: 0 | 1 | 2) =>
  placed.flatMap(({ at, look }, index): [string, number, string?][] => {
    const before = placed[index - 1]?.look;
    if (before === undefined) return [[ms(0), look[which]]];
    return before === look ? [] : [[ms(at - travel), before[which], "in_out_cubic"], [ms(at + 0.1), look[which]]];
  });

export default defineTimeline({
  name: "making",
  rate: 60,
  size: [1280, 720],
  tracks: [
    { name: "work", kind: "video", clips: placed.map(({ from, speed, at, length }, index) => ({ name: `part ${index + 1}`, source: record, at: ms(at), length: ms(length), in: ms(from), speed })) },
    { name: "captions", kind: "events", clips: placed.map(({ words, at, length }) => ({ name: words, source: "caption", at: ms(at + 0.1), length: ms(length - 0.2), fade: { in: "150ms", out: "150ms" } })) },
    { name: "camera", kind: "animation", clips: [{ name: "camera", source: "camera", at: "0ms", length: ms(end), properties: [{ name: "x", keys: keys(0) }, { name: "y", keys: keys(1) }, { name: "zoom", keys: keys(2) }] }] },
  ],
} as Parameters<typeof defineTimeline>[0]);
