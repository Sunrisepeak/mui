// The 3D designer's view: the world an area opens (`of`, hanim: `<doc>/world`) over the whole of it in omui.ui.viewport's
// `scene_viewport`, a handle's edit written by the plugin (the kernel's `place`, one transaction). Over it while it is
// worked on (`entered`): what a handle does, the forms that can be put in; and of the node chosen, quickly, its colour,
// how rough it is and the camera aimed at it — all its properties show beside it. Every node has an explicit id; each
// edit is the plugin's request, sent as the person's, and is taken back by the session's undo.
import { defineView } from "openmui/define";

const bar = { padding: 4, gap: 4 };
const line = { wrap: false, max_lines: 1 };
const icon = (id: string, name: string) => ({ type: "icon", id: `${id}.icon`, props: { name, size: 16, color: "text" } });
const adds = (shape: string) => ({
  type: "tool_button",
  id: `add.${shape}`,
  props: { label: { tr: `scene.designer.${shape}` } },
  on: { activated: [{ verb: "scene.designer.add", args: { of: "of", shape: `'${shape}'` } }] },
  children: [icon(`add.${shape}`, shape)],
});
const swatch = (name: string, colour: string) => ({
  type: "tool_button",
  id: `paint.${name}`,
  props: { label: { tr: `scene.designer.${name}` }, selected: { expr: `node.colour == '${colour}'` } },
  on: { activated: [{ verb: "scene.designer.paint", args: { at: "node.address", colour: `'${colour}'` } }] },
  children: [{ type: "box", id: `paint.${name}.colour`, props: { width: 16, height: 16, radius: 8, background: colour, border_color: "border_strong", border_width: 1 } }],
});

export default defineView({
  omui: "0.1",
  view: {
    name: "3D",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
      selection: { type: "list", provided: true },
      entered: { type: "bool", provided: true },
      tool: { type: "string", value: "translate" },
    },
    models: { world: "world", nodes: "node" },
    root: {
      type: "stack",
      id: "scene",
      props: { grow: 1, min_width: 0, min_height: 0 },
      children: [
        {
          for: "shown",
          in: "world",
          body: [
            {
              type: "stack",
              props: { position: "absolute", left: 0, top: 0, right: 0, bottom: 0 },
              children: [
                {
                  type: "scene_viewport",
                  id: "view",
                  props: {
                    scene: { expr: "shown.scene" },
                    selected: { expr: "shown.selected" },
                    tool: { expr: "tool" },
                    x: { expr: "shown.x" },
                    y: { expr: "shown.y" },
                    z: { expr: "shown.z" },
                    distance: { expr: "shown.distance" },
                    radius: 0,
                    grow: 1,
                    label: { expr: "tr('scene.designer.world', {'of': of})" },
                  },
                  on: {
                    edited: [{ verb: "scene.designer.edited", args: { of: "of", item: "event.item", scene: "event.scene" } }],
                    picked: [{ verb: "scene.designer.choose", args: { of: "of", item: "event.item" } }],
                  },
                },
              ],
            },
          ],
        },
        {
          if: "entered",
          then: [
            {
              type: "column",
              id: "panels",
              props: { position: "absolute", left: 12, top: 12, gap: 8, align: "start", pointer_events: "children" },
              children: [
                {
                  type: "card",
                  id: "tools",
                  props: bar,
                  children: [
                    {
                      type: "row",
                      id: "tools.row",
                      props: { gap: 4, align: "center" },
                      children: [
                        {
                          type: "segmented",
                          id: "handles",
                          props: {
                            value: { bind: "tool" },
                            options: ["translate", "rotate", "scale"],
                            labels: { expr: "[tr('scene.designer.translate'), tr('scene.designer.rotate'), tr('scene.designer.scale')]" },
                            label: { tr: "scene.designer.handles" },
                          },
                        },
                        { type: "box", id: "tools.line", props: { width: 1, height: 20, background: "border" } },
                        adds("box"),
                        adds("sphere"),
                        adds("cylinder"),
                      ],
                    },
                  ],
                },
                {
                  for: "node",
                  in: "nodes",
                  body: [
                    {
                      type: "card",
                      props: bar,
                      children: [
                        {
                          type: "row",
                          id: "chosen.row",
                          props: { gap: 4, height: 28, padding_x: 6, align: "center" },
                          children: [
                            { type: "text", id: "name", props: { text: { expr: "node.name" }, style: "label", max_width: 140, ...line } },
                            { type: "box", id: "chosen.room", props: { width: 8 } },
                            { if: "node.painted", then: [swatch("warm", "#ff6a3d"), swatch("cool", "#3db8ff"), swatch("light", "#f2f2f2"), swatch("dark", "#2a2d34")] },
                            {
                              if: "node.roughness != null",
                              then: [
                                {
                                  type: "slider",
                                  id: "roughness",
                                  props: { value: { expr: "node.roughness" }, min: 0, max: 1, step: 0.05, width: 96, label: { tr: "scene.designer.roughness" } },
                                  on: { changed: [{ verb: "scene.designer.paint", args: { at: "node.address", roughness: "event.value" } }] },
                                },
                              ],
                            },
                            {
                              type: "tool_button",
                              id: "look",
                              props: { label: { tr: "scene.designer.look" } },
                              on: { activated: [{ verb: "scene.designer.look", args: { of: "of", at: "node.address" } }] },
                              children: [icon("look", "camera")],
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
      ],
    },
  },
});
