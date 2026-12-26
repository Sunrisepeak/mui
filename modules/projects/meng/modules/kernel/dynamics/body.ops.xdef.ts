// A soft body's operations as a subject of the agent kernel (D-173, D-174):
// what an Agent does with a body the XPBD family steps — read where it is and
// what it touches, push it, step it, return to a frame, ask what would be.
// ops-gen makes the table (src/agent/catalog.cppm) and the listings
// (src/agent/body.ops.json, body.ops.md); effects are openas's, admission is
// meng.agent.control's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "body",
  module: "meng.dynamics.agent",
  namespace: "meng::dynamics::agent",
  generated: "src/agent",
  doc: "Read a soft body's place, squash, speed and contacts, push it, step it, return to a frame, and ask what would be. The page's y grows downwards. Why the body is where it is as a record, who pushed it and which contact turned it, comes with the kernels' record of causes. What it looks like is its consumer's (hanim carries a figure on it) and the renderer's.",
  operations: [
    {
      name: "body.observe",
      effect: "read",
      summary: "The frame, the state's hash, the body's centre, bounds, area against its rest area, its fastest particle's speed, and what it touches",
      params: [{ name: "budget", type: "integer", doc: "the most bytes of answer: contacts are left out from the last, and `more` says how many", optional: true }],
      result: "json",
    },
    {
      name: "body.particles",
      effect: "read",
      summary: "Each particle's place and velocity, in order around the ring",
      result: "json",
      cost: "bounded",
    },
    {
      name: "body.push",
      next: [{ why: "step the body: the push acts from the next step", request: { op: "body.step" } }],
      effect: "reversible",
      summary: "What acts on the body from the next step on, held until the next push: a force on the whole of it, a walk along what it stands on; and once, on the next step alone, a kick",
      params: [
        { name: "force", type: "json", doc: "[x, y], an acceleration added to gravity", optional: true },
        { name: "walk", type: "number", doc: "along the ground, signed", optional: true },
        { name: "kick", type: "json", doc: "[x, y], a velocity added once", optional: true },
      ],
      result: "json",
      undo: "body.seek to the frame before it took effect",
    },
    {
      name: "body.step",
      next: [{ why: "read where the body is now", request: { op: "body.observe" } }],
      effect: "reversible",
      summary: "Steps the body under what is held",
      params: [{ name: "steps", type: "integer", doc: "how many (1 when none is given)", optional: true }],
      result: "json",
      cost: "bounded",
      undo: "body.seek to the frame it began at",
    },
    {
      name: "body.seek",
      next: [{ why: "read the body at the frame returned to", request: { op: "body.observe" } }],
      examples: [{ frame: 240 }],
      effect: "reversible",
      summary: "Returns to a frame within the history kept; what is stepped from there is a new branch",
      params: [{ name: "frame", type: "integer", doc: "the frame to return to" }],
      result: "json",
      cost: "bounded",
      undo: "none within the body: what came after the frame is another branch's",
    },
    {
      name: "body.branch",
      effect: "read",
      summary: "What would be: the body some steps ahead under a given push, observed as body.observe does; the body itself untouched",
      params: [
        { name: "steps", type: "integer", doc: "how far ahead (1 when none is given)", optional: true },
        { name: "force", type: "json", optional: true },
        { name: "walk", type: "number", optional: true },
        { name: "kick", type: "json", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "body.contacts",
      effect: "read",
      summary: "What the last step touched, in words: its place, its squash, its speed, its contacts by kind, and the stages a step goes through",
      result: "string",
    },
  ],
  tasks: [
    {
      name: "see-where-it-is",
      summary: "Read where the body is and what it touches, as numbers and in words",
      doc: "Ask `subjects` first: the subject `body` says what it can do (observation within a budget, control, time, preview) and what it cannot yet (causes, the source of what it puts out, history). `body.observe` gives the frame, the centre, the bounds, the area against the rest area (its squash), the fastest particle's speed and what the last step touched. A body at rest has contacts and a `fastest` near zero; one in the air has none. Rest is that over several steps, not one reading. `body.contacts` says the same in words, and `body.particles` gives every particle when the outline itself is in question.",
      steps: [
        { op: "body.observe" },
        { op: "body.contacts" },
      ],
    },
    {
      name: "push-and-watch",
      summary: "Kick the body, step it, and read where it went",
      doc: "`body.push` holds a `force` and a `walk` from the next step on, until the next push; a `kick` is given once, on the next step alone. Its answer says the frame from which the state shows it (`effective`). `body.step` plays it on: step past `effective` before judging what the push did. The same requests give the same hash, on every platform: run a sequence twice and compare.",
      steps: [
        { op: "body.push", kick: [120, -380] },
        { op: "body.step", steps: 30 },
        { op: "body.observe" },
      ],
    },
    {
      name: "ask-before-pushing",
      summary: "See where a kick would take it some steps ahead, the body itself untouched",
      doc: "Before pushing, ask `body.branch` what would be some steps ahead under a push: the future as `body.observe` gives it, the body itself untouched. A branch's hash is the hash of the same steps played. Compare two branches rather than trying one and seeking back. A refusal says why (steps out of range, a frame outside the history kept): do not repeat it.",
      steps: [
        { op: "body.branch", steps: 30, kick: [0, -400] },
        { op: "body.observe" },
      ],
    },
    {
      name: "go-back-and-try-otherwise",
      summary: "Step on, return to an earlier frame and run from there as a new branch",
      doc: "To try otherwise, `body.seek` back to a frame within the history kept: what is stepped from there is a new branch, and what was held is let go.",
      steps: [
        { op: "body.step", steps: 30 },
        { op: "body.seek", frame: 240 },
        { op: "body.observe" },
      ],
    },
  ],
});
