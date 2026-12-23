// The skeleton designer's view: the bones as a tree, one chosen; beside it, that one worked on. Of a rig in the plane
// (`of`, its name): a child added at its tip, turned by 15° either way, made to reach a target, taken out, keyed at the
// area's moment; the chosen mesh at the bind pose with what each vertex has of the bone, painted by a brush drawn over
// it. Of a character in a document's world (`<doc>/world/<node>/joints`): its joints in a viewport, turned or put
// elsewhere by hand at the area's moment. Of both: the constraints, each with its mix, elbow and removal; the clips and
// tracks. Every node has an explicit id; each edit is the plugin's request, sent as the person's, which is the
// subject's own request and is taken back by the session's undo.
import { defineView } from "openmui/define";

const button = (id: string, text: string, verb: string, args: Record<string, string>) => ({
  type: "button",
  id,
  props: { text, variant: "ghost" },
  on: { activated: [{ verb, args }] },
});
// A row's name, which chooses it: filled while it is the one the view works on.
const choice = (row: string, what: string, value: string) => ({
  type: "button",
  id: `${what}.name`,
  props: { text: { expr: `${row}.shown` }, variant: { expr: `${row}.chosen ? 'primary' : 'ghost'` } },
  on: { activated: [{ verb: "skeleton.designer.choose", args: { [what]: value } }] },
});
const row = (children: object[], id?: string) => ({ type: "row", ...(id === undefined ? {} : { id }), props: { gap: 8 }, children });
const caption = (id: string, expr: string) => ({ type: "text", id, props: { text: { expr }, style: "caption" } });
const heading = (id: string, text: string, children: object[] = []) => row([{ type: "text", id: `${id}.title`, props: { text, style: "label" } }, ...children], id);
const bone = { of: "of", bone: "working.bone" };
const now = { ...bone, time: "moment" };

