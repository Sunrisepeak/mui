// The skeleton designer's code: a rig is the `rig` subject's (hanim's two-dimensional rigs, meng.agent.design@1). The
// designer reads its bones, attachments, constraints and clips with `tree`, `props`, `time` and `rig.weights`, and
// changes them by the subject's own requests: `rig.insert`, `rig.remove`, a property's write, `rig.paint` for weights
// and `rig.key` for a clip's keys. Each answer carries the request that takes the change back. It keeps what its view
// shows: the bone, the mesh and the clip chosen, and the brush's way.
import { operation, request, state } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Property = { name: string; type: string; value: unknown; write?: Asked | string };
type Node_ = { address: string; kind: string; label: string; children: number };
type Pair = [number, number];

const nothing = { bone: "", mesh: "", clip: "", erase: false };
let chosen = { ...nothing };
state(() => ({ ...chosen }), (kept: Partial<typeof nothing>) => {
  chosen = { ...nothing, ...kept };
});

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

// A change as the rig answered it: what was done, and the request that takes it back.
const undone = (answer: Asked) => ({ undo: answer.undo });
const milli = (value_: number) => Math.round(value_ * 1000) / 1000;
const word = (address: string) => address.replace(/[^A-Za-z0-9_-]/g, "_");

// The rig's bones with their setup: name, parent, length, turn.
function bones(of: string) {
  return nodes(`${of}/bones`).map((node) => {
    const properties = props(node.address);
    return { address: node.address, name: text(value(properties, "name")) || node.label, parent: text(value(properties, "parent")), length: number(value(properties, "length")), rotation: number(value(properties, "rotation")) };
  });
}

function meshes(of: string) {
  const out: { node: string; skin: string; name: string; slot: string }[] = [];
  for (const skin of nodes(`${of}/skins`))
    for (const attachment of nodes(skin.address)) {
      const properties = props(attachment.address);
      if (properties.some((one) => one.name.startsWith("mesh/"))) out.push({ node: attachment.address, skin: skin.label, name: text(value(properties, "name")), slot: text(value(properties, "slot")) });
    }
  return out;
}

// What the view works on: the chosen mesh, bone and clip, or the rig's first mesh, the bone that mesh hangs on, and
// the rig's first clip.
const mesh_of = (of: string) => {
  const all = meshes(of);
  return all.find((one) => one.node === chosen.mesh) ?? all[0];
};
function bone_of(of: string, mesh = mesh_of(of)): string {
  const all = nodes(`${of}/bones`).map((one) => one.address.split("/").pop() ?? "");
  if (all.includes(chosen.bone)) return chosen.bone;
  const hung = mesh ? text(value(props(`${of}/slots/${mesh.slot}`), "bone")) : "";
  return hung || all[0] || "";
}
function clip_of(of: string): { address: string; name: string } | undefined {
  const all = nodes(`${of}/clips`);
  const one = all.find((clip) => clip.address === chosen.clip) ?? all[0];
  return one && { address: one.address, name: one.address.split("/").pop() ?? "" };
}

operation("skeleton.designer.bones", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const all = bones(of), shown = bone_of(of);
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
    chosen: bone.name === shown,
    shown: `${"· ".repeat(depth(bone.name))}${bone.name} · ${bone.length} long · ${bone.rotation}°`,
  }));
  return { rows };
});

operation("skeleton.designer.meshes", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const shown = mesh_of(of);
  return { rows: meshes(of).map((mesh) => ({ key: word(mesh.node), node: mesh.node, skin: mesh.skin, name: mesh.name, chosen: mesh.node === shown?.node, shown: `${mesh.skin} · ${mesh.slot} ▸ ${mesh.name}` })) };
});

// The chosen mesh at the bind pose, as the brush draws it: y down, each vertex with what it has of the chosen bone.
operation("skeleton.designer.weights", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  const mesh = of === "" ? undefined : mesh_of(of);
  if (!mesh) return { rows: [] };
  const bone = bone_of(of, mesh);
  const read = asked({ op: "rig.weights", node: mesh.node, bone }) as { vertices: [number, number, number][]; triangles: number[]; bones: { name: string; at: Pair; tip: Pair }[] };
  const down = ([x, y]: Pair): Pair => [x, y === 0 ? 0 : -y];
  return {
    rows: [
      {
        key: "mesh",
        node: mesh.node,
        bone,
        title: `What ${mesh.name} has of ${bone}, at the bind pose`,
        points: read.vertices.map(([x, y, weight]) => [...down([x, y]), weight]),
        triangles: read.triangles,
        lines: read.bones.filter((one) => one.at[0] !== one.tip[0] || one.at[1] !== one.tip[1]).map((one) => ({ from: down(one.at), to: down(one.tip), strong: one.name === bone })),
        erase: chosen.erase,
        way: chosen.erase ? "Takes weight" : "Adds weight",
      },
    ],
  };
});

