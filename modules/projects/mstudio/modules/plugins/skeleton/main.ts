// The skeleton designer's code: a rig is the `rig` subject's (hanim's two-dimensional rigs, meng.agent.design@1). The
// designer reads its bones and attachments with `tree` and `props`, and changes them by the subject's own requests:
// `rig.insert` of a bone, `rig.set` of a property's write, the bone kind's remove, and `rig.paint` for weights. Each
// answer's `undo` is the requests that take the change back. It keeps no state.
import { operation, request } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Property = { name: string; type: string; value: unknown; write?: Asked | string };
type Node_ = { address: string; kind: string; label: string; children: number };

const text = (value: unknown) => (typeof value === "string" ? value : "");
const number = (value: unknown, fallback = 0) => (typeof value === "number" ? value : fallback);

function asked(request_: Asked): Record<string, unknown> {
  const answered = request(request_);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(request_.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}

function filled(template: Asked | string, value: unknown): Asked {
  const parsed: unknown = typeof template === "string" ? JSON.parse(template) : template;
  const walk = (one: unknown): unknown => {
    if (Array.isArray(one)) return one.map(walk);
    if (one && typeof one === "object") {
      const keys = Object.keys(one as object);
      if (keys.length === 1 && keys[0] === "$value") return value;
      const out: Record<string, unknown> = {};
      for (const key of keys) out[key] = walk((one as Record<string, unknown>)[key]);
      return out;
    }
    return one;
  };
  return walk(parsed) as Asked;
}

const nodes = (at: string, depth = 1) => (asked({ op: "tree", subject: "rig", at, depth }).nodes as Node_[]) ?? [];
const props = (at: string) => (asked({ op: "props", subject: "rig", at }).properties as Property[]) ?? [];
const value = (properties: Property[], name: string) => properties.find((one) => one.name === name)?.value;

// The rig's bones with their setup: name, parent, length, turn.
function bones(of: string) {
  return nodes(`${of}/bones`).map((node) => {
    const properties = props(node.address);
    return { address: node.address, name: text(value(properties, "name")) || node.label, parent: text(value(properties, "parent")), length: number(value(properties, "length")), rotation: number(value(properties, "rotation")) };
  });
}

operation("skeleton.designer.bones", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const all = bones(of);
  const depth = (name: string): number => {
    const bone = all.find((one) => one.name === name);
    return bone && bone.parent ? 1 + depth(bone.parent) : 0;
  };
  const rows = all.map((bone) => ({
    key: bone.name,
    name: bone.name,
    parent: bone.parent,
    depth: depth(bone.name),
    length: bone.length,
    rotation: bone.rotation,
    shown: `${"· ".repeat(depth(bone.name))}${bone.name} · ${bone.length} long · ${bone.rotation}°`,
  }));
  return { rows };
});

operation("skeleton.designer.meshes", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const rows: Asked[] = [];
  for (const skin of nodes(`${of}/skins`))
    for (const attachment of nodes(skin.address)) {
      const properties = props(attachment.address);
      if (!properties.some((one) => one.name.startsWith("mesh/"))) continue;
      rows.push({ key: attachment.address.replace(/[^A-Za-z0-9_-]/g, "_"), node: attachment.address, skin: skin.label, name: attachment.label, shown: `${skin.label} · ${attachment.label}` });
    }
  return { rows };
});

operation("skeleton.designer.add", (asked_: { of: string; parent: string; name?: string; length?: number }) => {
  const of = text(asked_.of), parent = text(asked_.parent);
  const all = bones(of);
  const above = all.find((one) => one.name === parent);
  if (!above) throw new Error(`\`${of}\` has no bone \`${parent}\``);
  let name = text(asked_.name);
  for (let count = 2; name === "" || all.some((one) => one.name === name); ++count) name = `${parent}-${count}`;
  const answer = asked({ op: "rig.insert", node: `${of}/bones`, value: { name, parent, length: asked_.length ?? 20, x: above.length } });
  return { added: name, changed: [{ at: `${of}/bones/${name}`, property: "insert", value: name }], undo: { op: "rig.remove", file: answer.file, pointer: answer.pointer } };
});

operation("skeleton.designer.turn", (asked_: { of: string; bone: string; degrees: number }) => {
  const at = `${text(asked_.of)}/bones/${text(asked_.bone)}`;
  const rotation = props(at).find((one) => one.name === "rotation");
  if (!rotation?.write) throw new Error(`\`${at}\`'s turn is not written here`);
  const before = number(rotation.value);
  const after = Math.round((before + number(asked_.degrees)) * 1000) / 1000;
  asked(filled(rotation.write, after));
  return { rotation: after, changed: [{ at, property: "rotation", value: after }], undo: filled(rotation.write, rotation.value ?? null) };
});

operation("skeleton.designer.remove", (asked_: { of: string; bone: string }) => {
  const answer = asked({ op: "rig.remove", node: `${text(asked_.of)}/bones/${text(asked_.bone)}` });
  const pointer = text(answer.pointer);
  return {
    removed: asked_.bone,
    changed: [{ at: `${text(asked_.of)}/bones/${text(asked_.bone)}`, property: "remove", value: null }],
    undo: { op: "rig.insert", file: answer.file, pointer: pointer.replace(/\/\d+$/, ""), index: Number(pointer.split("/").pop()), value: answer.before ?? null },
  };
});

operation("skeleton.designer.paint", (asked_: { node: string; bone: string; at: unknown; radius?: number; strength?: number; erase?: boolean }) => {
  const answer = asked({ op: "rig.paint", node: asked_.node, bone: asked_.bone, at: asked_.at, ...(asked_.radius !== undefined ? { radius: asked_.radius } : {}), ...(asked_.strength !== undefined ? { strength: asked_.strength } : {}), ...(asked_.erase ? { erase: true } : {}) });
  return { painted: asked_.node, changed: [{ at: asked_.node, property: "mesh/vertices", value: answer.value }], undo: { op: "rig.set", file: answer.file, pointer: answer.pointer, value: answer.before ?? null } };
});
