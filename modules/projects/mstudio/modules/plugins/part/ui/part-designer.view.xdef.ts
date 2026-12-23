// The part designer's view: the part an area opens (`of`) as a plate in omui.ui.viewport, its faces pointed at and
// chosen by a click; the chosen face with the dimensions that hold it, a number each, written when committed; the
// parameters the same; and the sketch of the chosen face's step drawn flat (omui's path) under a manipulator whose boxes
// are its points, a drag sent through the solver. Every node has an explicit id; each edit is the plugin's request, sent
// as the person's, taken back by the session's undo.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "Part",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { show: "shown", face: "chosen", dimensions: "dimension", parameters: "parameter", sketch: "drawn" },
    root: {
      type: "column",
      id: "part",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        {
          for: "shown",
          in: "show",
          body: [
            {
              type: "column",
              props: { gap: 6 },
              children: [
                { type: "text", id: "title", props: { text: { expr: "tr(shown.face == '' ? 'part.designer.title' : 'part.designer.title_face', {'part': shown.part, 'thickness': shown.thickness, 'face': shown.face})" }, style: "label" } },
                {
                  type: "scene_viewport",
                  id: "view",
                  props: {
                    scene: { expr: "shown.scene" },
                    selected: { expr: "shown.selected" },
                    picks: "parts",
                    handles: false,
                    grid: false,
                    yaw: 20,
                    pitch: 30,
                    x: { expr: "shown.x" },
                    y: { expr: "shown.y" },
                    z: { expr: "shown.z" },
                    distance: { expr: "shown.distance" },
                    height: 300,
                    label: { expr: "tr('part.designer.part', {'of': of})" },
                  },
                  on: { picked: [{ verb: "part.designer.pick", args: { of: "of", item: "event.item" } }] },
                },
              ],
            },
          ],
        },
        {
          for: "chosen",
          in: "face",
          body: [{ type: "column", children: [{ type: "text", id: "face.shown", props: { text: { expr: "tr(format('part.designer.face.{}', chosen.measure), chosen)" }, style: "label" } }] }],
        },
        {
          for: "dimension",
          in: "dimensions",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "dimension.name", props: { text: { expr: "format(dimension.parameter == '' ? '{}' : '{} = {}', tr(format('part.designer.relation.{}', dimension.relation)), dimension.parameter)" }, style: "caption" } },
                {
                  type: "number_input",
                  id: "dimension.value",
                  props: { value: { expr: "dimension.value" }, min: 0, step: 1, digits: 2, suffix: "mm", label: { expr: "format(dimension.parameter == '' ? '{}' : '{} = {}', tr(format('part.designer.relation.{}', dimension.relation)), dimension.parameter)" } },
                  on: { committed: [{ verb: "part.designer.dimension", args: { of: "of", step: "dimension.step", constraint: "dimension.constraint", value: "event.value" } }] },
                },
              ],
            },
          ],
        },
        { type: "text", id: "parameters.title", props: { text: { tr: "part.designer.parameters" }, style: "label" } },
        {
          for: "parameter",
          in: "parameters",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "parameter.title", props: { text: { expr: "parameter.name" }, style: "caption" } },
                {
                  type: "number_input",
                  id: "parameter.value",
                  props: { value: { expr: "parameter.value" }, step: 1, digits: 2, label: { expr: "parameter.name" } },
                  on: { committed: [{ verb: "part.designer.parameter", args: { of: "of", parameter: "parameter.name", value: "event.value" } }] },
                },
              ],
            },
          ],
        },
        {
          for: "drawn",
          in: "sketch",
          body: [
            {
              type: "column",
              props: { gap: 4 },
              children: [
                { type: "text", id: "sketch.title", props: { text: { expr: "tr(drawn.name == '' ? 'part.designer.sketch' : 'part.designer.sketch_named', {'step': drawn.step, 'name': drawn.name})" }, style: "label" } },
                {
                  type: "stack",
                  id: "sketch.stack",
                  props: { height: 220 },
                  children: [
                    { type: "path", id: "sketch.lines", props: { d: { expr: "drawn.d" }, view_box: { expr: "drawn.view_box" }, stroke: "text", stroke_width: 0.5, label: { tr: "part.designer.lines" }, height: 220 } },
                    {
                      type: "manipulator",
                      id: "sketch.points",
                      props: { items: { expr: "drawn.items" }, fit: { expr: "drawn.fit" }, handles: false, snap: false, outlines: true, label: { tr: "part.designer.points" } },
                      on: { edited: [{ verb: "part.designer.drag", args: { of: "of", step: "drawn.step", changes: "event.changes", view: "drawn.view" } }] },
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