operation("skeleton.designer.constraints", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const rows: Asked[] = [];
  for (const [section, says] of [["ik", "reaches"], ["transforms", "follows"], ["paths", "lies along"]] as const)
    for (const node of nodes(`${of}/${section}`)) {
      const properties = props(node.address);
      const held = ((value(properties, "bones") as string[]) ?? []).join(", ");
      const mixes = properties.filter((one) => one.name.startsWith("mix")).map((one) => number(one.value, 1));
      const mix = mixes.length > 0 ? Math.max(...mixes) : 1;
      const toward = section === "paths" ? `a path on ${text(value(properties, "bone"))}` : text(value(properties, "target"));
      const name = text(value(properties, "name"));
      rows.push({ key: word(node.address), node: node.address, kind: node.kind, name, mix, bends: section === "ik" && held.includes(","), shown: `${name}: ${held} ${says} ${toward} · mix ${mix}` });
    }
  return { rows };
});

operation("skeleton.designer.clips", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const shown = clip_of(of);
  return {
    rows: nodes(`${of}/clips`).map((clip) => {
      const properties = props(clip.address), name = text(value(properties, "name"));
      return { key: word(clip.address), node: clip.address, name, duration: number(value(properties, "duration")), chosen: clip.address === shown?.address, shown: `${name} · ${number(value(properties, "duration"))} s` };
    }),
  };
});

// The chosen clip's tracks: whose, of what, and when each is keyed.
operation("skeleton.designer.tracks", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  const clip = of === "" ? undefined : clip_of(of);
  if (!clip) return { rows: [] };
  return {
    rows: nodes(clip.address).map((track) => {
      const times = props(track.address).flatMap((one) => (Array.isArray(one.value) ? (one.value as { time?: number }[]).map((key) => key.time).filter((time) => typeof time === "number") : []));
      return { key: word(track.address), node: track.address, name: track.label, times, shown: `${track.label} · ${times.length} ${times.length === 1 ? "key" : "keys"}: ${times.join(", ")} s` };
    }),
  };
});

operation("skeleton.designer.choose", (asked_: { bone?: string; mesh?: string; clip?: string; erase?: boolean }) => {
  const before = { ...chosen };
  for (const what of ["bone", "mesh", "clip"] as const) if (asked_[what] !== undefined) chosen[what] = text(asked_[what]);
  if (typeof asked_.erase === "boolean") chosen.erase = asked_.erase;
  return { ...chosen, changed: [{ at: "chosen", property: "view", value: { ...chosen } }], undo: { op: "skeleton.designer.choose", ...before } };
});

operation("skeleton.designer.add", (asked_: { of: string; parent: string; name?: string; length?: number }) => {
  const of = text(asked_.of), parent = text(asked_.parent);
  const all = bones(of);
  const above = all.find((one) => one.name === parent);
  if (!above) throw new Error(`\`${of}\` has no bone \`${parent}\``);
  let name = text(asked_.name);
  for (let count = 2; name === "" || all.some((one) => one.name === name); ++count) name = `${parent}-${count}`;
  const answer = asked({ op: "rig.insert", node: `${of}/bones`, value: { name, parent, length: asked_.length ?? 20, x: above.length } });
  return { added: name, changed: [{ at: `${of}/bones/${name}`, property: "insert", value: name }], ...undone(answer) };
});

operation("skeleton.designer.turn", (asked_: { of: string; bone: string; degrees: number }) => {
  const at = `${text(asked_.of)}/bones/${text(asked_.bone)}`;
  const rotation = props(at).find((one) => one.name === "rotation");
  if (!rotation?.write) throw new Error(`\`${at}\`'s turn is not written here`);
  const after = milli(number(rotation.value) + number(asked_.degrees));
  return { rotation: after, changed: [{ at, property: "rotation", value: after }], ...undone(asked(filled(rotation.write, after))) };
});

