import { defineOps } from "mlibs/define";

export default defineOps({
  product: "notes",
  module: "notes",
  namespace: "notes",
  doc: "Notes on a design's nodes.",
  operations: [
    { name: "notes.add", effect: "reversible", summary: "Add a note to a node", params: [{ name: "at", type: "string" }, { name: "text", type: "string" }], result: "json", undo: "notes kept for the run alone: none to take back on disk" },
    { name: "notes.count", effect: "read", summary: "How many nodes the design has at its top", params: [], result: "json" },
  ],
});
