// world.panel's operations: what the world panel reads to show a world's seats and the events of its consequences,
// and what it does — play the world from its document, stop it, step it — each the subject `world`'s own request.
import { defineOps } from "mlibs/define";

const of = { name: "of", type: "string", doc: "the world, as an area of the view names it (`yard`)" };

export default defineOps({
  product: "world.panel",
  module: "world.panel",
  namespace: "world_panel",
  doc: "The world panel: `world.panel.seats` lists the seats of the world played, a row each (its address, what its sitter sees, its tier and who sits); `world.panel.events` the events of the world's consequences, a row each (when, who touches or parts from whom) with whether its expectations hold; `world.panel.play` plays the world from its document, `world.panel.stop` stops it, `world.panel.step` plays steps. The person sits in a seat through Meng Studio's `studio.sit`, never as the plugin. Each change answers the requests that take it back (`undo`).",
  operations: [
    {
      name: "world.panel.seats", effect: "read", summary: "The seats of the world played, a row each: its address, view, tier and sitter (none while it is not played)",
      params: [{ ...of, optional: true }], result: "json",
      examples: [{ op: "world.panel.seats", of: "yard" }],
    },
    {
      name: "world.panel.events", effect: "read", summary: "The events of the world's consequences, a row each in order (when, who touches or parts from whom), and its expectations held or not",
      params: [{ ...of, optional: true }], result: "json",
      examples: [{ op: "world.panel.events", of: "yard" }],
    },
    {
      name: "world.panel.play", effect: "reversible", summary: "The world played from its document as it is now, at a pace",
      params: [of, { name: "pace", type: "string", doc: "live, lockstep or turns (live when none)", optional: true }], result: "json", undo: "world.stop (the answer's `undo`)",
      examples: [{ op: "world.panel.play", of: "yard" }],
    },
    {
      name: "world.panel.stop", effect: "reversible", summary: "The world played no more", result: "json", undo: "the world played again (the answer's `undo`)",
      examples: [{ op: "world.panel.stop" }],
    },
    {
      name: "world.panel.step", effect: "reversible", summary: "Steps of the world played", params: [{ name: "steps", type: "integer", doc: "how many (30 when none)", optional: true }],
      result: "json", undo: "world.seek to the frame it began at",
      examples: [{ op: "world.panel.step", steps: 30 }],
    },
  ],
  tasks: [
    {
      name: "play-and-check",
      summary: "Play a world from its document, step it, and read what happened",
      doc: "`world.panel.play` starts it; `world.panel.step` advances it by steps, the same each time; `world.panel.events` lists what touched what and whether the world's expectations held.",
      steps: [
        { op: "world.panel.play", of: "yard" },
        { op: "world.panel.step", steps: 30 },
        { op: "world.panel.events", of: "yard" },
        { op: "world.panel.stop" },
      ],
    },
  ],
});