operation("skeleton.designer.remove", (asked_: { of: string; bone: string }) => {
  const at = `${text(asked_.of)}/bones/${text(asked_.bone)}`;
  return { removed: asked_.bone, changed: [{ at, property: "remove", value: null }], ...undone(asked({ op: "rig.remove", node: at })) };
});

const painted = (node: string, bone: string, at: unknown, brush: { radius?: number; strength?: number; erase?: boolean }) => {
  const answer = asked({ op: "rig.paint", node, bone, at, ...(brush.radius !== undefined ? { radius: brush.radius } : {}), ...(brush.strength !== undefined ? { strength: brush.strength } : {}), ...(brush.erase ? { erase: true } : {}) });
  return { painted: node, changed: [{ at: node, property: "mesh/vertices", value: answer.value }], ...undone(answer) };
};
operation("skeleton.designer.paint", (asked_: { node: string; bone: string; at: unknown; radius?: number; strength?: number; erase?: boolean }) => painted(asked_.node, asked_.bone, asked_.at, asked_));

// A stroke drawn over the picture (y down) on the mesh and the bone it shows.
operation("skeleton.designer.brushed", (asked_: { of: string; stroke: Pair[]; radius: number; strength: number; erase?: boolean }) => {
  const mesh = mesh_of(text(asked_.of));
  if (!mesh) throw new Error(`\`${asked_.of}\` has no mesh to paint: a skin's attachment with weighted vertices`);
  return painted(mesh.node, bone_of(text(asked_.of), mesh), asked_.stroke.map(([x, y]) => [x, y === 0 ? 0 : -y]), asked_);
});

// ── Constraints ──

operation("skeleton.designer.reach", (asked_: { of: string; bone: string; target?: string; bones?: number }) => {
  const of = text(asked_.of), last = text(asked_.bone);
  const all = bones(of);
  const bone = all.find((one) => one.name === last);
  if (!bone) throw new Error(`\`${of}\` has no bone \`${last}\``);
  // Two bones when the one above has a length of its own, unless one is asked for.
  const above = all.find((one) => one.name === bone.parent);
  const two = (asked_.bones ?? 2) === 2 && above !== undefined && above.length > 0;
  const free = (base: string, taken: string[]) => {
    let name = base;
    for (let count = 2; taken.includes(name); ++count) name = `${base}-${count}`;
    return name;
  };
  const edits: Asked[] = [];
  let target = text(asked_.target);
  if (target === "") {
    // A target of its own at the bone's tip in the pose as it is, so nothing moves until the target does.
    const read = asked({ op: "rig.at", file: `${of}.rig.xdef.json` }) as { bones: { name: string; at: Pair; tip: Pair; turn: number; scale: Pair }[] };
    const root = read.bones.find((one) => all.find((each) => each.name === one.name)?.parent === "");
    const tip = read.bones.find((one) => one.name === last);
    if (!root || !tip) throw new Error("the rig's pose has no such bone");
    const turn = (-root.turn * Math.PI) / 180, dx = tip.tip[0] - root.at[0], dy = tip.tip[1] - root.at[1];
    target = free(`${last}-target`, all.map((one) => one.name));
    edits.push({ op: "rig.insert", node: `${of}/bones`, value: { name: target, parent: root.name, x: milli((dx * Math.cos(turn) - dy * Math.sin(turn)) / root.scale[0]), y: milli((dx * Math.sin(turn) + dy * Math.cos(turn)) / root.scale[1]) } });
  }
  const name = free(`${last}-reach`, nodes(`${of}/ik`).map((one) => one.address.split("/").pop() ?? ""));
  edits.push({ op: "rig.insert", node: `${of}/ik`, value: { name, bones: two ? [bone.parent, last] : [last], target } });
  const answer = asked({ op: "rig.edit", edits });
  return { added: name, target, changed: [{ at: `${of}/ik/${name}`, property: "insert", value: name }], ...undone(answer) };
});