// What is done to the chosen bone of a rig: its setup, then its keys at the area's moment.
const flat = {
  if: "working.flat",
  then: [
    {
      type: "column",
      id: "flat",
      props: { gap: 4 },
      children: [
        row(
          [
            button("child", "Add child", "skeleton.designer.add", { of: "of", parent: "working.bone" }),
            button("left", "Turn −15°", "skeleton.designer.turn", { ...bone, degrees: "-15" }),
            button("right", "Turn +15°", "skeleton.designer.turn", { ...bone, degrees: "15" }),
            button("reach", "Reach", "skeleton.designer.reach", bone),
            button("remove", "Remove", "skeleton.designer.remove", bone),
          ],
          "setup",
        ),
        row([button("back", "Key −15°", "skeleton.designer.key", { ...now, degrees: "-15" }), button("on", "Key +15°", "skeleton.designer.key", { ...now, degrees: "15" }), button("unkey", "Unkey", "skeleton.designer.unkey", now)], "keyed"),
      ],
    },
  ],
};
// Of a character: what it looks at and reaches for, its keys; turned by the viewport's handles.
const solid = {
  if: "!working.flat",
  then: [
    row(
      [
        button("solid.look", "Look", "skeleton.designer.look", now),
        button("solid.reach", "Reach", "skeleton.designer.reach", now),
        button("solid.key", "Key", "skeleton.designer.key", now),
        button("solid.unkey", "Unkey", "skeleton.designer.unkey", now),
      ],
      "solid",
    ),
  ],
};
const figure = {
  for: "figure",
  in: "figures",
  body: [
    {
      type: "column",
      props: { gap: 6 },
      children: [
        row([{ type: "button", id: "tool", props: { text: { expr: "figure.way" }, variant: "ghost" }, on: { activated: [{ verb: "skeleton.designer.choose", args: { tool: "figure.other" } }] } }], "handles"),
        {
          type: "scene_viewport",
          id: "view",
          props: {
            scene: { expr: "figure.scene" },
            selected: { expr: "figure.selected" },
            tool: { expr: "figure.tool" },
            space: "local",
            x: { expr: "figure.x" },
            y: { expr: "figure.y" },
            z: { expr: "figure.z" },
            distance: { expr: "figure.distance" },
            snap: 0,
            snap_angle: 0,
            label: { expr: "format('The joints of {}', of)" },
            height: 340,
          },
          on: {
            edited: [{ verb: "skeleton.designer.posed", args: { of: "of", item: "event.item", scene: "event.scene", time: "moment" } }],
            picked: [{ verb: "skeleton.designer.pick", args: { of: "of", item: "event.item" } }],
          },
        },
      ],
    },
  ],
};
const weights = [
  { for: "mesh", in: "meshes", body: [row([choice("mesh", "mesh", "mesh.node")])] },
  {
    for: "shown",
    in: "weights",
    body: [
      {
        type: "column",
        props: { gap: 6 },
        children: [
          row(
            [
              caption("weights.title", "shown.title"),
              { type: "button", id: "way", props: { text: { expr: "shown.way" }, variant: "ghost" }, on: { activated: [{ verb: "skeleton.designer.choose", args: { erase: "!shown.erase" } }] } },
            ],
            "weights.head",
          ),
          {
            type: "point_brush",
            id: "weights",
            props: { points: { expr: "shown.points" }, triangles: { expr: "shown.triangles" }, lines: { expr: "shown.lines" }, erase: { expr: "shown.erase" }, label: { expr: "shown.title" }, height: 220 },
            on: { painted: [{ verb: "skeleton.designer.brushed", args: { of: "of", stroke: "event.stroke", radius: "event.radius", strength: "event.strength", erase: "event.erase" } }] },
          },
        ],
      },
    ],
  },
];
const constraints = [
  heading("constraints", "Constraints"),
  {
    for: "constraint",
    in: "constraints",
    body: [
      row([
        caption("constraint.name", "constraint.shown"),
        {
          type: "number_input",
          id: "mix",
          props: { value: { expr: "constraint.mix" }, min: 0, max: 1, step: 0.05, digits: 2, label: "mix" },
          on: { committed: [{ verb: "skeleton.designer.mix", args: { node: "constraint.node", mix: "event.value" } }] },
        },
        { if: "constraint.bends", then: [button("bend", "Other elbow", "skeleton.designer.bend", { node: "constraint.node" })] },
        button("release", "Remove", "skeleton.designer.release", { node: "constraint.node" }),
      ]),
    ],
  },
];
const clips = [
  heading("clips", "Clips", [{ if: "working.flat", then: [button("clip.add", "Add clip", "skeleton.designer.clip", { of: "of" })] }]),
  {
    for: "clip",
    in: "clips",
    body: [
      row([
        { if: "working.flat", then: [choice("clip", "clip", "clip.node")] },
        { if: "!working.flat", then: [caption("clip.shown", "clip.shown"), button("clip.play", "Play from here", "skeleton.designer.play", { of: "of", clip: "clip.name", time: "moment" })] },
      ]),
    ],
  },
  { for: "track", in: "tracks", body: [row([caption("track.name", "track.shown"), button("track.remove", "Remove", "skeleton.designer.release", { node: "track.node" })])] },
];

export default defineView({
  omui: "0.1",
  view: {
    name: "Skeleton",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { workings: "working", bones: "bone", figures: "figure", meshes: "mesh", weights: "shown", constraints: "constraint", clips: "clip", tracks: "track" },
    root: {
      type: "column",
      id: "skeleton",
      props: { padding: 12, grow: 1 },
      children: [
        {
          for: "working",
          in: "workings",
          body: [
            {
              type: "row",
              props: { gap: 16, align: "start" },
              children: [
                {
                  type: "tree_view",
                  id: "bones",
                  props: { model: "bones", value: { expr: "working.bone" }, expanded: { expr: "working.open" }, label: { expr: "format('The bones of {}', of)" }, width: 260, height: 560 },
                  on: { changed: [{ verb: "skeleton.designer.choose", args: { bone: "event.value" } }] },
                },
                {
                  type: "column",
                  id: "chosen",
                  props: { gap: 6, grow: 1, min_width: 0 },
                  children: [{ type: "text", id: "title", props: { text: { expr: "format('{} of {}', working.bone, of)" }, style: "label" } }, flat, solid, figure, ...weights, ...constraints, ...clips],
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
