// The skeleton designer's cases, as an agent asks them, over their fixture (`fixtures/`: hanim's arm, a rig of a root, an
// upper and a lower arm and a target, its hand a weighted mesh) with hanim's rigs beside it: the bones read as a tree
// and the meshes; a finger added under the lower arm and taken back; the upper arm turned and taken back; the upper
// arm's weight painted on the hand and taken back, by a place and by a stroke over the picture; a bone made to reach,
// a constraint's mix and elbow; a clip added, a bone keyed and unkeyed; what cannot be done refused. And over a
// character in a document's world (`walker`: hanim's mannequin walking up to a ball): its clips, what it looks at and
// reaches for, a joint turned and one put elsewhere.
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
      name: "a-stroke-on-the-shown-mesh",
      steps: [
        { ask: { op: "skeleton.designer.weights", of: "arm" }, gives: { rows: [{ node: "arm/skins/default/3", bone: "lower", points: [[40, -6, 0.5], [76, -6, 1], [76, 6, 1], [40, 6, 0.5]] }] } },
        { ask: { op: "skeleton.designer.choose", bone: "upper" }, gives: { bone: "upper" } },
        { ask: { op: "skeleton.designer.brushed", of: "arm", stroke: [[40, -10], [76, -10]], radius: 10, strength: 1 }, gives: { painted: "arm/skins/default/3" } },
        { ask: { op: "skeleton.designer.weights", of: "arm" }, gives: { rows: [{ bone: "upper", points: [[40, -6, 0.8], [76, -6, 0.6], [76, 6, 0], [40, 6, 0.5]] }] } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.weights", of: "arm" }, gives: { rows: [{ points: [[40, -6, 0.5], [76, -6, 0], [76, 6, 0], [40, 6, 0.5]] }] } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "reach-mix-bend-release",
      steps: [
        { ask: { op: "skeleton.designer.constraints", of: "arm" }, gives: { rows: [{ node: "arm/ik/reach", mix: 1, bends: true }] } },
        { ask: { op: "skeleton.designer.reach", of: "arm", bone: "spare" }, gives: { added: "spare-reach", target: "spare-target" } },
        { ask: { op: "rig.at", file: "arm.rig.xdef.json" }, gives: { ik: [{ name: "reach" }, { name: "spare-reach", apart: 0 }] } },
        { ask: { op: "skeleton.designer.mix", node: "arm/ik/spare-reach", mix: 0.5 }, gives: { mix: 0.5 } },
        { ask: { op: "skeleton.designer.bend", node: "arm/ik/reach" }, gives: { bend: -1 } },
        { ask: { op: "skeleton.designer.release", node: "arm/ik/reach" }, gives: { released: "arm/ik/reach" } },
        { ask: { op: "skeleton.designer.constraints", of: "arm" }, gives: { rows: [{ name: "spare-reach", mix: 0.5 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.constraints", of: "arm" }, gives: { rows: [{ node: "arm/ik/reach", mix: 1 }] } },
        { ask: { op: "skeleton.designer.release", node: "arm/bones/upper" }, fails: "failed" },
      ],
    },
    {
      name: "clip-key-unkey",
      steps: [
        { ask: { op: "skeleton.designer.tracks", of: "arm" }, gives: { rows: [{ name: "target translate", times: "0, 0.5, 1" }, { name: "hand colour" }] } },
        { ask: { op: "skeleton.designer.key", of: "arm", bone: "spare", time: 0.5, degrees: 15 }, gives: { keyed: "spare", time: 0.5 } },
        { ask: { op: "skeleton.designer.key", of: "arm", bone: "spare", time: 0.5, degrees: 15 } },
        { ask: { op: "props", subject: "rig", at: "arm/clips/wave/bones/1" }, gives: { properties: [{ name: "bone", value: "spare" }, { name: "channel", value: "rotate" }, { name: "keys", value: [{ time: 0.5, value: 30 }] }] } },
        { ask: { op: "skeleton.designer.unkey", of: "arm", bone: "spare", time: 0.5 }, gives: { unkeyed: "spare" } },
        { ask: { op: "skeleton.designer.unkey", of: "arm", bone: "spare", time: 0.5 }, fails: "failed" },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.clip", of: "arm", name: "nod", duration: 2 }, gives: { added: "nod" } },
        { ask: { op: "skeleton.designer.clips", of: "arm" }, gives: { rows: [{ name: "wave" }, { name: "nod", duration: 2, chosen: false }] } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "read-a-character",
      steps: [
        { ask: { op: "skeleton.designer.choose", bone: "hand_r" } },
        { ask: { op: "skeleton.designer.constraints", of: "walker/world/figure/joints", time: 2 }, gives: { rows: [{ node: "walker/world/figure/looks/watch" }, { node: "walker/world/figure/reaches/point", mix: 0.9 }] } },
        { ask: { op: "skeleton.designer.clips", of: "walker/world/figure/joints" }, gives: { rows: [{ name: "idle", duration: 2 }, { name: "walk" }, { name: "run" }, { name: "wave" }] } },
        { ask: { op: "skeleton.designer.tracks", of: "walker/world/figure/joints" }, gives: { rows: [{ name: "walk from 0 s" }, { name: "idle from 1.2 s", times: "1.2" }, { times: "1.2, 2" }] } },
        { ask: { op: "skeleton.designer.meshes", of: "walker/world/figure/joints" }, gives: { rows: [] } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "a-character-looks-plays-and-is-keyed",
      steps: [
        { ask: { op: "skeleton.designer.play", of: "walker/world/figure/joints", clip: "run", time: 0.6 }, gives: { plays: "run", start: 0.6 } },
        { ask: { op: "skeleton.designer.look", of: "walker/world/figure/joints", bone: "chest", target: "ball" }, gives: { added: "chest-look", target: "ball" } },
        { ask: { op: "skeleton.designer.key", of: "walker/world/figure/joints", bone: "neck", time: 0.5, degrees: 20 }, gives: { keyed: "neck" } },
        { ask: { op: "skeleton.designer.tracks", of: "walker/world/figure/joints" }, gives: { rows: [{ name: "walk from 0 s" }, { name: "run from 0.6 s" }, { name: "idle from 1.2 s" }, {}, { node: "walker/world/figure/turns/neck", times: "0.5" }] } },
        { ask: { op: "skeleton.designer.unkey", of: "walker/world/figure/joints", bone: "neck", time: 0.5 }, gives: { unkeyed: "neck" } },
        { ask: { op: "skeleton.designer.unkey", of: "walker/world/figure/joints", bone: "neck", time: 0.5 }, fails: "failed" },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "a-joint-put-elsewhere-reaches-for-there",
      steps: [
        { ask: { op: "skeleton.designer.posed", of: "walker/world/figure/joints", item: "object.joint-hand_l", scene: { objects: [{ id: "joint-hand_l", position: [0.3, 1.2, -1.2], rotation: [0, 0, 0, 1] }] } }, gives: { keyed: "hand_l" } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.reach", of: "walker/world/figure/joints", bone: "hand_l", place: [0.3, 1.2, -1.2] }, gives: { added: "hand_l-reach" } },
        { ask: { op: "skeleton.designer.constraints", of: "walker/world/figure/joints" }, gives: { rows: [{}, {}, { name: "hand_l-reach", says: "reaches_left", held: "hand_l", toward: "[0.3,1.2,-1.2]", mix: 1, left: 0 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "skeleton.designer.add", of: "walker/world/figure/joints", parent: "hand_l" }, fails: "failed" },
      ],
    },
    {
      name: "a-held-bone-stays",
      steps: [{ ask: { op: "skeleton.designer.remove", of: "arm", bone: "lower" }, fails: "failed" }],
    },
  ],
});
