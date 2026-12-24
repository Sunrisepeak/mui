// The part designer's view: the part over the whole of it in the 3D viewport, its faces named under the pointer and chosen
// by a click, turned and looked at nearer by hand. Over it while it is worked on (`entered`): the parameters, and of the
// chosen face its size and each dimension that holds it; and the sketch that draws it, flat, its points dragged through
// the solver. Every node has an explicit id; each edit is the plugin's request, sent as the person's.
import { defineView } from "openmui/define";

const line = { wrap: false, max_lines: 1 };
const quiet = { style: "caption", color: "text_muted", ...line };
const panel = { padding: 12, gap: 8 };
const relation = "format(dimension.parameter == '' ? '{}' : '{} = {}', tr(format('part.designer.relation.{}', dimension.relation)), dimension.parameter)";
// A number under its name, typed or dragged.
const number = (id: string, name: object, props: object, committed: object) => ({
  type: "row",
  props: { gap: 8, height: 28, align: "center" },
  children: [
    { type: "text", id: `${id}.name`, props: { text: name, grow: 1, min_width: 0, ...line } },
    { type: "number_input", id: `${id}.value`, props: { digits: 2, zeros: false, step: 1, buttons: false, suffix: "mm", width: 96, label: name, ...props }, on: { committed: [committed] } },
  ],
});

export default defineView({
  omui: "0.1",
  view: {
    name: "Part",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
      entered: { type: "bool", provided: true },
    },
    models: { show: "shown", face: "chosen", dimensions: "dimension", parameters: "parameter", sketch: "drawn" },
    root: {
      type: "stack",
      id: "part",
      props: { grow: 1, min_width: 0, min_height: 0 },
      children: [
        {
          for: "shown",
          in: "show",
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
                    picks: "parts",
                    handles: false,
                    grid: false,
                    yaw: 20,
                    pitch: 30,
                    x: { expr: "shown.x" },
                    y: { expr: "shown.y" },
                    z: { expr: "shown.z" },
                    distance: { expr: "shown.distance" },
                    radius: 0,
                    grow: 1,
                    label: { expr: "tr('part.designer.part', {'of': of})" },
                  },
                  on: { picked: [{ verb: "part.designer.pick", args: { of: "of", item: "event.item" } }] },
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
              props: { position: "absolute", left: 12, top: 12, width: 264, gap: 8, pointer_events: "children" },
              children: [
                {
                  type: "card",
                  id: "parameters.card",
                  props: panel,
                  children: [
                    { type: "text", id: "parameters.title", props: { text: { tr: "part.designer.parameters" }, ...quiet } },
                    {
                      for: "parameter",
                      in: "parameters",
                      body: [number("parameter", { expr: "parameter.name" }, { value: { expr: "parameter.value" } }, { verb: "part.designer.parameter", args: { of: "of", parameter: "parameter.name", value: "event.value" } })],
                    },
                  ],
                },
                {
                  for: "chosen",
                  in: "face",
                  body: [
                    {
                      type: "card",
                      props: panel,
                      children: [
                        { type: "text", id: "face.shown", props: { text: { expr: "tr(format('part.designer.face.{}', chosen.measure), chosen)" }, ...line } },
                        {
                          for: "dimension",
                          in: "dimensions",
                          body: [
                            number("dimension", { expr: relation }, { value: { expr: "dimension.value" }, min: 0 }, {
                              verb: "part.designer.dimension",
                              args: { of: "of", step: "dimension.step", constraint: "dimension.constraint", value: "event.value" },
                            }),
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
        {
          if: "entered",
          then: [
            {
              type: "box",
              id: "sketch",
              props: { position: "absolute", left: 12, bottom: 12, width: 264 },
              children: [
                {
                  for: "drawn",
                  in: "sketch",
                  body: [
                    {
                      type: "card",
                      props: panel,
                      children: [
                        { type: "text", id: "sketch.title", props: { text: { expr: "tr(drawn.name == '' ? 'part.designer.sketch' : 'part.designer.sketch_named', {'step': drawn.step, 'name': drawn.name})" }, ...quiet } },
                        {
                          type: "stack",
                          id: "sketch.stack",
                          props: { height: 160 },
                          children: [
                            { type: "path", id: "sketch.lines", props: { d: { expr: "drawn.d" }, view_box: { expr: "drawn.view_box" }, stroke: "accent", stroke_width: 0.75, label: { tr: "part.designer.lines" }, height: 160 } },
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
          ],
        },
      ],
    },
  },
});
