// The skeleton designer's view: what it works on over the whole of it — of a character its joints in the 3D viewport,
// turned or placed by their handles; of a rig in the plane a mesh and its bones, the chosen bone's weight painted there.
// Over it while it is worked on (`entered`): the bones as a tree, what is done to the chosen one, and under the tree what
// holds the bones and what moves them (constraints, clips, their keys). Every node has an explicit id; each edit is the
// plugin's request, sent as the person's.
import { defineView } from "openmui/define";

const line = { wrap: false, max_lines: 1 };
const quiet = { style: "caption", color: "text_muted", ...line };
const whole = { position: "absolute", left: 0, top: 0, right: 0, bottom: 0 };
// `says`: a word of the plugin's own (`skeleton.designer.<says>`).
const said = (says: string) => ({ tr: `skeleton.designer.${says}` });
const button = (id: string, says: string, verb: string, args: Record<string, string>) => ({
  type: "button",
  id,
  props: { text: said(says), variant: "ghost" },
  on: { activated: [{ verb, args }] },
});
const small = (id: string, icon: string, says: string, verb: string, args: Record<string, string>) => ({
  type: "tool_button",
  id,
  props: { label: said(says) },
  on: { activated: [{ verb, args }] },
  children: [{ type: "icon", id: `${id}.icon`, props: { name: icon, size: 14, color: "text_muted" } }],
});
const between = (id: string) => ({ type: "box", id, props: { width: 1, height: 20, background: "border" } });
// A row's name, which chooses it: filled while it is the one the view works on.
const choice = (row: string, what: string, value: string) => ({
  type: "button",
  id: `${what}.name`,
  props: { text: { expr: `${row}.shown` }, variant: { expr: `${row}.chosen ? 'primary' : 'ghost'` } },
  on: { activated: [{ verb: "skeleton.designer.choose", args: { [what]: value } }] },
});
const row = (children: object[], id?: string) => ({ type: "row", ...(id === undefined ? {} : { id }), props: { gap: 4, align: "center" }, children });
const caption = (id: string, expr: string) => ({ type: "text", id, props: { text: { expr }, style: "caption", grow: 1, min_width: 0 } });
const bone = { of: "of", bone: "now.bone" };
const now = { ...bone, time: "moment" };

