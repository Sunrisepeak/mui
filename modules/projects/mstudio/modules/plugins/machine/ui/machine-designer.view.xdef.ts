// The state machine designer's view: the machine or the canvas's behaviour the area names as a graph over the whole of it
// (omui.ui.graph's `graph_editor`: its states, a machine's active ones marked at the area's moment, its transitions with
// what takes them and their fades). What is chosen there is chosen in the machine, so its properties show beside it. Over
// the graph while it is worked on (`entered`): a machine's inputs at that moment, each by what it is — a boolean turned
// over, a trigger fired, a number — written into the trial there, and what each layer plays then by its weight; a
// behaviour's variables, and what it does without leaving a state. A compound state opened (a double click, Enter) shows
// its children, and the way back to the top. Every node has an explicit id; each edit is the plugin's request, sent as
// the person's, which makes it the machine's or the behaviour's own.
import { defineView } from "openmui/define";

const line = { wrap: false, max_lines: 1 };
const quiet = { style: "caption", color: "text_muted", ...line };
// An input tried: written into the trial at the moment.
const tries = (args: object) => [{ verb: "machine.designer.input", args: { of: "of", time: "moment", name: "input.name", ...args } }];

export default defineView({
  omui: "0.1",
  view: {
    name: "State machine",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
      entered: { type: "bool", provided: true },
    },
    models: { machine: "machine", inputs: "input", sources: "source" },
    root: {
      type: "stack",
      id: "designer",
      props: { grow: 1, min_width: 0, min_height: 0 },
      children: [
        {
          for: "shown",
          in: "machine",
          body: [
            {
              type: "stack",
              props: { position: "absolute", left: 0, top: 0, right: 0, bottom: 0 },
              children: [
                {
                  type: "graph_editor",
                  id: "states",
                  props: { graph: { expr: "shown.graph" }, flow: "right", label: { expr: "tr('machine.designer.states', {'of': of})" }, radius: 0, grow: 1 },
                  on: {
                    edited: [{ verb: "machine.designer.edited", args: { of: "of", what: "event.what", item: "event.item", graph: "event.graph" } }],
                    chosen: [{ verb: "machine.designer.choose", args: { of: "of", item: "event.item" } }],
                    opened: [{ verb: "machine.designer.scope", args: { state: "event.item" } }],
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
              props: { position: "absolute", left: 12, top: 12, width: 240, pointer_events: "children" },
              children: [
                {
                  for: "shown",
                  in: "machine",
                  body: [
                    {
                      type: "column",
                      props: { gap: 8, pointer_events: "children" },
                      children: [
                        {
                          if: "shown.scope != ''",
                          then: [
                            {
                              type: "row",
                              id: "way",
                              props: { gap: 4, align: "center" },
                              children: [
                                { type: "button", id: "top", props: { text: { tr: "machine.designer.top" }, icon: "chevron_left" }, on: { activated: [{ verb: "machine.designer.scope", args: { state: "''" } }] } },
                                { type: "text", id: "scope", props: { text: { expr: "shown.scope" }, style: "label", ...line } },
                              ],
                            },
                          ],
                        },
                        {
                          if: "shown.inputs > 0",
                          then: [
                            {
                              type: "card",
                              id: "inputs.card",
                              props: { padding: 12, gap: 8 },
                              children: [
                                { type: "text", id: "inputs.title", props: { text: { expr: "tr(shown.machine ? 'machine.designer.inputs' : 'machine.designer.variables')" }, ...quiet } },
                                {
                                  for: "input",
                                  in: "inputs",
                                  body: [
                                    {
                                      type: "row",
                                      props: { gap: 8, height: 28, align: "center" },
                                      children: [
                                        { if: "input.write != 'turn'", then: [{ type: "text", id: "name", props: { text: { expr: "input.name" }, grow: 1, min_width: 0, ...line } }] },
                                        {
                                          if: "input.write == 'turn'",
                                          then: [{ type: "toggle", id: "turn", props: { checked: { expr: "input.value != 0" }, label: { expr: "input.name" } }, on: { changed: tries({}) } }],
                                        },
                                        {
                                          if: "input.write == 'fire'",
                                          then: [
                                            {
                                              type: "button",
                                              id: "write",
                                              props: { text: { expr: "tr(input.fired ? 'machine.designer.fired' : 'machine.designer.fire')" }, variant: { expr: "input.fired ? 'primary' : 'secondary'" } },
                                              on: { activated: tries({}) },
                                            },
                                          ],
                                        },
                                        {
                                          if: "input.write == 'set'",
                                          then: [{ type: "number_input", id: "set", props: { value: { expr: "input.value" }, digits: 2, zeros: false, step: 0.1, buttons: false, width: 88, label: { expr: "input.name" } }, on: { committed: tries({ value: "event.value" }) } }],
                                        },
                                        { if: "input.write == ''", then: [{ type: "text", id: "value", props: { text: { expr: "input.shown" }, ...quiet } }] },
                                      ],
                                    },
                                  ],
                                },
                              ],
                            },
                          ],
                        },
                        {
                          if: "shown.plays > 0",
                          then: [
                            {
                              type: "card",
                              id: "sources.card",
                              props: { padding: 12, gap: 8 },
                              children: [
                                { type: "text", id: "sources.title", props: { text: { expr: "tr(shown.machine ? 'machine.designer.sources' : 'machine.designer.stays')" }, ...quiet } },
                                {
                                  for: "source",
                                  in: "sources",
                                  body: [
                                    {
                                      type: "column",
                                      props: { gap: 4 },
                                      children: [
                                        { type: "text", id: "playing", props: { text: { expr: "source.source == '' ? source.shown : format('{} · {}', source.source, source.state)" } } },
                                        { if: "source.source != ''", then: [{ type: "progress", id: "weight", props: { value: { expr: "source.weight" }, label: { expr: "source.source" } } }] },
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
              ],
            },
          ],
        },
      ],
    },
  },
});
