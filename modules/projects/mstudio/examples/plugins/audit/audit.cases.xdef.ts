// The audit's cases over its fixture: a bar that shows and one that hardly does, a disc lost outside the picture and one a
// step brings in.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "what-is-wrong",
      steps: [{ ask: { op: "audit.run", of: "poster" }, gives: { count: 2, rows: [{ kind: "contrast", at: "poster/objects/faint" }, { kind: "unseen", at: "poster/objects/lost" }] } }],
    },
    { name: "show-one", steps: [{ ask: { op: "audit.show", at: "poster/objects/lost" }, gives: { at: "poster/objects/lost" } }] },
    { name: "nothing-open", steps: [{ ask: { op: "audit.run" }, gives: { rows: [] } }] },
  ],
});
