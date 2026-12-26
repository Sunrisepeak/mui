// A replay as a designed subject (the plan 2026-12-21's ED5): the subject `replay` over a replay@1 file (meng.agent's
// kind: how a design was made, a step a state of its sources with its caption, its maker and its time on screen) —
// its steps are the nodes of its structure, a step's caption and time on screen its properties, its steps' spans its
// time. A replay is edited as a film is: steps cut, put back and reordered, captions written, the pace set, each the
// answer's way back; the owner of what it replays (an application's designer) draws a moment of it and films it as
// the page plays it. ops-gen makes the table (src/catalog/replay_catalog.cppm) and the listings (replay.ops.json,
// replay.ops.md). Effects are openas's.
import { defineOps } from "mlibs/define";

const step = { name: "step", type: "integer", doc: "a step, 1 … the replay's length, as replay.steps numbers them" };

export default defineOps({
  product: "replay",
  module: "mstudio",
  partition: "replay_catalog",
  namespace: "mstudio::replay_catalog",
  doc: "A replay of a design edited before it ships (replay@1, as design.history.export writes it and the page plays it in place): `replay.steps` lists its steps with their captions, makers, times on screen and where each starts; `replay.cut` takes steps out and `replay.put` puts one back, `replay.move` reorders them, `replay.set` writes a step's caption or time on screen, `replay.pace` the times of every step at once; `replay.film` films it frame by frame as the page plays it, by the owner of what it replays. Each change answers the request that takes it back.",
  generated: "src/catalog",
  tasks: [
    {
      name: "edit-a-replay",
      summary: "Cut, reorder, caption and pace a replay, then film it as the page plays it",
      doc: "replay.steps lists the steps; replay.cut takes out what is not worth showing; replay.move puts the steps in the order they tell best; replay.set gives a step its words and its time; replay.pace scales them all; replay.film writes the frames, which are those the page draws when it plays the replay. `undo` takes back each change.",
      steps: [{ op: "replay.steps" }, { op: "replay.cut", step: 2 }, { op: "replay.move", step: 2, to: 1 }, { op: "replay.set", step: 1, caption: "The layout first" }, { op: "replay.film" }],
    },
  ],
  operations: [
    {
      name: "replay.steps", effect: "read", summary: "The replay's steps, a row each: its number, caption, maker, time on screen, where it starts, its node and the sources it holds; and its length",
      result: "json", cost: "instant",
      examples: [{ op: "replay.steps" }],
    },
    {
      name: "replay.set", effect: "reversible", summary: "A step's caption (`caption`) or time on screen (`seconds`, 0.1 … 30) written",
      params: [step, { name: "caption", type: "string", doc: "its words in the film and on the page", optional: true }, { name: "seconds", type: "number", doc: "its time on screen at speed 1", optional: true }],
      result: "json", cost: "instant", undo: "replay.set with the values before (the answer's `undo`)",
      examples: [{ op: "replay.set", step: 1, caption: "The layout first", seconds: 2 }],
    },
    {
      name: "replay.move", effect: "reversible", summary: "A step moved to another place in the order (`to`): the steps between move up or down by one",
      params: [step, { name: "to", type: "integer", doc: "its place after the move, 1 … the replay's length" }],
      result: "json", cost: "instant", undo: "replay.move back (the answer's `undo`)",
      examples: [{ op: "replay.move", step: 3, to: 1 }],
    },
    {
      name: "replay.cut", effect: "reversible", summary: "Steps taken out: `step`, through `through` when given. A replay keeps one step at least",
      params: [step, { name: "through", type: "integer", doc: "the last step cut (none: `step` alone)", optional: true }],
      result: "json", cost: "instant", undo: "replay.put of each step cut, in order (the answer's `undo`)",
      examples: [{ op: "replay.cut", step: 2 }, { op: "replay.cut", step: 2, through: 4 }],
    },
    {
      name: "replay.put", effect: "reversible", summary: "Steps put in at a place (`at`): each its caption, maker, time on screen, node and the texts of its sources, as replay.cut's `undo` gives them",
      params: [{ name: "at", type: "integer", doc: "its place, 1 … the replay's length + 1" }, { name: "step", type: "json", doc: "a step, {caption, actor, seconds, node, texts: {path: text}}, or a list of them in order" }],
      result: "json", cost: "instant", undo: "replay.cut of the steps put in",
      examples: [{ op: "replay.put", at: 2, step: { caption: "2/3 · a heading", actor: "agent:designer", seconds: 1.5, node: "title", texts: { "app/main.ts": "…" } } }],
    },
    {
      name: "replay.pace", effect: "reversible", summary: "Every step's time on screen at once: `scale` multiplies them, `seconds` sets them (a number: all the same; a list: a step each)",
      params: [{ name: "scale", type: "number", doc: "each time multiplied by this, 0.1 … 10", optional: true }, { name: "seconds", type: "json", doc: "a number for every step, or a list of one a step", optional: true }],
      result: "json", cost: "instant", undo: "replay.pace with the times before, a list (the answer's `undo`)",
      examples: [{ op: "replay.pace", scale: 0.8 }, { op: "replay.pace", seconds: 1.2 }],
    },
    {
      name: "replay.film", effect: "reversible", summary: "The replay filmed as the page plays it, frame by frame, by the owner of what it replays: the frames (PNG) and a video description beside them, which `video render` makes a WebM of",
      params: [{ name: "out", type: "path", doc: "where the frames and the description go (a directory beside the replay, named after it)", optional: true }, { name: "fps", type: "integer", doc: "frames a second, 1 … 60 (30)", optional: true }],
      result: "json", cost: "heavy", undo: "delete the directory it names",
      examples: [{ op: "replay.film", fps: 30 }],
    },
  ],
});
