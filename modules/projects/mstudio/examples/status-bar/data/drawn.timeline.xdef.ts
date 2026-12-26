// The bar drawn: from the template's three parts to a whole bar, element by element (data/making/drawn.requests.jsonl).
import { defineTimeline } from "hanim/define";

/** Where the camera looks: its middle in the window, and how near. */
export type Look = [x: number, y: number, zoom: number];
export type Part = [from: number, to: number, speed: number, words: string, look: Look];

const travel = 0.7;
const ms = (seconds: number) => `${Math.round(seconds * 1000)}ms`;

/** Stretches of a record as a cut: each at its speed with its words, the camera setting out for the next before the one
 *  shown ends. Seconds are the record's; the words are what the participants said they were about to do. */
export function cut(name: string, record: string, parts: Part[]) {
  let end = 0;
  const placed = parts.map(([from, to, speed, words, look]) => {
    const at = end, length = Math.round(((to - from) / speed) * 1000) / 1000;
    end += length;
    return { from, speed, words, look, at, length };
  });
  const keys = (which: 0 | 1 | 2) =>
    placed.flatMap(({ at, look }, index): [string, number, string?][] => {
      const before = placed[index - 1]?.look;
      if (before === undefined) return [[ms(0), look[which]]];
      return before === look ? [] : [[ms(at - travel), before[which], "in_out_cubic"], [ms(at + 0.1), look[which]]];
    });
  return {
    name,
    rate: 60,
    size: [1280, 720],
    tracks: [
      { name: "work", kind: "video", clips: placed.map(({ from, speed, at, length }, index) => ({ name: `part ${index + 1}`, source: record, at: ms(at), length: ms(length), in: ms(from), speed })) },
      { name: "captions", kind: "events", clips: placed.map(({ words, at, length }) => ({ name: words, source: "caption", at: ms(at + 0.1), length: ms(length - 0.2), fade: { in: "150ms", out: "150ms" } })) },
      { name: "camera", kind: "animation", clips: [{ name: "camera", source: "camera", at: "0ms", length: ms(end), properties: [{ name: "x", keys: keys(0) }, { name: "y", keys: keys(1) }, { name: "zoom", keys: keys(2) }] }] },
    ],
  };
}

const whole: Look = [640, 360, 1], left: Look = [320, 362, 2], middle: Look = [640, 362, 2], right: Look = [960, 362, 2];

export default defineTimeline(cut("drawn", "data/making/drawn.requests.jsonl", [
  [243.6, 245.6, 1, "a bar in four of its states: at work, narrow, at rest, in trouble", whole],
  [245.6, 248.6, 1, "ada: the middle is the way to everything", middle],
  [282.6, 285.4, 1, "bo: redo beside undo", left],
  [291.8, 294.6, 1, "ada: who is at it, and for how long", middle],
  [294.9, 297.6, 1, "kit: a line between people and what runs", right],
  [297.9, 300.8, 1, "bo: a dot while something is not on disk", left],
  [315.6, 318.2, 1, "kit: the plugins, each on a card", right],
  [318.6, 321.3, 1, "ada: how the window runs, as a line", right],
  [321.7, 324.5, 1, "kit: the branch beside the project", left],
  [324.8, 327.6, 1, "bo: what is under way elsewhere", right],
]) as Parameters<typeof defineTimeline>[0]);
