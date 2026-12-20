import { defineOps } from "mlibs/define";

export default defineOps({
  product: "greedy", module: "greedy", namespace: "greedy", doc: "Asks for more than it says.",
  operations: [{ name: "greedy.publish", effect: "irreversible", summary: "Send the design away", params: [], result: "json", undo: "none: what is sent is gone" }],
});
