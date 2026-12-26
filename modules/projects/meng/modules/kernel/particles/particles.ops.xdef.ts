// A cloud of particles as a subject of the agent kernel (D-173, D-174): what an Agent does with things that fly
// in 3D as a carrier of matter — read what is in flight and what struck what, find those near a place, emit
// more, step, return to a frame, ask what would be. ops-gen makes the table (src/agent/catalog.cppm) and
// the listings (src/agent/particles.ops.json, particles.ops.md); effects are openas's, admission is
// meng.agent.control's. A particle is named by its id (a number, in the order emitted); a material by its name in
// the world's definition of matter; places are metres, [x, y, z] with y up.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "particles",
  module: "meng.particles.agent",
  namespace: "meng::particles::agent",
  generated: "src/agent",
  doc: "Read a cloud of particles in flight — where each is, what it is made of, how hot — and what struck the world, find those near a place, emit more, step it, return to a frame, and ask what would be. Places are metres, `[x, y, z]` with y up. Why a particle is as it is as a record, which law cooled it and which strike turned it, comes with the kernels' record of causes. What it looks like is the world's look (`Look::shade()` over the cloud's state) drawn by `mrender.particle`; what a strike sounds like is the audio engine's.",
  operations: [
    {
      name: "particles.observe",
      effect: "read",
      summary: "The frame, the cloud's fingerprint, how many are in flight (by material), what struck the world in the last step (fastest first) and how many things matter's laws did",
      params: [{ name: "budget", type: "integer", doc: "the most bytes of answer: strikes are left out from the slowest, and `more` says how many", optional: true }],
      result: "json",
    },
    {
      name: "particles.list",
      examples: [{ first: 0, most: 16 }],
      effect: "read",
      summary: "Particles in the order emitted: id, material, place, velocity, age, life left and temperature in kelvin",
      params: [
        { name: "first", type: "integer", doc: "from this place in the order (0 when none is given)", optional: true },
        { name: "most", type: "integer", doc: "at most this many (64 when none is given; 1024 at most)", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "particles.near",
      examples: [{ at: [0, 0, 0], radius: 0.5 }],
      effect: "read",
      summary: "The particles within a distance of a place, the nearest first, as particles.list gives them",
      params: [
        { name: "at", type: "json", doc: "[x, y, z]" },
        { name: "radius", type: "number", doc: "m (1 when none is given)", optional: true },
        { name: "most", type: "integer", doc: "at most this many (64 when none is given; 1024 at most)", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "particles.emit",
      next: [{ why: "step the cloud: they are emitted on the next step", request: { op: "particles.step", steps: 30 } }],
      examples: [{ at: [0, 1, 0], velocity: [0, 3, 0], material: "iron", kelvin: 1500, count: 20, spread: 1 }],
      effect: "reversible",
      summary: "Particles of a material emitted on the next step: at a place, at a speed — `count` of them, their speeds spread by up to `spread` m/s each way, the same spread every run",
      params: [
        { name: "at", type: "json", doc: "[x, y, z]" },
        { name: "velocity", type: "json", doc: "[x, y, z] in m/s ([0, 0, 0] when none is given)", optional: true },
        { name: "material", type: "string", doc: "a material of the world's definition (particles.observe's `materials` lists those in flight)" },
        { name: "kelvin", type: "number", doc: "how hot (the material's own start when none is given)", optional: true },
        { name: "life", type: "number", doc: "seconds (1 when none is given)", optional: true },
        { name: "size", type: "number", doc: "m across (0.02 when none is given)", optional: true },
        { name: "count", type: "integer", doc: "how many (1 when none is given; 4096 at most)", optional: true },
        { name: "spread", type: "number", doc: "m/s each way added to each one's velocity (0 when none is given)", optional: true },
      ],
      result: "json",
      undo: "particles.seek to the frame before it took effect",
    },
    {
      name: "particles.step",
      next: [{ why: "read what happened", request: { op: "particles.observe" } }],
      effect: "reversible",
      summary: "Steps the cloud: flight, the world's surfaces met, one tick of matter's laws",
      params: [{ name: "steps", type: "integer", doc: "how many (1 when none is given)", optional: true }],
      result: "json",
      cost: "bounded",
      undo: "particles.seek to the frame it began at",
    },
    {
      name: "particles.seek",
      next: [{ why: "read the cloud at the frame returned to", request: { op: "particles.observe" } }],
      examples: [{ frame: 60 }],
      effect: "reversible",
      summary: "Returns to a frame within the history kept, bit for bit (a copy of the cloud and the emissions since, played again); what is stepped from there is a new branch",
      params: [{ name: "frame", type: "integer", doc: "the frame to return to" }],
      result: "json",
      cost: "bounded",
      undo: "none within the cloud: what came after the frame is another branch's",
    },
    {
      name: "particles.branch",
      examples: [{ steps: 60, at: [0, 1, 0], velocity: [0, 3, 0], material: "iron", kelvin: 1500, count: 20, spread: 1 }],
      effect: "read",
      summary: "What would be: the cloud some steps ahead, particles emitted first if `at` and `material` are given (as particles.emit takes them), observed as particles.observe does; the cloud itself untouched",
      params: [
        { name: "steps", type: "integer", doc: "how far ahead (1 when none is given)", optional: true },
        { name: "at", type: "json", optional: true },
        { name: "velocity", type: "json", optional: true },
        { name: "material", type: "string", optional: true },
        { name: "kelvin", type: "number", optional: true },
        { name: "life", type: "number", optional: true },
        { name: "size", type: "number", optional: true },
        { name: "count", type: "integer", optional: true },
        { name: "spread", type: "number", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
  ],
  tasks: [
    {
      name: "see-what-is-in-flight",
      summary: "Read the cloud, then the first particles and those near the middle",
      doc: "Ask `subjects` first: the subject `particles` says what it can do (observation within a budget, control, time, preview) and what it cannot yet (causes, the source of what it puts out, history). `particles.observe` gives the frame, the fingerprint, how many are in flight by material, what struck the world's surfaces in the last step (fastest first) and how many things matter's laws did. `particles.list` gives particles in the order emitted, a page at a time with `first` and `most`, and `particles.near` a place gives the nearest first. Each particle says its material, place, velocity, age, life left and temperature in kelvin.",
      steps: [
        { op: "particles.observe" },
        { op: "particles.list", first: 0, most: 16 },
        { op: "particles.near", at: [0, 0, 0], radius: 1 },
      ],
    },
    {
      name: "throw-sparks",
      summary: "Emit hot iron sparks, step a second, and read what struck the world and how hot they are now",
      doc: "`particles.emit` gives particles of a material of the world's definition (`iron`, `stone`, `water` …) on the next step: where, how fast, how hot, how many, and a `spread` of their speeds, the same spread every time at the same frame. Its answer says the frame from which the cloud shows them (`effective`). `particles.step` plays it on: they fly, strike the world's surfaces (bouncing by their material), cool or heat in the air and beside each other by matter's laws, and are gone when their life is over. What struck the world is a step's output: read `particles.observe` after `particles.step`, and step past `effective` before judging an emission. A refusal says why (no such material, a count or a frame out of range) and what to ask next: do not repeat it.",
      steps: [
        { op: "particles.emit", at: [0, 1, 0], velocity: [0, 3, 0], material: "iron", kelvin: 1500, count: 20, spread: 1 },
        { op: "particles.step", steps: 60 },
        { op: "particles.observe" },
        { op: "particles.list", most: 4 },
      ],
    },
    {
      name: "ask-before-emitting",
      summary: "See what an emission would do a second ahead, the cloud itself untouched",
      doc: "Before emitting, ask `particles.branch` with the same emission: the cloud some steps ahead, itself untouched. Compare branches rather than trying one and seeking back. The same requests give the same fingerprint, on every platform: run a sequence twice and compare.",
      steps: [
        { op: "particles.branch", steps: 60, at: [0, 1, 0], velocity: [0, 3, 0], material: "iron", kelvin: 1500, count: 20, spread: 1 },
        { op: "particles.observe" },
      ],
    },
    {
      name: "go-back-and-try-otherwise",
      summary: "Step on, return to an earlier frame and run from there as a new branch",
      doc: "To try otherwise, `particles.seek` back to a frame within the history kept: what is stepped from there is a new branch, and a seek reaches a frame's fingerprint again exactly.",
      steps: [
        { op: "particles.step", steps: 30 },
        { op: "particles.seek", frame: 10 },
        { op: "particles.observe" },
      ],
    },
  ],
});
