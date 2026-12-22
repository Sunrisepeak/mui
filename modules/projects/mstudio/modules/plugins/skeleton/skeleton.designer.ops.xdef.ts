// skeleton.designer's operations: what the skeleton designer reads to show a rig — its bones, meshes, weights,
// constraints and clips — and the edits it makes, each made of the `rig` subject's own requests (rig.insert, rig.set,
// rig.remove, rig.edit, rig.paint, rig.key) and taken back by the answer's `undo`.
import { defineOps } from "mlibs/define";

const of = { name: "of", type: "string", doc: "the rig's name, as an area of the view names it (`arm`)", optional: true };
const rig = { ...of, optional: false };
const bone = { name: "bone", type: "string", doc: "the bone, by its name" };
const node = { name: "node", type: "string", doc: "the constraint, as skeleton.designer.constraints gives it" };
const time = { name: "time", type: "number", doc: "the moment, in seconds; past the clip's end, taken round it" };
const clip = { name: "clip", type: "string", doc: "the clip, by its name (none: the one shown)", optional: true };
const brush = [
  { name: "radius", type: "number", optional: true },
  { name: "strength", type: "number", optional: true },
  { name: "erase", type: "boolean", optional: true },
];
const read = (name: string, summary: string) => ({ name, effect: "read" as const, summary, params: [of], result: "json", examples: [{ op: name, of: "arm" }] });

