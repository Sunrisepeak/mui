// The timeline designer's view: the clips of the timeline the area names, each with where it starts and how long it
// is — drag across a number to scrub it (one edit when the hand lets go) or type one — and what plays at the area's
// moment. Every node has an explicit id; each edit is the timeline's own request, sent as the person's.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "Timeline",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { clips: "clip" },
    root: {
      type: "column",
      id: "timeline",
      props: { gap: 6, padding: 12 },
      children: [
        { type: "text", id: "timeline.title", props: { text: { expr: "format('{} at {} s', of, moment)" }, style: "label" } },
        {
          for: "clip",
          in: "clips",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "label", props: { text: { expr: "clip.label" } } },
                {
                  type: "number_input",
                  id: "at",
                  props: { value: { expr: "clip.at" }, min: 0, step: { expr: "clip.step" }, digits: 2, suffix: "s", label: "start" },
                  on: { committed: [{ verb: "studio.write", args: { subject: "'timeline'", at: "clip.address", property: "'at'", value: "event.value" } }] },
                },
                {
                  type: "number_input",
                  id: "length",
                  props: { value: { expr: "clip.length" }, min: 0, step: { expr: "clip.step" }, digits: 2, suffix: "s", label: "length" },
                  on: { committed: [{ verb: "studio.write", args: { subject: "'timeline'", at: "clip.address", property: "'length'", value: "event.value" } }] },
                },
                { type: "text", id: "playing", props: { text: { expr: "clip.playing ? 'playing' : ''" }, style: "caption" } },
              ],
            },
          ],
        },
      ],
    },
  },
});
