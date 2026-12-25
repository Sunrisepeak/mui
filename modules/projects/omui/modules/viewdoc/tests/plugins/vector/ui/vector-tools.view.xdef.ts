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
                    { type: "text", id: "title", props: { text: { expr: "tr('vector.tools.title', {'of': of, 'count': shown.count, 'segments': shown.segments})" }, style: "label" } },
                    {
                      type: "button",
                      id: "grow",
                      props: { text: { tr: "vector.tools.grow" }, variant: "ghost" },
                      on: { activated: [{ verb: "vector.tools.offset", args: { of: "of", distance: "4", join: "'round'" } }] },
                    },
                    {
                      type: "button",
                      id: "shrink",
                      props: { text: { tr: "vector.tools.shrink" }, variant: "ghost" },
                      on: { activated: [{ verb: "vector.tools.offset", args: { of: "of", distance: "-4", join: "'round'" } }] },
                    },
                  ],
                },
                {
                  type: "path",
                  id: "outline",
                  props: { d: { expr: "shown.d" }, view_box: { expr: "shown.view_box" }, fill: "accent", stroke: "text", stroke_width: 1, label: { expr: "tr('vector.tools.outline', {'of': of})" }, height: 180 },
                },
              ],
            },
          ],
        },
        { type: "text", id: "anchors.title", props: { text: { tr: "vector.tools.anchors" }, style: "label" } },
        {
          for: "anchor",
          in: "anchors",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "place", props: { text: { expr: "tr('vector.tools.anchor', {'index': anchor.index, 'place': anchor.place, 'kind': tr(format('vector.tools.kind.{}', anchor.kind))})" }, style: "caption" } },
                {
                  type: "button",
                  id: "kind",
                  props: { text: { expr: "tr(anchor.corner ? 'vector.tools.to_smooth' : 'vector.tools.to_corner')" }, variant: "ghost" },
                  on: { activated: [{ verb: "vector.tools.edit", args: { of: "of", what: "'kind'", anchor: "anchor.index", kind: "anchor.corner ? 'smooth' : 'corner'" } }] },
                },
                {
                  type: "button",
                  id: "split",
                  props: { text: { tr: "vector.tools.split" }, variant: "ghost" },
                  on: { activated: [{ verb: "vector.tools.edit", args: { of: "of", what: "'insert'", segment: "anchor.index", t: "0.5" } }] },
                },
                {
                  type: "button",
                  id: "remove",
                  props: { text: { tr: "vector.tools.remove" }, variant: "ghost" },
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
