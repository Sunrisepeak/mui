// The world panel's view: the world an area opens (`of`, a world document of meng's) with Play, Stop and Step, its
// seats a row each with Sit and Leave (Meng Studio's `studio.sit` and `studio.leave`: the person sits, through their own
// session), and the events of its consequences a row each. Every node has an explicit id; play, stop and step are the
// plugin's requests, sent as the person's.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "World",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { seats: "seat", events: "mark" },
    root: {
      type: "column",
      id: "world",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        { type: "text", id: "title", props: { text: { expr: "format('The world {}', of)" }, style: "label" } },
        {
          type: "row",
          id: "controls",
          props: { gap: 8 },
          children: [
            { type: "button", id: "play", props: { text: "Play", variant: "primary" }, on: { activated: [{ verb: "world.panel.play", args: { of: "of" } }] } },
            { type: "button", id: "step", props: { text: "Step", variant: "ghost" }, on: { activated: [{ verb: "world.panel.step", args: { steps: "30" } }] } },
            { type: "button", id: "stop", props: { text: "Stop", variant: "ghost" }, on: { activated: [{ verb: "world.panel.stop", args: {} }] } },
          ],
        },
        { type: "text", id: "seats.title", props: { text: "Seats", style: "label" } },
        {
          for: "seat",
          in: "seats",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "shown", props: { text: { expr: "seat.shown" }, style: "caption" } },
                { type: "button", id: "sit", props: { text: "Sit", variant: "ghost" }, on: { activated: [{ verb: "studio.sit", args: { subject: "'world'", at: "seat.at" } }] } },
                { type: "button", id: "leave", props: { text: "Leave", variant: "ghost" }, on: { activated: [{ verb: "studio.leave", args: { subject: "'world'", at: "seat.at" } }] } },
              ],
            },
          ],
        },
        { type: "text", id: "events.title", props: { text: "Consequences", style: "label" } },
        { for: "mark", in: "events", body: [{ type: "text", props: { text: { expr: "mark.shown" }, style: "caption" } }] },
      ],
    },
  },
});
