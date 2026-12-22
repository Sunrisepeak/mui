// The skeleton designer's view: the rig an area opens (`of`, a rig's name). Its bones, a row each in tree order
// (indented by depth), one chosen; what is done to that one: a child added at its tip, turned by 15° either way, made
// to reach a target, taken out, keyed at the area's moment. The chosen mesh at the bind pose with what each vertex has
// of the chosen bone, painted by a brush drawn over it. Its constraints, each with its mix, elbow and removal. Its
// clips, and the chosen one's tracks. Every node has an explicit id; each edit is the plugin's request, sent as the
// person's, which is the rig's own request and is taken back by the session's undo.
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
const heading = (id: string, text: string, children: object[] = []) => ({ type: "row", id, props: { gap: 8 }, children: [{ type: "text", id: `${id}.title`, props: { text, style: "label" } }, ...children] });

export default defineView({
  omui: "0.1",
  view: {
    name: "Skeleton",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { bones: "bone", meshes: "mesh", weights: "shown", constraints: "constraint", clips: "clip", tracks: "track" },
    root: {
      type: "column",
      id: "skeleton",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        { type: "text", id: "title", props: { text: { expr: "format('The bones of {}', of)" }, style: "label" } },
        { for: "bone", in: "bones", body: [row([choice("bone", "bone", "bone.name")])] },
        // What is done to the chosen bone: its setup, then its keys at the area's moment.
        {
          type: "row",
          id: "chosen",
          children: [
            {
              for: "bone",
              in: "bones",
              body: [
                row([
                  {
                    if: "bone.chosen",
                    then: [
                      button("child", "Add child", "skeleton.designer.add", { of: "of", parent: "bone.name" }),
                      button("left", "Turn −15°", "skeleton.designer.turn", { of: "of", bone: "bone.name", degrees: "-15" }),
                      button("right", "Turn +15°", "skeleton.designer.turn", { of: "of", bone: "bone.name", degrees: "15" }),
                      button("reach", "Reach", "skeleton.designer.reach", { of: "of", bone: "bone.name" }),
                      button("remove", "Remove", "skeleton.designer.remove", { of: "of", bone: "bone.name" }),
                      button("back", "Key −15°", "skeleton.designer.key", { of: "of", bone: "bone.name", time: "moment", degrees: "-15" }),
                      button("on", "Key +15°", "skeleton.designer.key", { of: "of", bone: "bone.name", time: "moment", degrees: "15" }),
                      button("unkey", "Unkey", "skeleton.designer.unkey", { of: "of", bone: "bone.name", time: "moment" }),
                    ],
                  },
                ]),
              ],
            },
          ],
        },
        heading("meshes", "Weights"),
        { for: "mesh", in: "meshes", body: [row([choice("mesh", "mesh", "mesh.node")])] },
        {
          for: "shown",
          in: "weights",
          body: [
            {
              type: "column",
              props: { gap: 6 },
              children: [
                row([
                  { type: "text", id: "weights.title", props: { text: { expr: "shown.title" }, style: "caption" } },
                  { type: "button", id: "way", props: { text: { expr: "shown.way" }, variant: "ghost" }, on: { activated: [{ verb: "skeleton.designer.choose", args: { erase: "!shown.erase" } }] } },
                ], "weights.head"),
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
        heading("constraints", "Constraints"),
        {
          for: "constraint",
          in: "constraints",
          body: [
            row([
              { type: "text", id: "constraint.name", props: { text: { expr: "constraint.shown" }, style: "caption" } },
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
        heading("clips", "Clips", [button("clip.add", "Add clip", "skeleton.designer.clip", { of: "of" })]),
        { for: "clip", in: "clips", body: [row([choice("clip", "clip", "clip.node")])] },
        { for: "track", in: "tracks", body: [row([{ type: "text", id: "track.name", props: { text: { expr: "track.shown" }, style: "caption" } }])] },
      ],
    },
  },
});
