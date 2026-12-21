// The skeleton designer's cases, as an agent asks them, over their fixture (`fixtures/`: hanim's arm, a rig of a root, an
// upper and a lower arm and a target, its hand a weighted mesh) with hanim's rigs beside it: the bones read as a tree
// and the meshes; a finger added under the lower arm and taken back; the upper arm turned and taken back; the upper
// arm's weight painted on the hand and taken back; a bone that still holds a slot refused when taken out.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "read-the-arm",
      steps: [
        { ask: { op: "skeleton.designer.bones", of: "arm" }, gives: { rows: [{ key: "root", depth: 0 }, { key: "upper", depth: 1, length: 40 }, { key: "lower", depth: 2, parent: "upper" }, { key: "target", depth: 1 }, { key: "spare", depth: 1 }] } },
        { ask: { op: "skeleton.designer.meshes", of: "arm" }, gives: { rows: [{ node: "arm/skins/default/3" }] } },
        { ask: { op: "skeleton.designer.bones" }, gives: { rows: [] } },
      ],
    },
    {
      name: "add-then-undo",
      steps: [
        { ask: { op: "skeleton.designer.add", of: "arm", parent: "lower", name: "finger", length: 12 }, gives: { added: "finger" } },
        { ask: { op: "skeleton.designer.bones", of: "arm" }, gives: { rows: [{ key: "root" }, { key: "upper" }, { key: "lower" }, { key: "target" }, { key: "spare" }, { key: "finger", depth: 3 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.bones", of: "arm" }, gives: { rows: [{ key: "root" }, { key: "upper" }, { key: "lower" }, { key: "target" }, { key: "spare" }] } },
      ],
    },
    {
      name: "turn-then-undo",
      steps: [
        { ask: { op: "skeleton.designer.turn", of: "arm", bone: "upper", degrees: 15 }, gives: { rotation: 15 } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "paint-then-undo",
      steps: [
        { ask: { op: "skeleton.designer.paint", node: "arm/skins/default/3", bone: "upper", at: [76, 0], radius: 10, strength: 1 }, gives: { painted: "arm/skins/default/3" } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "remove-then-undo",
      steps: [
        { ask: { op: "skeleton.designer.remove", of: "arm", bone: "spare" }, gives: { removed: "spare" } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.bones", of: "arm" }, gives: { rows: [{ key: "root" }, { key: "upper" }, { key: "lower" }, { key: "target" }, { key: "spare" }] } },
      ],
    },
    {
      name: "a-held-bone-stays",
      steps: [{ ask: { op: "skeleton.designer.remove", of: "arm", bone: "lower" }, fails: "failed" }],
    },
  ],
});
