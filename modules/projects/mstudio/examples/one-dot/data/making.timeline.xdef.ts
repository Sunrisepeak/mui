// The making, cut from the record of the work (`data/making/`): which stretches of it are shown, and how fast. Seconds are
// the record's; the words are the requests' own.
import { defineTimeline } from "mstudio/define";

const record = "data/making/2026-12-24.requests.jsonl";
/** From where in the record, to where, how fast, and what is said over it. */
const parts: [from: number, to: number, speed: number, words: string][] = [
  [30.4, 33.2, 1.2, "kit: measuring the whole film first"],
  [48.4, 50.4, 1, ""],
  [53.2, 54.6, 0.5, "kit: a step heard from far away"],
  [142, 145.6, 1, "bo: come slowly nearer as they walk"],
  [148.7, 150.3, 0.5, "ada: give the walk its light at the feet\nbo is still at it"],
  [183.7, 187.2, 1.2, "bo: try coming in lower, at the waist"],
  [191.2, 193.8, 1, "ada: try a stronger pool at the feet"],
  [208.2, 209.9, 0.8, "bo takes it back"],
  [211.9, 219, 2, "ada: softer pool, figure keeps its grain"],
  [311.5, 314.2, 1, "bo: one glide back, then rest, no nudge"],
  [341.1, 343.4, 1, "bo: settle the word truly centred"],
];
const round = (seconds: number) => `${Math.round(seconds * 1000)}ms`;
let at = 0;
const placed = parts.map(([from, to, speed, words]) => {
  const length = Math.round(((to - from) / speed) * 1000) / 1000, clip = { from, speed, words, at, length };
  at += length;
  return clip;
});

export default defineTimeline({
  name: "making",
  rate: 60,
  size: [1280, 720],
  tracks: [
    { name: "work", kind: "video", clips: placed.map(({ from, speed, at, length }, index) => ({ name: `part ${index + 1}`, source: record, at: round(at), length: round(length), in: round(from), speed })) },
    { name: "captions", kind: "events", clips: placed.filter(({ words }) => words !== "").map(({ words, at, length }) => ({ name: words, source: "caption", at: round(at + 0.1), length: round(length - 0.2), fade: { in: "150ms", out: "150ms" } })) },
    { name: "camera", kind: "animation", clips: [] },
  ],
});
