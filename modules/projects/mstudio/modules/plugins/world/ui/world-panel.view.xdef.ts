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
        { type: "text", id: "title", props: { text: { expr: "tr('world.panel.title', {'of': of})" }, style: "label" } },
        {
          type: "row",
          id: "controls",
          props: { gap: 8 },
          children: [
            { type: "button", id: "play", props: { text: { tr: "world.panel.play" }, variant: "primary" }, on: { activated: [{ verb: "world.panel.play", args: { of: "of" } }] } },
            { type: "button", id: "step", props: { text: { tr: "world.panel.step" }, variant: "ghost" }, on: { activated: [{ verb: "world.panel.step", args: { steps: "30" } }] } },
            { type: "button", id: "stop", props: { text: { tr: "world.panel.stop" }, variant: "ghost" }, on: { activated: [{ verb: "world.panel.stop", args: {} }] } },
          ],
        },
        { type: "text", id: "seats.title", props: { text: { tr: "world.panel.seats" }, style: "label" } },
        {
          for: "seat",
          in: "seats",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "shown", props: { text: { expr: "tr(seat.sitter == '' ? 'world.panel.empty' : 'world.panel.taken', seat)" }, style: "caption" } },
                { type: "button", id: "sit", props: { text: { tr: "world.panel.sit" }, variant: "ghost" }, on: { activated: [{ verb: "studio.sit", args: { subject: "'world'", at: "seat.at" } }] } },
                { type: "button", id: "leave", props: { text: { tr: "world.panel.leave" }, variant: "ghost" }, on: { activated: [{ verb: "studio.leave", args: { subject: "'world'", at: "seat.at" } }] } },
              ],
            },
          ],
        },
        { type: "text", id: "events.title", props: { text: { tr: "world.panel.events" }, style: "label" } },
        { for: "mark", in: "events", body: [{ type: "text", props: { text: { expr: "tr(mark.kind == 'touch' ? 'world.panel.touch' : 'world.panel.part', mark)" }, style: "caption" } }] },
      ],
    },
  },
});