const figure = {
  for: "drawn",
  in: "figure",
  body: [
    {
      type: "stack",
      props: whole,
      children: [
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
            radius: 0,
            label: { expr: "tr('skeleton.designer.joints', {'of': of})" },
            grow: 1,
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
const weights = {
  for: "shown",
  in: "weights",
  body: [
    {
      type: "stack",
      props: whole,
      children: [
        {
          type: "point_brush",
          id: "weights",
          props: {
            points: { expr: "shown.points" },
            triangles: { expr: "shown.triangles" },
            lines: { expr: "shown.lines" },
            view: { expr: "shown.view" },
            erase: { expr: "shown.erase" },
            radius: 0,
            label: { expr: "tr('skeleton.designer.weights', {'mesh': shown.mesh, 'bone': shown.bone})" },
            grow: 1,
          },
          on: { painted: [{ verb: "skeleton.designer.brushed", args: { of: "of", stroke: "event.stroke", radius: "event.radius", strength: "event.strength", erase: "event.erase" } }] },
        },
      ],
    },
  ],
};

// What is done to the chosen bone: of a rig its setup, then its keys at the area's moment; of a character what its joint
// looks at and reaches for, and its keys (it is turned by the viewport's handles).
const flat = {
  if: "now.flat",
  then: [
    button("child", "child", "skeleton.designer.add", { of: "of", parent: "now.bone" }),
    button("reach", "reach", "skeleton.designer.reach", bone),
    small("remove", "minus", "remove", "skeleton.designer.remove", bone),
    between("setup.line"),
    button("back", "key_left", "skeleton.designer.key", { ...now, degrees: "-15" }),
    button("on", "key_right", "skeleton.designer.key", { ...now, degrees: "15" }),
    button("unkey", "unkey", "skeleton.designer.unkey", now),
  ],
};
const solid = {
  if: "!now.flat",
  then: [
    {
      for: "drawn",
      in: "figure",
      body: [
        {
          type: "row",
          children: [
        {
          type: "segmented",
          id: "tool",
          props: {
            value: { expr: "drawn.tool" },
            options: ["rotate", "translate"],
            labels: { expr: "[tr('skeleton.designer.tool.rotate'), tr('skeleton.designer.tool.translate')]" },
            label: said("handles"),
          },
          on: { changed: [{ verb: "skeleton.designer.choose", args: { tool: "event.value" } }] },
        },
          ],
        },
      ],
    },
    between("tool.line"),
    button("solid.look", "look", "skeleton.designer.look", now),
    button("solid.reach", "reach", "skeleton.designer.reach", now),
    button("solid.key", "key", "skeleton.designer.key", now),
    button("solid.unkey", "unkey", "skeleton.designer.unkey", now),
  ],
};
// What the brush paints: which mesh, and whether it adds or takes.
const brush = {
  for: "shown",
  in: "weights",
  body: [
    {
      type: "card",
      props: { padding: 4, gap: 0 },
      children: [
        row(
          [
            { for: "mesh", in: "meshes", body: [row([choice("mesh", "mesh", "mesh.node")])] },
            between("brush.line"),
            {
              type: "segmented",
              id: "way",
              props: {
                value: { expr: "shown.erase ? 'takes' : 'adds'" },
                options: ["adds", "takes"],
                labels: { expr: "[tr('skeleton.designer.adds'), tr('skeleton.designer.takes')]" },
                label: { expr: "tr('skeleton.designer.weights', {'mesh': shown.mesh, 'bone': shown.bone})" },
              },
              on: { changed: [{ verb: "skeleton.designer.choose", args: { erase: "event.value == 'takes'" } }] },
            },
          ],
          "brush",
        ),
      ],
    },
  ],
};

const constraint = {
  for: "constraint",
  in: "constraints",
  body: [
    {
      type: "column",
      props: { gap: 4 },
      children: [
        caption("constraint.name", "tr(format('skeleton.designer.says.{}', constraint.says), constraint)"),
        row([
          {
            type: "slider",
            id: "mix",
            props: { value: { expr: "constraint.mix" }, min: 0, max: 1, step: 0.05, grow: 1, label: said("mix") },
            on: { committed: [{ verb: "skeleton.designer.mix", args: { node: "constraint.node", mix: "event.value" } }] },
          },
          { if: "constraint.bends", then: [small("bend", "loop", "bend", "skeleton.designer.bend", { node: "constraint.node" })] },
          small("release", "close", "remove", "skeleton.designer.release", { node: "constraint.node" }),
        ], "constraint.row"),
      ],
    },
  ],
};
const clips = [
  {
    for: "clip",
    in: "clips",
    body: [
      row([
        { if: "now.flat", then: [choice("clip", "clip", "clip.node")] },
        { if: "!now.flat", then: [caption("clip.shown", "clip.shown"), small("clip.play", "play", "play", "skeleton.designer.play", { of: "of", clip: "clip.name", time: "moment" })] },
      ]),
    ],
  },
  { for: "track", in: "tracks", body: [row([caption("track.name", "track.count < 0 ? track.name : tr('skeleton.designer.track', track)"), small("track.remove", "close", "remove", "skeleton.designer.release", { node: "track.node" })])] },
];
const card = (id: string, children: object[], props = {}) => ({ type: "card", id, props: { padding: 12, gap: 8, ...props }, children });

export default defineView({
  omui: "0.1",
  view: {
    name: "Skeleton",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
      entered: { type: "bool", provided: true },
    },
    models: { working: "now", bones: "bone", figure: "drawn", meshes: "mesh", weights: "shown", constraints: "constraint", clips: "clip", tracks: "track" },
    root: {
      type: "stack",
      id: "skeleton",
      props: { grow: 1, min_width: 0, min_height: 0 },
      children: [
        figure,
        weights,
        {
          if: "entered",
          then: [
            {
              type: "stack",
              id: "over",
              props: { ...whole, pointer_events: "children" },
              children: [
                {
                  for: "now",
                  in: "working",
                  body: [
                    {
                      type: "stack",
                      props: { ...whole, pointer_events: "children" },
                      children: [
                        {
                          type: "column",
                          id: "panels",
                          props: { position: "absolute", left: 12, top: 12, bottom: 60, width: 260, gap: 8, pointer_events: "children" },
                          children: [
                            card(
                              "bones.card",
                              [
                                {
                                  type: "tree_view",
                                  id: "bones",
                                  props: { model: "bones", value: { expr: "now.bone" }, expanded: { expr: "now.open" }, label: { expr: "tr('skeleton.designer.bones', {'of': of})" }, height: 260 },
                                  on: { changed: [{ verb: "skeleton.designer.choose", args: { of: "of", bone: "event.value" } }] },
                                },
                              ],
                              { padding: 6 },
                            ),
                            card("held", [{ type: "text", id: "constraints.title", props: { text: said("constraints"), ...quiet } }, constraint]),
                            card("moved", [
                              row([{ type: "text", id: "clips.title", props: { text: said("clips"), grow: 1, ...quiet } }, { if: "now.flat", then: [small("clip.add", "plus", "clip_add", "skeleton.designer.clip", { of: "of" })] }], "clips"),
                              ...clips,
                            ]),
                          ],
                        },
                        {
                          type: "column",
                          id: "tools",
                          props: { position: "absolute", left: 284, top: 12, gap: 8, align: "start", pointer_events: "children" },
                          children: [card("does", [row([flat, solid], "does.row")], { padding: 4, gap: 0 }), brush],
                        },
                      ],
                    },
                  ],
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
