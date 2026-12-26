// scene.designer's operations: what the 3D designer reads to show a world and its nodes, and the edits it makes —
// each the domain's own request (the kernel's `place`, the world's kind's insert, a property's write), taken back by the
// answer's `undo`.
import { defineOps } from "mlibs/define";

const where = [
  { name: "subject", type: "string", doc: "the designed subject the world is in (none: document, hanim's)", optional: true },
  { name: "of", type: "string", doc: "the world's address, as an area of the view names it (hanim: `<doc>/world`)" },
];
// A view asks before an area names a world: its rows are then none. What the person has chosen it hands on.
const shown = [where[0], { ...where[1], optional: true }, { name: "nodes", type: "list", doc: "the addresses chosen", optional: true }];

export default defineOps({
  product: "scene.designer",
  module: "scene.designer",
  namespace: "scene_designer",
  doc: "The 3D designer: `scene.designer.world` reads a world as a viewport's scene (each node the world places, at its place, turn and size), `scene.designer.nodes` its nodes a row each with their material; `scene.designer.edited` writes what a viewport's edit changed (the kernel's `place`), `scene.designer.add` adds a node of a shape by the world's own kind, `scene.designer.paint` sets a node's colour, roughness or metalness, `scene.designer.look` aims the world's camera at a node. Each change answers the requests that take it back (`undo`).",
  operations: [
    { name: "scene.designer.world", effect: "read", summary: "A world as a viewport's scene, as one row: its objects (each node's shape, place, turn, size and colour)", params: [...shown, { name: "time", type: "number", doc: "the moment (none: 0)", optional: true }], result: "json", examples: [{ op: "scene.designer.world", of: "yard/world" }] },
    { name: "scene.designer.nodes", effect: "read", summary: "A world's nodes, a row each: its address, name, shape, colour, roughness and metalness; where `nodes` is given, those of them alone", params: [...shown, { name: "time", type: "number", doc: "the moment (none: 0)", optional: true }], result: "json", examples: [{ op: "scene.designer.nodes", of: "yard/world" }] },
    {
      name: "scene.designer.edited",
      effect: "reversible",
      summary: "What a viewport's edit changed of a node, written: the object `item` names in `scene`, placed by the kernel's `place` (its place, turn and size, in one transaction)",
      params: [...where, { name: "item", type: "string", doc: "the object edited (`object.<id>`), as the viewport's `edited` names it" }, { name: "scene", type: "json", doc: "the scene as it now is, as the viewport's `edited` gives it" }],
      result: "json",
      undo: "the answer's `undo`: the node's properties as they were",
      examples: [{ op: "scene.designer.edited", of: "yard/world", item: "object.yard_world_crate", scene: { objects: [{ id: "yard_world_crate", position: [0, 0, 1] }] } }],
    },
    {
      name: "scene.designer.add",
      effect: "reversible",
      summary: "A node added to the world by its kind's insert: a `shape` (box, sphere or cylinder) of size 1, at `at`",
      params: [...where, { name: "shape", type: "string", values: ["box", "sphere", "cylinder"] }, { name: "at", type: "json", doc: "where it stands, [x, y, z] (none: the origin)", optional: true }],
      result: "json",
      undo: "the node's kind's remove (the answer's `undo`)",
      examples: [{ op: "scene.designer.add", of: "yard/world", shape: "sphere", at: [0, 1, 0] }],
    },
    {
      name: "scene.designer.choose",
      effect: "read",
      summary: "The node an object of the viewport stands for chosen (`select`): its properties show, and others see it",
      params: [...where, { name: "item", type: "string", doc: "`object.<id>`, as the viewport's `picked` names it; empty: nothing", optional: true }],
      result: "json",
      examples: [{ op: "scene.designer.choose", of: "yard/world", item: "object.yard_world_crate" }],
    },
    {
      name: "scene.designer.paint",
      effect: "reversible",
      summary: "A node's material set: its `colour` (#rrggbb), `roughness` and `metallic` (0 … 1), any of them",
      params: [
        { name: "subject", type: "string", doc: "the designed subject (none: document, hanim's)", optional: true },
        { name: "at", type: "string", doc: "the node's address" },
        { name: "colour", type: "string", doc: "#rrggbb", optional: true },
        { name: "roughness", type: "number", optional: true },
        { name: "metallic", type: "number", optional: true },
      ],
      result: "json",
      undo: "the answer's `undo`: the values before",
      examples: [{ op: "scene.designer.paint", at: "yard/world/crate", colour: "#3db8ff", roughness: 0.3 }],
    },
    {
      name: "scene.designer.look",
      effect: "reversible",
      summary: "The world's camera aimed at a node: the world's `look` set to the node's place",
      params: [...where, { name: "at", type: "string", doc: "the node's address" }],
      result: "json",
      undo: "the answer's `undo`: the camera's aim before",
      examples: [{ op: "scene.designer.look", of: "yard/world", at: "yard/world/ball" }],
    },
  ],
  tasks: [
    {
      name: "put-a-thing-in-the-world",
      summary: "Put a sphere in a world, give one of its things another surface, and look at it",
      doc: "`scene.designer.add` puts a node in the document and answers its address; `scene.designer.paint` writes a surface; `scene.designer.look` turns the view to what is at an address.",
      steps: [
        { op: "scene.designer.add", of: "yard/world", shape: "sphere", at: [0, 1, 0] },
        { op: "scene.designer.paint", at: "yard/world/crate", colour: "#3db8ff", roughness: 0.3 },
        { op: "scene.designer.look", of: "yard/world", at: "yard/world/ball" },
      ],
    },
  ],
});
