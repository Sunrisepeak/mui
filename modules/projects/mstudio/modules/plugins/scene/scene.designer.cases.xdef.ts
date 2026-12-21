// The 3D designer's cases, as an agent asks them, over their fixture (`fixtures/`: a hanim document whose world has a
// floor, a crate and a ball) with hanim's documents beside it: the world read as a scene and its nodes; the crate moved
// by a viewport's edit and taken back; a sphere added and taken back; the ball painted and taken back; the camera aimed
// at the crate and taken back.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "read-the-yard",
      steps: [
        { ask: { op: "scene.designer.world", of: "yard/world" }, gives: { rows: [{ key: "shown", count: 3 }] } },
        { ask: { op: "scene.designer.nodes", of: "yard/world" }, gives: { rows: [{ key: "yard_world_floor" }, { key: "yard_world_crate", roughness: 0.5 }, { key: "yard_world_ball", shape: "sphere" }] } },
        { ask: { op: "scene.designer.world", of: "nowhere/world" }, fails: "failed" },
        { ask: { op: "scene.designer.world" }, gives: { rows: [] } },
      ],
    },
    {
      name: "move-then-undo",
      steps: [
        { ask: { op: "scene.designer.edited", of: "yard/world", item: "object.yard_world_crate", scene: { objects: [{ id: "yard_world_crate", position: [0, 0, 1], rotation: [0, 0, 0, 1], scale: [1, 1, 1] }] } }, gives: { placed: "yard/world/crate", written: ["at"] } },
        { ask: { op: "scene.designer.nodes", of: "yard/world" }, gives: { rows: [{ key: "yard_world_floor" }, { key: "yard_world_crate" }, { key: "yard_world_ball" }] } },
        { ask: { op: "undo" } },
      ],
    },
    {
      name: "add-then-undo",
      steps: [
        { ask: { op: "scene.designer.add", of: "yard/world", shape: "sphere", at: [0, 1, 0] }, gives: { added: "yard/world/node" } },
        { ask: { op: "scene.designer.world", of: "yard/world" }, gives: { rows: [{ key: "shown", count: 4 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "scene.designer.world", of: "yard/world" }, gives: { rows: [{ key: "shown", count: 3 }] } },
      ],
    },
    {
      name: "paint-then-undo",
      steps: [
        { ask: { op: "scene.designer.paint", at: "yard/world/ball", colour: "#ff6a3d", roughness: 0.9 }, gives: { painted: "yard/world/ball" } },
        { ask: { op: "scene.designer.nodes", of: "yard/world" }, gives: { rows: [{ key: "yard_world_floor" }, { key: "yard_world_crate" }, { key: "yard_world_ball", colour: "#ff6a3d", roughness: 0.9 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "scene.designer.nodes", of: "yard/world" }, gives: { rows: [{ key: "yard_world_floor" }, { key: "yard_world_crate" }, { key: "yard_world_ball", colour: "#3db8ff", roughness: null }] } },
      ],
    },
    {
      name: "look-then-undo",
      steps: [
        { ask: { op: "scene.designer.look", of: "yard/world", at: "yard/world/crate" }, gives: { look: [-1, 0, 0] } },
        { ask: { op: "undo" } },
      ],
    },
  ],
});
