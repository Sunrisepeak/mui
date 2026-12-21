// A world as one subject (the world plan §6, D-395; feature `world`): its documents designed (meng.dynamics.design's
// operations and facets) and played from them (the runtime's), with the same addresses; these two operations go
// from the one to the other. ops-gen makes the table (src/world/catalog.cppm) and the listings
// (src/world/world.play.ops.json, .md); effects are openas's, admission is meng.agent.control's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "world",
  module: "meng.runtime.world",
  namespace: "meng::runtime::play",
  generated: "src/world",
  doc: "Play a world from its document and stop playing it: the documents stay designed meanwhile (`world.get`, `world.set` and the design facets), and what is played is the world as its document was when play began. An entity's `seat` is a seat of the game at its address (`level/entities/hero`): sit in it through the kernel's `sit` with `subject: \"world\"`, act and look from it with `world.act` and `world.observe`.",
  operations: [
    {
      name: "world.play",
      examples: [{ node: "level" }],
      effect: "reversible",
      summary: "A world played from its document as it is now: its bodies and characters built, each entity's seat offered at the entity's address, from frame 0 at the pace asked. A world already played is played again from its document",
      params: [
        { name: "node", type: "string", doc: "a world (`level`)" },
        { name: "pace", type: "string", doc: "`live` (the world never waits), `lockstep` (it waits for every seated participant each step) or `turns` (live when none)", optional: true },
      ],
      result: "json",
      undo: "world.stop",
    },
    {
      name: "world.playtest",
      examples: [{ node: "level", seat: "hero", script: [{ step: 0, axis: [1, 0] }] }],
      effect: "read",
      summary: "A playtest: the world played from its document as a player plays one seat, on a copy — not the world played, not its document. The script's actions drive the seat's entity, each from its step on as world.act holds it (a character walks by axes 0 and 1 and jumps by button 0, a body is pushed); the answer is what that play leads to: its events and whether the world's expectations hold",
      params: [
        { name: "node", type: "string", doc: "a world (`level`)" },
        { name: "seat", type: "string", doc: "the entity whose seat is played: its id (`hero`) or its address (`level/entities/hero`)" },
        { name: "script", type: "json", doc: "the actions, in order: [{step, axis: [x, z], buttons: [0]}], each held until the next", optional: true },
        { name: "until", type: "number", doc: "seconds to play (the world's `duration` when none)", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "world.stop",
      effect: "reversible",
      summary: "The world played no more: its seats are gone, its documents as they were designed",
      result: "json",
      undo: "world.play of the world played",
    },
  ],
  tasks: [
    {
      name: "playtest-a-seat",
      summary: "Play a seat of a world as a player would, on a copy, and see whether the world's expectations hold",
      doc: "`world.playtest` plays the world from its document with a script of a player's actions on one seat (`step`, `axis`, `buttons`, each held until the next) and answers the consequences of that play: the events, and each of the world's `expectations` held or not with why. Nothing played and nothing written changes: change the document and playtest again, or compare two scripts.",
      steps: [{ op: "world.playtest", node: "level", seat: "hero", script: [{ step: 0, axis: [1, 0] }] }],
    },
    {
      name: "play-what-you-made",
      summary: "Play a world from its document, take a seat in it, act, and look from the seat",
      doc: "`world.play` builds the world from its document now; `seats` with `subject: \"world\"` lists the entities' seats, at their addresses; `sit` takes one. `world.act` with `seat` drives the entity (a character walks by `axis` [x, z] and jumps by button 0; a body is pushed), `world.step` plays on, and `world.observe` with `seat` shows what the seat's sitter sees: a person's view, or the entity's senses. Change the document meanwhile and `world.play` again to play the change.",
      steps: [
        { op: "world.play", node: "level" },
        { op: "world.stop" },
      ],
    },
  ],
});
