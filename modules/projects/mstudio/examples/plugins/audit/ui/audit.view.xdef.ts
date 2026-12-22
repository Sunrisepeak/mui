// The audit's view: a document's findings a row each, pressed to select its node. Every node has an explicit id.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "Audit",
    signals: { of: { type: "string", provided: true }, moment: { type: "double", provided: true } },
    models: { run: "finding" },
    root: {
      type: "column",
      id: "audit",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        { type: "text", id: "title", props: { text: { expr: "format('Findings in {}', of)" }, style: "label" } },
        {
          for: "finding",
          in: "run",
          body: [{ type: "button", props: { text: { expr: "finding.shown" }, variant: "ghost" }, on: { activated: [{ verb: "audit.show", args: { at: "finding.at" } }] } }],
        },
      ],
    },
  },
});