operation("skeleton.designer.mix", (asked_: { node: string; mix: number }) => {
  const node = text(asked_.node), mix = number(asked_.mix, NaN);
  if (!(mix >= 0 && mix <= 1)) throw new Error("`mix` is how much of the way a constraint goes, 0 to 1");
  const mixes = props(node).filter((one) => one.name.startsWith("mix"));
  if (mixes.length === 0) throw new Error(`\`${node}\` is no constraint`);
  const answer = asked({ op: "rig.edit", edits: mixes.map((one) => ({ op: "rig.set", node, property: one.name, value: mix })) });
  return { mix, changed: [{ at: node, property: "mix", value: mix }], ...undone(answer) };
});

operation("skeleton.designer.bend", (asked_: { node: string }) => {
  const node = text(asked_.node), bend = props(node).find((one) => one.name === "bend");
  if (!bend) throw new Error(`\`${node}\` is no IK constraint: only an elbow bends to a side`);
  const after = number(bend.value, 1) < 0 ? 1 : -1;
  return { bend: after, changed: [{ at: node, property: "bend", value: after }], ...undone(asked({ op: "rig.set", node, property: "bend", value: after })) };
});

operation("skeleton.designer.release", (asked_: { node: string }) => {
  const node = text(asked_.node);
  if (!/^[^/]+\/(ik|transforms|paths)\/[^/]+$/.test(node)) throw new Error(`\`${node}\` is no constraint: \`skeleton.designer.constraints\` gives their nodes`);
  return { released: node, changed: [{ at: node, property: "remove", value: null }], ...undone(asked({ op: "rig.remove", node })) };
});

// ── Clips ──

operation("skeleton.designer.clip", (asked_: { of: string; name?: string; duration?: number }) => {
  const of = text(asked_.of), taken = nodes(`${of}/clips`).map((one) => one.address.split("/").pop());
  let name = text(asked_.name);
  for (let count = 1; name === "" || taken.includes(name); ++count) name = `clip-${count}`;
  const answer = asked({ op: "rig.insert", node: `${of}/clips`, value: { name, duration: asked_.duration ?? 1 } });
  return { added: name, changed: [{ at: `${of}/clips/${name}`, property: "insert", value: name }], ...undone(answer) };
});

// The clip and the moment in it a key goes to: the area's own time taken round the clip.
function moment_of(of: string, clip: string | undefined, time: number) {
  const address = text(clip) !== "" ? `${of}/clips/${clip}` : clip_of(of)?.address;
  if (address === undefined) throw new Error(`\`${of}\` has no clip to key: \`skeleton.designer.clip\` makes one`);
  const duration = number(value(props(address), "duration"));
  return { address, time: milli(time <= duration || duration <= 0 ? time : time % duration) };
}

operation("skeleton.designer.key", (asked_: { of: string; bone: string; time: number; degrees?: number; clip?: string }) => {
  const at = moment_of(text(asked_.of), asked_.clip, number(asked_.time));
  const answer = asked({ op: "rig.key", node: at.address, bone: asked_.bone, time: at.time, ...(asked_.degrees !== undefined ? { by: asked_.degrees } : {}) });
  return { keyed: asked_.bone, time: at.time, changed: [{ at: at.address, property: `${asked_.bone} rotate`, value: answer.value }], ...undone(answer) };
});

operation("skeleton.designer.unkey", (asked_: { of: string; bone: string; time: number; clip?: string }) => {
  const at = moment_of(text(asked_.of), asked_.clip, number(asked_.time));
  // Every channel of the bone keyed at this moment: its key out, its track with the last one.
  const edits: Asked[] = [];
  for (const track of nodes(at.address).filter((one) => one.address.includes("/bones/")).reverse()) {
    const properties = props(track.address), keys = properties.find((one) => one.name === "keys");
    if (value(properties, "bone") !== asked_.bone || !Array.isArray(keys?.value)) continue;
    const held = keys.value as { time: number }[];
    const left = held.filter((key) => Math.abs(key.time - at.time) >= 5e-4);
    if (left.length === held.length) continue;
    edits.push(left.length === 0 ? { op: "rig.remove", node: track.address } : { op: "rig.set", node: track.address, property: "keys", value: left });
  }
  if (edits.length === 0) throw new Error(`\`${asked_.bone}\` has no key at ${at.time} s in \`${at.address}\`: \`skeleton.designer.tracks\` says when each is keyed`);
  return { unkeyed: asked_.bone, time: at.time, changed: [{ at: at.address, property: `${asked_.bone} keys`, value: null }], ...undone(asked({ op: "rig.edit", edits })) };
});
