// A world's design as a subject of the agent kernel (the world plan, D-387–D-395): the world documents of a
// directory (`<name>.world.xdef.{json,ts}`, the kind world@2) read, checked, and changed where each value is written
// (mlibs.ts:source), composed of others by id (mlibs.xdef.compose), and placed in three dimensions at a moment by
// running them (meng.dynamics.rigid3). ops-gen makes the table (src/design/catalog.cppm) and the listings
// (src/design/world.ops.json, world.ops.md); effects are openas's, admission is meng.agent.control's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "world",
  module: "meng.dynamics.design",
  namespace: "meng::dynamics::design",
  generated: "src/design",
  doc: "Design a world: its documents (`<name>.world.xdef.json` or `.ts`, a directory of them) as a tree of settings and entities with typed properties, each value with where it is written; every change written where that value is (a literal, or an instance's own member, or an override by id), the world built before anything is written, taken back as it was. Where each entity is at a moment is the world run to it (the facet `world`: `space` with `dimensions: 3`). The design facets (`tree`, `props`, `time`, `space`, `diff`) answer the same as for any designed subject.",
  operations: [
    {
      name: "world.get",
      effect: "read",
      summary: "A world as it is composed, or one entity of it, each value with the file, pointer, line and column it is written at and how it came (document, from, layer, override, variant)",
      params: [
        { name: "node", type: "string", doc: "a world (`level`) or an entity (`level/entities/crate`)" },
      ],
      result: "json",
    },
    {
      name: "world.check",
      effect: "read",
      summary: "Whether a world reads, composes and builds: its problems, each at its pointer with the way out, or how many entities and bodies it makes",
      params: [{ name: "node", type: "string", doc: "a world (`level`)" }],
      result: "json",
    },
    {
      name: "world.consequences",
      examples: [{ node: "level", until: 2 }],
      effect: "read",
      summary: "What a world's design leads to, not played: its events (who begins and ends touching whom, when, how fast), whether its expectations hold (each as data — an entity's x, y, z, speed or touching at a moment — or as a predicate over every entity's values, `crate.y < 0.6 && crate.speed < 0.2`, at a moment or by a deadline; its `owner` said back), and — against another version of its texts — the step the two part, who ends elsewhere, the events only one has. A call that runs out of its budget answers what it reached and goes on from there next time",
      params: [
        { name: "node", type: "string", doc: "a world (`level`)" },
        { name: "until", type: "number", doc: "seconds to run (the world's `duration` when none)", optional: true },
        { name: "against", type: "json", doc: "another version's texts, by file name: the two compared from the same start", optional: true },
        { name: "budget", type: "integer", doc: "milliseconds this call may run (none: to the end)", optional: true },
        { name: "inputs", type: "json", doc: "what is done to it as it runs, in the kernel's words: [{step, entity, walk: [x, y, z], jump: speed, push: [x, y, z]}] — a character walks (held until told otherwise) and jumps, a body is pushed (N·s); such a run is whole and kept by no one", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "world.why",
      examples: [{ node: "level", mark: 0 }],
      effect: "read",
      summary: "Why an event happened: the events before it that involve its entities, back through those, latest first",
      params: [
        { name: "node", type: "string", doc: "a world (`level`)" },
        { name: "mark", type: "integer", doc: "the event's index in world.consequences' `marks`" },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "world.set",
      next: [{ why: "read the entity as it is written now", request: { op: "world.get", node: "level/entities/crate" } }],
      examples: [{ node: "level/entities/crate", property: "at", value: [0, 3, 0] }],
      effect: "reversible",
      summary: "A property of a world's settings or of an entity set where its value is written; `null` takes an optional one out. A value another document gives is set on this world's own instance, or by an override with the entity's id",
      params: [
        { name: "node", type: "string", doc: "`level/settings` or `level/entities/<id>`" },
        { name: "property", type: "string", doc: "its name: `at`, `turn`, `scale`, `label`, `material.density` …" },
        { name: "value", type: "json", doc: "the new value; null takes an optional property out" },
      ],
      result: "json",
      undo: "world.set with the value before",
    },
    {
      name: "world.add",
      examples: [{ node: "level", entity: { id: "ball", shape: { sphere: 0.3 }, at: [1, 4, 0] } }],
      effect: "reversible",
      summary: "An entity added to a world, its id its own (a taken one gets a number)",
      params: [
        { name: "node", type: "string", doc: "the world" },
        { name: "entity", type: "json", doc: "the entity: `id`, and its body, shape, place and the rest (or `from`)", optional: true },
        { name: "from", type: "string", doc: "an entity of this world: a copy of it is added, as it is written, under an id of its own", optional: true },
        { name: "index", type: "integer", doc: "where among the world's own entities (its end when none)", optional: true },
      ],
      result: "json",
      undo: "world.remove of the entity",
    },
    {
      name: "world.remove",
      examples: [{ node: "level/entities/crate" }],
      effect: "reversible",
      summary: "An entity taken out: from the world's own text, or, when another document gives it, by an entry `$remove` with its id",
      params: [{ name: "node", type: "string", doc: "`level/entities/<id>`" }],
      result: "json",
      undo: "world.add of the entity as it was, where it was",
    },
    {
      name: "world.restore",
      examples: [{ node: "level/entities/lamp" }],
      effect: "reversible",
      summary: "An entity another document gives, taken out by this world (an entry `$remove` with its id), given back",
      params: [{ name: "node", type: "string", doc: "`level/entities/<id>`" }],
      result: "json",
      undo: "world.remove of the entity",
    },
    {
      name: "world.move",
      examples: [{ node: "level/entities/crate", index: 0 }],
      effect: "reversible",
      summary: "An entity moved among the world's own entities",
      params: [
        { name: "node", type: "string", doc: "`level/entities/<id>`" },
        { name: "index", type: "integer", doc: "before which of them, as they are before the move" },
      ],
      result: "json",
      undo: "world.move back to where it was",
    },
    {
      name: "world.edit",
      examples: [{ edits: [{ op: "world.set", node: "level/entities/crate", property: "at", value: [0, 2, 0] }, { op: "world.set", node: "level/settings", property: "hz", value: 120 }] }],
      effect: "reversible",
      summary: "Several of world.set, world.add, world.remove and world.move as one change of one world: each worked out on what the ones before it left, the world built and written once, taken back as one",
      params: [{ name: "edits", type: "json", doc: "the requests, in order, each as it would be sent alone" }],
      result: "json",
      undo: "the edits' undos, the last first",
    },
  ],
  tasks: [
    {
      name: "see-a-world",
      summary: "Read a world's entities, their properties and where each value is written",
      doc: "Ask `tree` with `subject: \"world\"` for the worlds of the directory and their entities, `props` for an entity's typed properties (each with the request that writes it), and `world.get` for its values with the file, pointer, line and column each is written at. A value another document gives (an instance's `$from`, a layer) says so: change it there, or set it here and it is this world's own.",
      steps: [
        { op: "world.check", node: "level" },
        { op: "world.get", node: "level/entities/crate" },
      ],
    },
    {
      name: "move-and-look",
      summary: "Move an entity, then see where the world puts it a moment on",
      doc: "`world.set` writes `at` where it is written; the world is built before it is written, and a change it cannot build is refused with why. `space` with `of`, `time` and `dimensions: 3` runs the world to that moment and gives each entity's place, turn and size: where the crate fell to, not only where it was put. `undo` takes the change back as it was, byte for byte.",
      steps: [
        { op: "world.set", node: "level/entities/crate", property: "at", value: [0, 3, 0] },
        { op: "world.get", node: "level/entities/crate" },
      ],
    },
  ],
});
