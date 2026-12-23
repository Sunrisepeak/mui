// The skeleton designer's view: the bones as a tree, one chosen; beside it, that one worked on. Of a rig in the plane
// (`of`, its name): a child added at its tip, turned by 15° either way, made to reach a target, taken out, keyed at the
// area's moment; the chosen mesh at the bind pose with what each vertex has of the bone, painted by a brush drawn over
// it. Of a character in a document's world (`<doc>/world/<node>/joints`): its joints in a viewport, turned or put
// elsewhere by hand at the area's moment. Of both: the constraints, each with its mix, elbow and removal; the clips and
// tracks. Every node has an explicit id; each edit is the plugin's request, sent as the person's, which is the
// subject's own request and is taken back by the session's undo.
import { defineView } from "openmui/define";

// `says`: a word of the plugin's own (`skeleton.designer.<says>`).
const said = (says: string) => ({ tr: `skeleton.designer.${says}` });
const button = (id: string, says: string, verb: string, args: Record<string, string>) => ({
  type: "button",
  id,
  props: { text: said(says), variant: "ghost" },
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
const heading = (id: string, children: object[] = []) => row([{ type: "text", id: `${id}.title`, props: { text: said(id), style: "label" } }, ...children], id);
const bone = { of: "of", bone: "now.bone" };
const now = { ...bone, time: "moment" };

// What is done to the chosen bone of a rig: its setup, then its keys at the area's moment.
const flat = {
  if: "now.flat",
  then: [
    {
      type: "column",
      id: "flat",
      props: { gap: 4 },
      children: [
        row(
          [
            button("child", "child", "skeleton.designer.add", { of: "of", parent: "now.bone" }),
            button("left", "turn_left", "skeleton.designer.turn", { ...bone, degrees: "-15" }),
            button("right", "turn_right", "skeleton.designer.turn", { ...bone, degrees: "15" }),
            button("reach", "reach", "skeleton.designer.reach", bone),
            button("remove", "remove", "skeleton.designer.remove", bone),
          ],
          "setup",
        ),
        row([button("back", "key_left", "skeleton.designer.key", { ...now, degrees: "-15" }), button("on", "key_right", "skeleton.designer.key", { ...now, degrees: "15" }), button("unkey", "unkey", "skeleton.designer.unkey", now)], "keyed"),
      ],
    },
  ],
};
// Of a character: what it looks at and reaches for, its keys; turned by the viewport's handles.
const solid = {
  if: "!now.flat",
  then: [
    row(
      [
        button("solid.look", "look", "skeleton.designer.look", now),
        button("solid.reach", "reach", "skeleton.designer.reach", now),
        button("solid.key", "key", "skeleton.designer.key", now),
        button("solid.unkey", "unkey", "skeleton.designer.unkey", now),
      ],
      "solid",
    ),
  ],
};
const figure = {
  for: "drawn",
  in: "figure",
  body: [
    {
      type: "column",
      props: { gap: 6 },
      children: [
        row([{ type: "button", id: "tool", props: { text: { expr: "tr(format('skeleton.designer.tool.{}', drawn.tool))" }, variant: "ghost" }, on: { activated: [{ verb: "skeleton.designer.choose", args: { tool: "drawn.other" } }] } }], "handles"),
        {
          type: "scene_viewport",
          id: "view",
          props: {
            scene: { expr: "drawn.scene" },
            selected: { expr: "drawn.selected" },
            tool: { expr: "drawn.tool" },
            space: "local",
            x: { expr: "drawn.x" },
            y: { expr: "drawn.y" },
            z: { expr: "drawn.z" },
            distance: { expr: "drawn.distance" },
            snap: 0,
            snap_angle: 0,
            label: { expr: "tr('skeleton.designer.joints', {'of': of})" },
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
              caption("weights.title", "tr('skeleton.designer.weights', {'mesh': shown.mesh, 'bone': shown.bone})"),
              { type: "button", id: "way", props: { text: { expr: "tr(shown.erase ? 'skeleton.designer.takes' : 'skeleton.designer.adds')" }, variant: "ghost" }, on: { activated: [{ verb: "skeleton.designer.choose", args: { erase: "!shown.erase" } }] } },
            ],
            "weights.head",
          ),
          {
            type: "point_brush",
            id: "weights",
            props: { points: { expr: "shown.points" }, triangles: { expr: "shown.triangles" }, lines: { expr: "shown.lines" }, erase: { expr: "shown.erase" }, label: { expr: "tr('skeleton.designer.weights', {'mesh': shown.mesh, 'bone': shown.bone})" }, height: 220 },
            on: { painted: [{ verb: "skeleton.designer.brushed", args: { of: "of", stroke: "event.stroke", radius: "event.radius", strength: "event.strength", erase: "event.erase" } }] },
          },
        ],
      },
    ],
  },
];
const constraints = [
  heading("constraints"),
  {
    for: "constraint",
    in: "constraints",
    body: [
      row([
        caption("constraint.name", "tr(format('skeleton.designer.says.{}', constraint.says), constraint)"),
        {
          type: "number_input",
          id: "mix",
          props: { value: { expr: "constraint.mix" }, min: 0, max: 1, step: 0.05, digits: 2, label: said("mix") },
          on: { committed: [{ verb: "skeleton.designer.mix", args: { node: "constraint.node", mix: "event.value" } }] },
        },
        { if: "constraint.bends", then: [button("bend", "bend", "skeleton.designer.bend", { node: "constraint.node" })] },
        button("release", "remove", "skeleton.designer.release", { node: "constraint.node" }),
      ]),
    ],
  },
];
const clips = [
  heading("clips", [{ if: "now.flat", then: [button("clip.add", "clip_add", "skeleton.designer.clip", { of: "of" })] }]),
  {
    for: "clip",
    in: "clips",
    body: [
      row([
        { if: "now.flat", then: [choice("clip", "clip", "clip.node")] },
        { if: "!now.flat", then: [caption("clip.shown", "clip.shown"), button("clip.play", "play", "skeleton.designer.play", { of: "of", clip: "clip.name", time: "moment" })] },
      ]),
    ],
  },
  { for: "track", in: "tracks", body: [row([caption("track.name", "track.count < 0 ? track.name : tr('skeleton.designer.track', track)"), button("track.remove", "remove", "skeleton.designer.release", { node: "track.node" })])] },
];

export default defineView({
  omui: "0.1",
  view: {
    name: "Skeleton",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { working: "now", bones: "bone", figure: "drawn", meshes: "mesh", weights: "shown", constraints: "constraint", clips: "clip", tracks: "track" },
    root: {
      type: "column",
      id: "skeleton",
      props: { padding: 12, grow: 1 },
      children: [
        {
          for: "now",
          in: "working",
          body: [
            {
              type: "row",
              props: { gap: 16, align: "start" },
              children: [
                {
                  type: "tree_view",
                  id: "bones",
                  props: { model: "bones", value: { expr: "now.bone" }, expanded: { expr: "now.open" }, label: { expr: "tr('skeleton.designer.bones', {'of': of})" }, width: 260, height: 560 },
                  on: { changed: [{ verb: "skeleton.designer.choose", args: { bone: "event.value" } }] },
                },
                {
                  type: "column",
                  id: "chosen",
                  props: { gap: 6, grow: 1, min_width: 0 },
                  children: [{ type: "text", id: "title", props: { text: { expr: "tr('skeleton.designer.title', {'bone': now.bone, 'of': of})" }, style: "label" } }, flat, solid, figure, ...weights, ...constraints, ...clips],
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
