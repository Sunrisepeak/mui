// The animation designer's view: the clips of the timeline the area names, each with where it starts and how long it
// is — drag across a number to scrub it (one edit when the hand lets go) or type one — and what plays at the area's
// moment; every clip's keys on a dope sheet (a box chooses keys across clips, a drag moves them together, Alt scales
// their times); the chosen clip's keyed properties as curves of value over time and its other properties. Every node
// has an explicit id; each edit is sent as the person's request, held from agents while the hand is down.
import { defineView } from "openmui/define";

const hold = (places: string) => [{ verb: "studio.hold", args: { subject: "'timeline'", places } }];
const write = (rows: string, places: string) => [{ verb: "studio.keys", args: { subject: "'timeline'", rows, places } }];
const fitted = (member: string, fallback: number) => ({ expr: `lookup(lookup(view, 0), '${member}', ${fallback})` });

export default defineView({
  omui: "0.1",
  view: {
    name: "Animation",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { clips: "clip", keyed: "row", curves: "row", properties: "property", view: "fit" },
    root: {
      type: "column",
      id: "timeline",
      props: { gap: 6, padding: 12 },
      children: [
        { type: "text", id: "timeline.title", props: { text: { expr: "tr('animation.timeline.title', {'of': of, 'moment': moment})" }, style: "label" } },
        {
          for: "clip",
          in: "clips",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                {
                  type: "button",
                  id: "label",
                  props: { text: { expr: "clip.label" }, variant: { expr: "clip.chosen ? 'primary' : 'secondary'" } },
                  on: { activated: [{ verb: "animation.timeline.choose", args: { clip: "clip.address" } }] },
                },
                {
                  type: "number_input",
                  id: "at",
                  props: { value: { expr: "clip.at" }, min: 0, step: { expr: "clip.step" }, digits: 2, suffix: "s", label: { tr: "animation.timeline.start" } },
                  on: { committed: [{ verb: "studio.write", args: { subject: "'timeline'", at: "clip.address", property: "'at'", value: "event.value" } }] },
                },
                {
                  type: "number_input",
                  id: "length",
                  props: { value: { expr: "clip.length" }, min: 0, step: { expr: "clip.step" }, digits: 2, suffix: "s", label: { tr: "animation.timeline.length" } },
                  on: { committed: [{ verb: "studio.write", args: { subject: "'timeline'", at: "clip.address", property: "'length'", value: "event.value" } }] },
                },
                { type: "text", id: "playing", props: { text: { expr: "clip.playing ? tr('animation.timeline.playing') : ''" }, style: "caption" } },
              ],
            },
          ],
        },
        {
          type: "dope_sheet",
          id: "keys",
          props: { rows: { expr: "keyed" }, end: fitted("end", 4), rate: fitted("rate", 30), label: { tr: "animation.timeline.keys" }, height: 120 },
          on: { changing: hold("keyed"), edited: write("event.rows", "keyed") },
        },
        {
          type: "text",
          id: "curves.title",
          props: { text: { expr: "size(curves) > 0 ? tr('animation.timeline.curves', {'clip': lookup(lookup(view, 0), 'clip', '')}) : tr('animation.timeline.choose')" }, style: "caption" },
        },
        {
          type: "curve_editor",
          id: "curves",
          props: {
            curves: { expr: "curves" },
            x_min: fitted("from", 0),
            x_max: fitted("to", 1),
            y_min: fitted("low", 0),
            y_max: fitted("high", 1),
            snap_x: { expr: "1 / lookup(lookup(view, 0), 'rate', 30)" },
            label: { tr: "animation.timeline.values" },
            height: 180,
          },
          on: { changing: hold("curves"), edited: write("event.curves", "curves") },
        },
        {
          for: "property",
          in: "properties",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "name", props: { text: { expr: "property.name" }, style: "caption", width: 120 } },
                { type: "text", id: "value", props: { text: { expr: "format('{} {}', property.text, property.unit)" } } },
              ],
            },
          ],
        },
      ],
    },
  },
});
