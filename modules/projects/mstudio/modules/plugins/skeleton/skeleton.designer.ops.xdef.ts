// skeleton.designer's operations: what the skeleton designer reads to show a rig's bones and meshes, and the edits it
// makes — each the `rig` subject's own request (rig.insert, rig.set, rig.remove, rig.paint), taken back by the answer's
// `undo`.
import { defineOps } from "mlibs/define";

const of = { name: "of", type: "string", doc: "the rig's name, as an area of the view names it (`arm`)", optional: true };

export default defineOps({
  product: "skeleton.designer",
  module: "skeleton.designer",
  namespace: "skeleton_designer",
  doc: "The skeleton designer: `skeleton.designer.bones` reads a rig's bones as a tree, a row each (its depth, parent, length and turn), `skeleton.designer.meshes` its mesh attachments; `skeleton.designer.add` adds a bone under another at its tip, `skeleton.designer.turn` turns a bone's setup, `skeleton.designer.remove` takes a bone out, `skeleton.designer.paint` paints a bone's weight on a mesh at the bind pose. Each change answers the requests that take it back (`undo`).",
  operations: [
    { name: "skeleton.designer.bones", effect: "read", summary: "A rig's bones as a tree, a row each: its name, depth, parent, length and turn (degrees)", params: [of], result: "json", examples: [{ op: "skeleton.designer.bones", of: "arm" }] },
    { name: "skeleton.designer.meshes", effect: "read", summary: "A rig's mesh attachments, a row each: its address, skin, slot and name", params: [of], result: "json", examples: [{ op: "skeleton.designer.meshes", of: "arm" }] },
    {
      name: "skeleton.designer.add",
      effect: "reversible",
      summary: "A bone added under `parent`, at its tip, `length` long (none: 20), named `name` (none: the parent's name and a number)",
      params: [{ ...of, optional: false }, { name: "parent", type: "string" }, { name: "name", type: "string", optional: true }, { name: "length", type: "number", optional: true }],
      result: "json",
      undo: "rig.remove of the bone (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.add", of: "arm", parent: "lower", name: "finger", length: 12 }],
    },
    {
      name: "skeleton.designer.turn",
      effect: "reversible",
      summary: "A bone's setup turned by `degrees` (its `rotation` written)",
      params: [{ ...of, optional: false }, { name: "bone", type: "string" }, { name: "degrees", type: "number" }],
      result: "json",
      undo: "the turn before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.turn", of: "arm", bone: "upper", degrees: 15 }],
    },
    {
      name: "skeleton.designer.remove",
      effect: "reversible",
      summary: "A bone taken out by its kind's remove (refused while a slot or a bone still hangs on it)",
      params: [{ ...of, optional: false }, { name: "bone", type: "string" }],
      result: "json",
      undo: "rig.insert of the bone where it was (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.remove", of: "arm", bone: "spare" }],
    },
    {
      name: "skeleton.designer.paint",
      effect: "reversible",
      summary: "A bone's weight painted on a mesh's vertices at the bind pose (rig.paint): within `radius` of `at`, `strength` more of `bone` (`erase`: less)",
      params: [
        { name: "node", type: "string", doc: "the mesh attachment, as skeleton.designer.meshes gives it" },
        { name: "bone", type: "string" },
        { name: "at", type: "json", doc: "[x, y] in the world of the bind pose" },
        { name: "radius", type: "number", optional: true },
        { name: "strength", type: "number", optional: true },
        { name: "erase", type: "boolean", optional: true },
      ],
      result: "json",
      undo: "the vertices before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.paint", node: "arm/skins/default/3", bone: "upper", at: [76, 0], radius: 10, strength: 0.5 }],
    },
  ],
});
