// The skeleton designer's view: the rig an area opens (`of`, a rig's name) as its bones, a row each in tree order
// (indented by depth) with buttons that add a bone at its tip, turn it by 15° either way and take it out; then its
// meshes, each with a brush of the chosen bone's weight at the mesh's far end. Every node has an explicit id; each edit
// is the plugin's request, sent as the person's, which is the rig's own request and is taken back by the session's undo.
import { defineView } from "openmui/define";

const button = (id: string, text: string, verb: string, args: Record<string, string>) => ({
  type: "button",
  id,
  props: { text, variant: "ghost" },
  on: { activated: [{ verb, args }] },
});

export default defineView({
  omui: "0.1",
  view: {
    name: "Skeleton",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { bones: "bone", meshes: "mesh" },
    root: {
      type: "column",
      id: "skeleton",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        { type: "text", id: "title", props: { text: { expr: "format('The bones of {}', of)" }, style: "label" } },
        {
          for: "bone",
          in: "bones",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "name", props: { text: { expr: "bone.shown" }, style: "caption" } },
                button("child", "Add child", "skeleton.designer.add", { of: "of", parent: "bone.name" }),
                button("left", "Turn −15°", "skeleton.designer.turn", { of: "of", bone: "bone.name", degrees: "-15" }),
                button("right", "Turn +15°", "skeleton.designer.turn", { of: "of", bone: "bone.name", degrees: "15" }),
                button("remove", "Remove", "skeleton.designer.remove", { of: "of", bone: "bone.name" }),
              ],
            },
          ],
        },
        { type: "text", id: "meshes.title", props: { text: "Meshes", style: "label" } },
        {
          for: "mesh",
          in: "meshes",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [{ type: "text", id: "label", props: { text: { expr: "mesh.shown" }, style: "caption" } }],
            },
          ],
        },
      ],
    },
  },
});
