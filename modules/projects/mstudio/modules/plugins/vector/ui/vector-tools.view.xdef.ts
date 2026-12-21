// The vector tools' view: the shape an area opens (`of`, a hanim object whose shape is a path) drawn by omui's `path`
// in the box its anchors lie in; its anchors a row each, every one made a corner or smooth, split after or taken out
// by a button; the whole grown or shrunk. Every node has an explicit id; each edit is the plugin's request, sent as the
// person's, which writes the shape's own property and is taken back by the session's undo.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "Vector",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { path: "path", anchors: "anchor" },
    root: {
      type: "column",
      id: "vector",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        {
          for: "shown",
          in: "path",
          body: [
            {
              type: "column",
              props: { gap: 6 },
              children: [
                {
                  type: "row",
                  id: "header",
                  props: { gap: 8 },
                  children: [
                    { type: "text", id: "title", props: { text: { expr: "format('{}: {} anchors, {} segments', of, shown.count, shown.segments)" }, style: "label" } },
                    {
                      type: "button",
                      id: "grow",
                      props: { text: "Grow 4", variant: "ghost" },
                      on: { activated: [{ verb: "vector.tools.offset", args: { of: "of", distance: "4", join: "'round'" } }] },
                    },
                    {
                      type: "button",
                      id: "shrink",
                      props: { text: "Shrink 4", variant: "ghost" },
                      on: { activated: [{ verb: "vector.tools.offset", args: { of: "of", distance: "-4", join: "'round'" } }] },
                    },
                  ],
                },
                {
                  type: "path",
                  id: "outline",
                  props: { d: { expr: "shown.d" }, view_box: { expr: "shown.view_box" }, fill: "accent", stroke: "text", stroke_width: 1, label: { expr: "format('The outline of {}', of)" }, height: 180 },
                },
              ],
            },
          ],
        },
        { type: "text", id: "anchors.title", props: { text: "Anchors", style: "label" } },
        {
          for: "anchor",
          in: "anchors",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "place", props: { text: { expr: "anchor.shown" }, style: "caption" } },
                {
                  type: "button",
                  id: "kind",
                  props: { text: { expr: "anchor.corner ? 'Smooth' : 'Corner'" }, variant: "ghost" },
                  on: { activated: [{ verb: "vector.tools.edit", args: { of: "of", what: "'kind'", anchor: "anchor.index", kind: "anchor.corner ? 'smooth' : 'corner'" } }] },
                },
                {
                  type: "button",
                  id: "split",
                  props: { text: "Split after", variant: "ghost" },
                  on: { activated: [{ verb: "vector.tools.edit", args: { of: "of", what: "'insert'", segment: "anchor.index", t: "0.5" } }] },
                },
                {
                  type: "button",
                  id: "remove",
                  props: { text: "Remove", variant: "ghost" },
                  on: { activated: [{ verb: "vector.tools.edit", args: { of: "of", what: "'remove'", anchor: "anchor.index" } }] },
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
