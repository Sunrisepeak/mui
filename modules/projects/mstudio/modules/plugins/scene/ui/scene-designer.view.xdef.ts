// The 3D designer's view: the world an area opens (`of`, hanim: `<doc>/world`) in omui.ui.viewport's `scene_viewport`,
// a handle's edit written by the plugin (the kernel's `place`, one transaction); buttons that add a box, a sphere or a
// cylinder; the nodes a row each, with swatches that paint a node, a rougher or smoother finish and the camera aimed at
// it. Every node has an explicit id; each edit is the plugin's request, sent as the person's, which writes the domain's
// own properties and is taken back by the session's undo.
import { defineView } from "openmui/define";

const swatch = (id: string, says: string, colour: string) => ({
  type: "button",
  id,
  props: { text: { tr: says }, variant: "ghost" },
  on: { activated: [{ verb: "scene.designer.paint", args: { at: "node.address", colour: `'${colour}'` } }] },
});

export default defineView({
  omui: "0.1",
  view: {
    name: "3D",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { world: "world", nodes: "node" },
    root: {
      type: "column",
      id: "scene",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        {
          type: "row",
          id: "header",
          props: { gap: 8 },
          children: [
            { type: "text", id: "title", props: { text: { expr: "tr('scene.designer.title', {'of': of, 'moment': moment})" }, style: "label" } },
            { type: "button", id: "add.box", props: { text: { tr: "scene.designer.box" }, variant: "ghost" }, on: { activated: [{ verb: "scene.designer.add", args: { of: "of", shape: "'box'" } }] } },
            { type: "button", id: "add.sphere", props: { text: { tr: "scene.designer.sphere" }, variant: "ghost" }, on: { activated: [{ verb: "scene.designer.add", args: { of: "of", shape: "'sphere'" } }] } },
            { type: "button", id: "add.cylinder", props: { text: { tr: "scene.designer.cylinder" }, variant: "ghost" }, on: { activated: [{ verb: "scene.designer.add", args: { of: "of", shape: "'cylinder'" } }] } },
          ],
        },
        {
          for: "shown",
          in: "world",
          body: [
            {
              type: "column",
              props: { gap: 6 },
              children: [
                {
                  type: "scene_viewport",
                  id: "view",
                  props: { scene: { expr: "shown.scene" }, label: { expr: "tr('scene.designer.world', {'of': of})" }, height: 280 },
                  on: { edited: [{ verb: "scene.designer.edited", args: { of: "of", item: "event.item", scene: "event.scene" } }] },
                },
              ],
            },
          ],
        },
        { type: "text", id: "nodes.title", props: { text: { tr: "scene.designer.nodes" }, style: "label" } },
        {
          for: "node",
          in: "nodes",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "name", props: { text: { expr: "node.shown" }, style: "caption" } },
                swatch("paint.warm", "scene.designer.warm", "#ff6a3d"),
                swatch("paint.cool", "scene.designer.cool", "#3db8ff"),
                swatch("paint.light", "scene.designer.light", "#f2f2f2"),
                {
                  type: "button",
                  id: "rougher",
                  props: { text: { tr: "scene.designer.rougher" }, variant: "ghost" },
                  on: { activated: [{ verb: "scene.designer.paint", args: { at: "node.address", roughness: "0.9" } }] },
                },
                {
                  type: "button",
                  id: "smoother",
                  props: { text: { tr: "scene.designer.smoother" }, variant: "ghost" },
                  on: { activated: [{ verb: "scene.designer.paint", args: { at: "node.address", roughness: "0.15" } }] },
                },
                {
                  type: "button",
                  id: "look",
                  props: { text: { tr: "scene.designer.look" }, variant: "ghost" },
                  on: { activated: [{ verb: "scene.designer.look", args: { of: "of", at: "node.address" } }] },
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