export default defineOps({
  product: "skeleton.designer",
  module: "skeleton.designer",
  namespace: "skeleton_designer",
  doc: "The skeleton designer over a rig: its bones as a tree (`bones`), its meshes (`meshes`) and the chosen one's weights as a brush meets them (`weights`), its constraints, its clips and the chosen one's tracks. `choose` says which bone, mesh and clip the view works on. A bone is added at another's tip, turned, removed; a bone's weight painted by a stroke; a bone made to reach a target, a constraint's mix and elbow changed, a constraint taken out; a clip added, a bone keyed at a moment and unkeyed. Each change is the rig's own request and answers the one that takes it back (`undo`).",
  operations: [
    read("skeleton.designer.bones", "A rig's bones as a tree, a row each: its name, depth, parent, length and turn (degrees)"),
    read("skeleton.designer.meshes", "A rig's mesh attachments, a row each: its address, skin, slot and name"),
    read("skeleton.designer.weights", "The chosen mesh at the bind pose as the brush draws it (y down): each vertex with what it has of the chosen bone, the triangles, the bones"),
    read("skeleton.designer.constraints", "A rig's constraints, a row each: what reaches, follows or lies along what, and how much of the way (`mix`)"),
    read("skeleton.designer.clips", "A rig's clips, a row each: its address, name and length"),
    read("skeleton.designer.tracks", "The chosen clip's tracks, a row each: whose, of what, and the times of its keys"),
    {
      name: "skeleton.designer.choose",
      effect: "reversible",
      summary: "What the view works on: a bone by its name, a mesh and a clip by their addresses, and whether the brush takes weight; what is not given stays",
      params: [
        { ...bone, optional: true },
        { name: "mesh", type: "string", optional: true },
        { name: "clip", type: "string", optional: true },
        { name: "erase", type: "boolean", optional: true },
      ],
      result: "json",
      undo: "the choice before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.choose", bone: "upper" }],
    },
    {
      name: "skeleton.designer.add",
      effect: "reversible",
      summary: "A bone added under `parent`, at its tip, `length` long (none: 20), named `name` (none: the parent's name and a number)",
      params: [rig, { name: "parent", type: "string" }, { name: "name", type: "string", optional: true }, { name: "length", type: "number", optional: true }],
      result: "json",
      undo: "rig.remove of the bone (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.add", of: "arm", parent: "lower", name: "finger", length: 12 }],
    },
    {
      name: "skeleton.designer.turn",
      effect: "reversible",
      summary: "A bone's setup turned by `degrees` (its `rotation` written)",
      params: [rig, bone, { name: "degrees", type: "number" }],
      result: "json",
      undo: "the turn before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.turn", of: "arm", bone: "upper", degrees: 15 }],
    },
    {
      name: "skeleton.designer.remove",
      effect: "reversible",
      summary: "A bone taken out by its kind's remove (refused while a slot or a bone still hangs on it)",
      params: [rig, bone],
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
        bone,
        { name: "at", type: "json", doc: "[x, y] in the world of the bind pose, or the places of a stroke, [[x, y], …]" },
        ...brush,
      ],
      result: "json",
      undo: "the vertices before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.paint", node: "arm/skins/default/3", bone: "upper", at: [76, 0], radius: 10, strength: 0.5 }],
    },
    {
      name: "skeleton.designer.brushed",
      effect: "reversible",
      summary: "A stroke drawn over the shown mesh, for the chosen bone: `stroke` in the picture's own coordinates (y down), one change",
      params: [rig, { name: "stroke", type: "json", doc: "[[x, y], …]" }, { name: "radius", type: "number" }, { name: "strength", type: "number" }, { name: "erase", type: "boolean", optional: true }],
      result: "json",
      undo: "the vertices before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.brushed", of: "arm", stroke: [[40, -10], [76, -10]], radius: 10, strength: 0.5 }],
    },
    {
      name: "skeleton.designer.reach",
      effect: "reversible",
      summary: "A bone made to reach a target by IK, with the one above it (`bones`: 1, alone); without a `target`, a bone added at its tip under the root, so nothing moves until that does; one change",
      params: [rig, bone, { name: "target", type: "string", doc: "the bone to reach (none: a new one at the tip)", optional: true }, { name: "bones", type: "integer", doc: "1 or 2 (none: 2, when the bone above has a length)", optional: true }],
      result: "json",
      undo: "the constraint and its target taken out (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.reach", of: "arm", bone: "lower" }],
    },
    {
      name: "skeleton.designer.mix",
      effect: "reversible",
      summary: "How much of the way a constraint goes, 0 to 1: every mix it has",
      params: [node, { name: "mix", type: "number" }],
      result: "json",
      undo: "the mixes before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.mix", node: "arm/ik/reach", mix: 0.5 }],
    },
    {
      name: "skeleton.designer.bend",
      effect: "reversible",
      summary: "An IK's elbow to its other side",
      params: [node],
      result: "json",
      undo: "the side before (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.bend", node: "arm/ik/reach" }],
    },
    {
      name: "skeleton.designer.release",
      effect: "reversible",
      summary: "A constraint taken out; its bones and its target stay",
      params: [node],
      result: "json",
      undo: "the constraint put back (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.release", node: "arm/ik/reach" }],
    },
    {
      name: "skeleton.designer.clip",
      effect: "reversible",
      summary: "A clip added, `duration` seconds long (none: 1)",
      params: [rig, { name: "name", type: "string", optional: true }, { name: "duration", type: "number", optional: true }],
      result: "json",
      undo: "the clip taken out (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.clip", of: "arm", name: "nod", duration: 2 }],
    },
    {
      name: "skeleton.designer.key",
      effect: "reversible",
      summary: "A bone's turn keyed at a moment of a clip (rig.key), `degrees` more than the clip has there (none: as it is)",
      params: [rig, bone, time, { name: "degrees", type: "number", optional: true }, clip],
      result: "json",
      undo: "the key before, or the key or the track taken out (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.key", of: "arm", bone: "root", time: 0.5, degrees: 15 }],
    },
    {
      name: "skeleton.designer.unkey",
      effect: "reversible",
      summary: "A bone's keys at a moment of a clip taken out, a track with its last key",
      params: [rig, bone, time, clip],
      result: "json",
      undo: "the keys put back (the answer's `undo`)",
      examples: [{ op: "skeleton.designer.unkey", of: "arm", bone: "target", time: 0.5 }],
    },
  ],
});
