// A cellular field's operations as a subject of the agent kernel (D-173,
// D-174): what an Agent does with a field of cells run by a prepared program —
// read a region as numbers, place values, step it, return to a frame, ask
// what would be. ops-gen makes the table (src/agent/catalog.cppm) and the
// listings (src/agent/field.ops.json, field.ops.md); effects are openas's,
// admission is meng.agent.control's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "field",
  module: "meng.cellular.agent",
  namespace: "meng::cellular::agent",
  generated: "src/agent",
  doc: "Read a field of cells as numbers, place values in it, step it, return to a frame, ask what would be, and who changed a cell. Where the field is of matter, a second subject, `matter`, is beside it: use that one for everything but time. What a channel means (a material, a temperature, a count) is the program's: read its owner's notes, do not guess from values. What the field looks like on screen is its presenter's (present) and the renderer's.",
  operations: [
    {
      name: "field.observe",
      effect: "read",
      summary: "The frame, the steps run, the state's hash, the field's shape, and each channel of a region as numbers: least, most, sum, cells not zero",
      params: [
        { name: "region", type: "json", doc: "[x, y, width, height] in cells (the whole field when none is given)", space: "lattice-2d", optional: true },
        { name: "budget", type: "integer", doc: "the most bytes of answer: channels are left out from the last, and `more` says how many", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "field.cells",
      effect: "read",
      summary: "One channel's values in a region, row by row; at most 4096 cells a request",
      params: [
        { name: "channel", type: "integer", doc: "which channel" },
        { name: "region", type: "json", doc: "[x, y, width, height] in cells", space: "lattice-2d" },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "field.place",
      next: [{ why: "step the rules on to see what becomes of it", request: { op: "field.step" } }, { why: "read the field as it is now", request: { op: "field.observe" } }],
      effect: "reversible",
      summary: "Sets one channel to a value over a region; a frame of its own, recorded like a step",
      params: [
        { name: "channel", type: "integer", doc: "which channel" },
        { name: "value", type: "integer", doc: "0 … 4294967295" },
        { name: "region", type: "json", doc: "[x, y, width, height] in cells", space: "lattice-2d" },
      ],
      result: "json",
      cost: "bounded",
      undo: "field.seek to the frame before it",
    },
    {
      name: "field.step",
      next: [{ why: "read the field as it is now", request: { op: "field.observe" } }],
      effect: "reversible",
      summary: "Runs the program a number of steps over the field: the tiles awake (what is at rest sleeps, the result the same); answers where the field is and how many of its tiles sleep",
      params: [{ name: "steps", type: "integer", doc: "how many (1 when none is given)", optional: true }],
      result: "json",
      cost: "bounded",
      undo: "field.seek to the frame it began at",
    },
    {
      name: "field.seek",
      next: [{ why: "read the field at the frame returned to", request: { op: "field.observe" } }],
      examples: [{ frame: 1 }],
      effect: "reversible",
      summary: "Returns to a frame within the history kept; what is run from there is a new branch",
      params: [{ name: "frame", type: "integer", doc: "the frame to return to" }],
      result: "json",
      cost: "bounded",
      undo: "none within the field: what came after the frame is another branch's",
    },
    {
      name: "field.branch",
      effect: "read",
      summary: "What would be: the field some steps ahead, a value placed first when one is given, observed as field.observe does; the field itself untouched",
      params: [
        { name: "steps", type: "integer", doc: "how far ahead (1 when none is given)", optional: true },
        { name: "channel", type: "integer", doc: "with `value` and `place`: placed before the steps", optional: true },
        { name: "value", type: "integer", optional: true },
        { name: "place", type: "json", doc: "[x, y, width, height] in cells", space: "lattice-2d", optional: true },
        { name: "region", type: "json", doc: "the region observed (the whole field when none is given)", space: "lattice-2d", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "field.explain",
      effect: "read",
      summary: "Why a cell holds what it holds, as far as the field knows: its values, the edits on record that cover it — what was written, at which frame, by whom — the latest first, and what the program changed of it in the last step",
      params: [{ name: "cell", type: "json", doc: "[x, y]", space: "lattice-2d" }],
      result: "json",
      cost: "bounded",
    },
  ],
  tasks: [
    {
      name: "read-the-field",
      summary: "Read the field's channels in brief, then one channel's cells in a region",
      doc: "Ask `subjects` first: the subject `field` says what it can do (observation within a budget, control, time, preview, causes) and what it cannot (the source of what it puts out, history). Read numbers before cells: `field.observe` with no region gives the shape, the frame, the steps run and each channel as numbers; over the region in question it gives least, most, sum and cells not zero, which tells where something is. Narrow the region, then `field.cells` reads the few cells that matter (4096 at most a request). With many channels, give a `budget`: channels are left out from the last and `more` says how many. A refusal says why (a region outside the field, more cells than a request reads, a budget below the least answer): ask for less, do not repeat it.",
      steps: [
        { op: "field.observe" },
        { op: "field.cells", channel: 0, region: [0, 0, 4, 4] },
      ],
    },
    {
      name: "place-step-and-look",
      summary: "Place a value, step the rules, and read what became of it",
      doc: "`field.place` sets one channel over a region and is a frame of its own; `field.step` runs the program. Their answers give the frame and the hash, and the same requests give the same hash: run a sequence twice and compare. What must be conserved (a material's sum) is checked with `field.observe`'s `sum` before and after.",
      steps: [
        { op: "field.place", channel: 0, value: 1, region: [9, 0, 1, 3] },
        { op: "field.step", steps: 5 },
        { op: "field.observe" },
      ],
    },
    {
      name: "ask-what-would-be",
      summary: "See the field some steps ahead with a value placed first, the field itself untouched",
      doc: "Before changing the field, ask `field.branch` what would be: a value placed and some steps run on a copy, observed over the region that matters. It never changes the field, and its hash is the hash of the same frames played. Compare two branches rather than trying one and seeking back.",
      steps: [
        { op: "field.branch", steps: 8, channel: 0, value: 1, place: [0, 0, 16, 1] },
      ],
    },
    {
      name: "ask-who-changed-a-cell",
      summary: "Place a value and ask who changed a cell, and what the last step did to it",
      doc: "`field.explain` names who changed a cell and what the last step did to it. Which rule wrote a cell of a field of plain rules is not here (a field of matter says which law, in the matter catalog). The record keeps the last so many things (`kept`); what is older is gone.",
      steps: [
        { op: "field.place", channel: 0, value: 1, region: [10, 3, 3, 1] },
        { op: "field.explain", cell: [11, 3] },
      ],
    },
    {
      name: "go-back-and-try-otherwise",
      summary: "Step on, return to an earlier frame and run from there as a new branch",
      doc: "To try otherwise, `field.seek` back to a frame within the history kept (`earliest` … `latest`): what is run from there is a new branch, and a seek back drops what came after.",
      steps: [
        { op: "field.step", steps: 5 },
        { op: "field.seek", frame: 1 },
        { op: "field.step", steps: 5 },
        { op: "field.observe" },
      ],
    },
  ],
});
