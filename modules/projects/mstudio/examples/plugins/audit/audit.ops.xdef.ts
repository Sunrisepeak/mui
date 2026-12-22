import { defineOps } from "mlibs/define";

export default defineOps({
  product: "audit",
  doc: "What is likely wrong in an animation document: a shape that hardly shows on the background, one of which nothing is drawn and that no step brings in. Findings to look at, not rules.",
  operations: [
    {
      name: "audit.run", effect: "read", summary: "A document's findings, a row each: what, where and why", result: "json",
      params: [{ name: "of", type: "string", doc: "the document, or an address in it (none open: nothing is looked at)", optional: true }],
      examples: [{ op: "audit.run", of: "poster" }],
    },
    {
      name: "audit.show", effect: "reversible", summary: "Select a finding's node, so that every editor shows it", result: "json", undo: "the answer's `undo`",
      params: [{ name: "at", type: "string", doc: "the node" }],
      examples: [{ op: "audit.show", at: "poster/objects/faint" }],
    },
  ],
  tasks: [
    {
      name: "look-at-a-finding",
      summary: "List what is likely wrong in a document, and select one finding's node",
      doc: "audit.run gives a row a finding, with the node it is at; audit.show selects that node, so that every editor shows it. Whether it is a fault is for whoever looks.",
      steps: [{ op: "audit.run", of: "poster" }, { op: "audit.show", at: "poster/objects/faint" }],
    },
  ],
});
