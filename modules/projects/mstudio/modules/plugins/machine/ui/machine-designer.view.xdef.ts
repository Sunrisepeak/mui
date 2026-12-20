// The state machine designer's view: the machine the area names as a graph (omui.ui.graph's `graph_editor`: its states,
// the active ones marked at the area's moment, its transitions with what takes them and their fades), its inputs at that
// moment — each a button that writes into the trial there (a boolean turned over, a trigger fired) — and what each layer
// plays then. A compound state opened (a double click, Enter) shows its children; `Top` the top again. Every node has an explicit
// id; each edit is the plugin's request, sent as the person's, which makes it the machine's own.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "State machine",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { machine: "machine", inputs: "input", sources: "source" },
    root: {
      type: "column",
      id: "designer",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        {
          for: "shown",
          in: "machine",
          body: [
            {
              type: "column",
              props: { gap: 6, grow: 1 },
              children: [
                {
                  type: "row",
                  id: "header",
                  props: { gap: 8 },
                  children: [
                    { type: "text", id: "title", props: { text: { expr: "format('{} at {} s', of, moment)" }, style: "label" } },
                    { type: "text", id: "scope", props: { text: { expr: "shown.scope" }, style: "caption" } },
                    {
                      type: "button",
                      id: "top",
                      props: { text: "Top", variant: "ghost" },
                      on: { activated: [{ verb: "machine.designer.scope", args: { state: "''" } }] },
                    },
                  ],
                },
                {
                  type: "graph_editor",
                  id: "states",
                  props: { graph: { expr: "shown.graph" }, flow: "right", label: { expr: "format('The states of {}', of)" }, grow: 1, min_height: 240 },
                  on: {
                    edited: [{ verb: "machine.designer.edited", args: { of: "of", what: "event.what", item: "event.item", graph: "event.graph" } }],
                    opened: [{ verb: "machine.designer.scope", args: { state: "event.item" } }],
                  },
                },
              ],
            },
          ],
        },
        { type: "text", id: "inputs.title", props: { text: "Inputs", style: "label" } },
        {
          for: "input",
          in: "inputs",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "name", props: { text: { expr: "input.name" } } },
                { type: "text", id: "value", props: { text: { expr: "input.shown" }, style: "caption" } },
                {
                  type: "button",
                  id: "write",
                  props: { text: { expr: "input.type == 'trigger' ? 'Fire' : 'Turn over'" }, variant: "ghost", disabled: { expr: "input.type == 'number'" } },
                  on: { activated: [{ verb: "machine.designer.input", args: { of: "of", time: "moment", name: "input.name" } }] },
                },
              ],
            },
          ],
        },
        { type: "text", id: "sources.title", props: { text: "Playing", style: "label" } },
        { for: "source", in: "sources", body: [{ type: "row", children: [{ type: "text", id: "playing", props: { text: { expr: "source.shown" }, style: "caption" } }] }] },
      ],
    },
  },
});
