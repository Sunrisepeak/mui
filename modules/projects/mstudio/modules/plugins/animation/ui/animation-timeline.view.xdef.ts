// The animation designer's view, beside the timeline's clips: every clip's keys on a dope sheet (a box chooses keys across
// clips, a drag moves them together, Alt scales their times), and the chosen clip's keyed properties as curves of value
// over time. The clip is the one the person has chosen, on the timeline or anywhere else. Every node has an explicit id;
// each edit is sent as the person's request, held from agents while the hand is down.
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
      selection: { type: "list", provided: true },
    },
    models: { keyed: "row", curves: "row", view: "fit" },
    root: {
      type: "column",
      id: "timeline",
      props: { grow: 1, min_width: 0, min_height: 0 },
      children: [
        {
          type: "dope_sheet",
          id: "keys",
          props: { rows: { expr: "keyed" }, end: fitted("end", 4), rate: fitted("rate", 30), label: { tr: "animation.timeline.keys" }, grow: 1, basis: 0, min_height: 72 },
          on: { changing: hold("keyed"), edited: write("event.rows", "keyed") },
        },
        {
          type: "text",
          id: "curves.title",
          props: {
            text: { expr: "size(curves) > 0 ? tr('animation.timeline.curves', {'clip': lookup(lookup(view, 0), 'clip', '')}) : tr('animation.timeline.choose')" },
            style: "caption",
            color: "text_muted",
            padding_x: 12,
            padding_y: 6,
          },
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
            grow: 1,
            basis: 0,
            min_height: 96,
          },
          on: { changing: hold("curves"), edited: write("event.curves", "curves") },
        },
      ],
    },
  },
});
