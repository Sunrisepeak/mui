// The skeleton designer's code, over two kinds of skeleton. A rig in the plane is the `rig` subject's (hanim's
// two-dimensional rigs): `of` is its name. A character in space is a glTF file's figure in a document's world (hanim's
// `document`): `of` is its joints, `<doc>/world/<node>/joints`. Both are read with `tree`, `props` and the subject's own
// reading (`rig.weights`, `document.character`) and changed by its own requests: an insert, a remove, a property's
// write, `rig.paint` and `rig.key`, `document.key`. Each answer carries the request that takes the change back. It keeps what its
// view shows: the bone, the mesh and the clip chosen, the brush's way and the 3D handles' tool.
import { operation, request, state } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Property = { name: string; type: string; value: unknown; write?: Asked | string };
type Node_ = { address: string; kind: string; label: string; children: number };
type Pair = [number, number];
type Triple = [number, number, number];
type Quat = [number, number, number, number];

const nothing = { bone: "", mesh: "", clip: "", erase: false, tool: "rotate" };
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

// A character in space: its address is inside a document's world.
const solid = (address: string) => /^[^/]+\/world\/[^/]+(\/|$)/.test(address);
const figure = (of: string) => of.split("/").slice(0, 3).join("/");
const subject = (address: string) => (solid(address) ? "document" : "rig");

const nodes = (at: string, depth = 1) => (asked({ op: "tree", subject: subject(at), at, depth }).nodes as Node_[]) ?? [];
const props = (at: string) => (asked({ op: "props", subject: subject(at), at }).properties as Property[]) ?? [];
const value = (properties: Property[], name: string) => properties.find((one) => one.name === name)?.value;

// A change as the rig answered it: what was done, and the request that takes it back.
const undone = (answer: Asked) => ({ undo: answer.undo });
const milli = (value_: number) => Math.round(value_ * 1000) / 1000;
const word = (address: string) => address.replace(/[^A-Za-z0-9_-]/g, "_");
const joint_id = (name: string) => `joint-${word(name)}`;
// The turn that takes the way up to a direction of length 1.
function from_up([x, y, z]: Triple): Quat {
  if (y < -0.999999) return [1, 0, 0, 0];
  const long = Math.hypot(z, x, 1 + y);
  return [z / long, 0, -x / long, (1 + y) / long];
}

// The rig's bones with their setup: name, parent, length, turn.
function bones(of: string) {
  return nodes(`${of}/bones`).map((node) => {
    const properties = props(node.address);
    return { address: node.address, name: text(value(properties, "name")) || node.label, parent: text(value(properties, "parent")), length: number(value(properties, "length")), rotation: number(value(properties, "rotation")) };
  });
}

// A character at a moment, as its document has it.
type Joint = { name: string; parent: string; at: Triple; rotation: Quat; turned: Quat };
type Figure = { joints: Joint[]; clips: { name: string; duration: number }[]; looks: { name: string; left: number }[]; reaches: { name: string; apart: number }[] };
const character = (of: string, time = 0) => asked({ op: "document.character", node: figure(of), time }) as unknown as Figure;
const joint_of = (all: Joint[]) => all.find((one) => one.name === chosen.bone) ?? all[0];
const degrees = ([x, y, z, w]: Quat) => Math.round((2 * Math.atan2(Math.hypot(x, y, z), Math.abs(w)) * 1800) / Math.PI) / 10;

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

operation("skeleton.designer.bones", (asked_: { of?: string; time?: number }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  if (solid(of)) {
    const { joints } = character(of, number(asked_.time));
    const shown = joint_of(joints);
    const depth = (joint: Joint): number => (joint.parent ? 1 + depth(joints.find((one) => one.name === joint.parent)!) : 0);
    return {
      rows: joints.map((joint) => {
        const turned = degrees(joint.turned);
        return { key: joint.name, name: joint.name, parent: joint.parent, depth: depth(joint), chosen: joint === shown, label: `${joint.name}${turned > 0 ? ` · ${turned}°` : ""}` };
      }),
    };
  }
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
    label: `${bone.name} · ${bone.length} · ${bone.rotation}°`,
  }));
  return { rows };
});

// What the view works on: the bone chosen, the bones with others under them (the tree shown open), and whether the
// skeleton is a rig in the plane.
operation("skeleton.designer.working", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const all: { name: string; parent: string }[] = solid(of) ? character(of).joints : bones(of);
  const bone = solid(of) ? joint_of(all as Joint[]).name : bone_of(of);
  return { rows: [{ key: "working", bone, open: [...new Set(all.map((one) => one.parent).filter((parent) => parent !== ""))], flat: !solid(of) }] };
});

operation("skeleton.designer.meshes", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "" || solid(of)) return { rows: [] };
  const shown = mesh_of(of);
  return { rows: meshes(of).map((mesh) => ({ key: word(mesh.node), node: mesh.node, skin: mesh.skin, name: mesh.name, chosen: mesh.node === shown?.node, shown: `${mesh.skin} · ${mesh.slot} ▸ ${mesh.name}` })) };
});

// The chosen mesh at the bind pose, as the brush draws it: y down, each vertex with what it has of the chosen bone.
operation("skeleton.designer.weights", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  const mesh = of === "" || solid(of) ? undefined : mesh_of(of);
  if (!mesh) return { rows: [] };
  const bone = bone_of(of, mesh);
  const read = asked({ op: "rig.weights", node: mesh.node, bone }) as { vertices: [number, number, number][]; triangles: number[]; bones: { name: string; at: Pair; tip: Pair }[] };
  const down = ([x, y]: Pair): Pair => [x, y === 0 ? 0 : -y];
  // Seen: the mesh and every bone, with room at the left for what lies over it there.
  const across = [...read.vertices.map(([x]) => x), ...read.bones.flatMap((one) => [one.at[0], one.tip[0]])];
  const along = [...read.vertices.map(([, y]) => -y), ...read.bones.flatMap((one) => [-one.at[1], -one.tip[1]])];
  const left = Math.min(...across), top = Math.min(...along), wide = Math.max(Math.max(...across) - left, 1), high = Math.max(Math.max(...along) - top, 1);
  const view = { x: left - wide * 0.55, y: top - high * 0.3, width: wide * 1.7, height: high * 1.6 };
  return {
    rows: [
      {
        key: "mesh",
        node: mesh.node,
        bone,
        mesh: mesh.name,
        points: read.vertices.map(([x, y, weight]) => [...down([x, y]), weight]),
        triangles: read.triangles,
        lines: read.bones.filter((one) => one.at[0] !== one.tip[0] || one.at[1] !== one.tip[1]).map((one) => ({ from: down(one.at), to: down(one.tip), strong: one.name === bone })),
        view,
        erase: chosen.erase,
      },
    ],
  };
});

// A character as a viewport shows it: each joint a small box turned as it is, a rod from each to the next, and what
// else stands in its world; only the joints are taken by hand.
operation("skeleton.designer.figure", (asked_: { of?: string; time?: number }) => {
  const of = text(asked_.of);
  if (of === "" || !solid(of)) return { rows: [] };
  const time = number(asked_.time), node = figure(of);
  const { joints } = character(of, time);
  const shown = joint_of(joints);
  const far = Math.max(...joints.map((one) => Math.hypot(one.at[0] - joints[0].at[0], one.at[1] - joints[0].at[1], one.at[2] - joints[0].at[2])), 1e-3);
  const thick = far * 0.035;
  const objects: Asked[] = [];
  for (const joint of joints) {
    const own = joint === shown;
    objects.push({ id: joint_id(joint.name), name: joint.name, mesh: "box", position: joint.at, rotation: joint.rotation, scale: [thick, thick, thick].map((one) => one * (own ? 1.6 : 1)), colour: own ? [0.31, 0.27, 0.9] : [0.85, 0.55, 0.35] });
    const above = joints.find((one) => one.name === joint.parent);
    if (!above) continue;
    const way = [0, 1, 2].map((axis) => joint.at[axis] - above.at[axis]) as Triple, long = Math.hypot(...way);
    if (long < 1e-6) continue;
    objects.push({ id: `bone-${joint_id(joint.name)}`, mesh: "cylinder", position: [0, 1, 2].map((axis) => (joint.at[axis] + above.at[axis]) / 2), rotation: from_up(way.map((one) => one / long) as Triple), scale: [thick * 0.55, long, thick * 0.55], colour: [0.62, 0.65, 0.72], locked: true });
  }
  type Placed = { address: string; label: string; shape: string; position: number[]; rotation: number[]; size: number[]; colour: number[] | null };
  for (const one of (asked({ op: "space", subject: "document", of: node.split("/").slice(0, 2).join("/"), time, dimensions: 3 }).placements as Placed[]) ?? [])
    if (one.address !== node)
      objects.push({ id: `world-${word(one.address)}`, name: one.label, mesh: one.shape === "own" ? { named: `document:${one.address}@${time}` } : ["box", "sphere", "cylinder", "plane"].includes(one.shape) ? one.shape : "box", position: one.position, rotation: one.rotation, scale: one.size.map((size) => (size > 1e-9 ? size : 1)), ...(one.colour ? { colour: one.colour } : {}), locked: true });
  const middle = [0, 1, 2].map((axis) => (Math.min(...joints.map((one) => one.at[axis])) + Math.max(...joints.map((one) => one.at[axis]))) / 2);
  return { rows: [{ key: "figure", scene: { objects }, selected: `object.${joint_id(shown.name)}`, tool: chosen.tool, x: middle[0], y: middle[1], z: middle[2], distance: far * 2.6, other: chosen.tool === "rotate" ? "translate" : "rotate" }] };
});

operation("skeleton.designer.constraints", (asked_: { of?: string; time?: number }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const rows: Asked[] = [];
  if (solid(of)) {
    const state = character(of, number(asked_.time));
    for (const [section, key] of [["looks", "at"], ["reaches", "to"]] as const)
      for (const node of nodes(`${figure(of)}/${section}`)) {
        const properties = props(node.address), name = text(value(properties, "name")), goal = value(properties, key), mix = number(value(properties, "mix"), 1);
        const off = section === "looks" ? state.looks.find((one) => one.name === name)?.left : state.reaches.find((one) => one.name === name)?.apart;
        const left = off === undefined ? undefined : section === "looks" ? Math.round(off * 10) / 10 : Math.round(off * 1000);
        rows.push({ key: word(node.address), node: node.address, kind: node.kind, name, mix, bends: false, says: left === undefined ? section : `${section}_left`, held: text(value(properties, "joint")), toward: typeof goal === "string" ? goal : JSON.stringify(goal), left: left ?? 0 });
      }
    return { rows };
  }
  for (const section of ["ik", "transforms", "paths"] as const)
    for (const node of nodes(`${of}/${section}`)) {
      const properties = props(node.address);
      const held = ((value(properties, "bones") as string[]) ?? []).join(", ");
      const mixes = properties.filter((one) => one.name.startsWith("mix")).map((one) => number(one.value, 1));
      const mix = mixes.length > 0 ? Math.max(...mixes) : 1;
      const toward = text(value(properties, section === "paths" ? "bone" : "target"));
      const name = text(value(properties, "name"));
      rows.push({ key: word(node.address), node: node.address, kind: node.kind, name, mix, bends: section === "ik" && held.includes(","), says: section, held, toward });
    }
  return { rows };
});

operation("skeleton.designer.clips", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  if (solid(of)) return { rows: character(of).clips.map((clip) => ({ key: word(clip.name), node: clip.name, name: clip.name, duration: clip.duration, chosen: false, flat: false, shown: `${clip.name} · ${clip.duration} s` })) };
  const shown = clip_of(of);
  return {
    rows: nodes(`${of}/clips`).map((clip) => {
      const properties = props(clip.address), name = text(value(properties, "name"));
      return { key: word(clip.address), node: clip.address, name, duration: number(value(properties, "duration")), chosen: clip.address === shown?.address, flat: true, shown: `${name} · ${number(value(properties, "duration"))} s` };
    }),
  };
});

// The chosen clip's tracks: whose, of what, and when each is keyed.
operation("skeleton.designer.tracks", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of !== "" && solid(of))
    return {
      rows: ["plays", "turns"].flatMap((section) =>
        nodes(`${figure(of)}/${section}`).map((node) => {
          const keys = value(props(node.address), "keys") as { time: number }[] | undefined;
          const times = section === "plays" ? [number(value(props(node.address), "start"))] : (keys ?? []).map((key) => key.time);
          return { key: word(node.address), node: node.address, name: node.label.split(" · ")[0], count: section === "plays" ? -1 : times.length, times: times.join(", ") };
        }),
      ),
    };
  const clip = of === "" ? undefined : clip_of(of);
  if (!clip) return { rows: [] };
  return {
    rows: nodes(clip.address).map((track) => {
      const times = props(track.address).flatMap((one) => (Array.isArray(one.value) ? (one.value as { time?: number }[]).map((key) => key.time).filter((time) => typeof time === "number") : []));
      return { key: word(track.address), node: track.address, name: track.label.split(" · ")[0], count: times.length, times: times.join(", ") };
    }),
  };
});

operation("skeleton.designer.choose", (asked_: { of?: string; bone?: string; mesh?: string; clip?: string; erase?: boolean; tool?: string }) => {
  if (asked_.tool !== undefined && asked_.tool !== "rotate" && asked_.tool !== "translate") throw new Error("`tool` is what the handles do: `rotate` turns a joint, `translate` places it");
  const before = { ...chosen };
  for (const what of ["bone", "mesh", "clip", "tool"] as const) if (asked_[what] !== undefined) chosen[what] = text(asked_[what]);
  if (typeof asked_.erase === "boolean") chosen.erase = asked_.erase;
  // A rig's bone is a node of its own: chosen there too, so that its properties show and others see it.
  const of = text(asked_.of);
  if (of !== "" && chosen.bone !== "" && asked_.bone !== undefined && !solid(of)) asked({ op: "select", subject: "rig", at: [`${of}/bones/${chosen.bone}`] });
  return { ...chosen, changed: [{ at: "chosen", property: "view", value: { ...chosen } }], undo: { op: "skeleton.designer.choose", ...before } };
});

// A joint of a character is its file's: its place in the skeleton is not written here.
function flat(of: string, what: string) {
  if (solid(of)) throw new Error(`${what} is a rig's in the plane: a character's joints are its glTF file's (\`skeleton.designer.key\` turns one, \`reach\` and \`look\` bring it to a place)`);
}

// The joint a click in the viewport chose (the background, a rod: none; the choice stays).
operation("skeleton.designer.pick", (asked_: { of: string; item: string }) => {
  const before = { ...chosen }, id = text(asked_.item).replace(/^object\./, "");
  const joint = character(text(asked_.of)).joints.find((one) => joint_id(one.name) === id);
  if (joint) chosen.bone = joint.name;
  return { ...chosen, changed: joint ? [{ at: "chosen", property: "view", value: { ...chosen } }] : [], undo: { op: "skeleton.designer.choose", ...before } };
});

operation("skeleton.designer.add", (asked_: { of: string; parent: string; name?: string; length?: number }) => {
  const of = text(asked_.of), parent = text(asked_.parent);
  flat(of, "a bone added");
  const all = bones(of);
  const above = all.find((one) => one.name === parent);
  if (!above) throw new Error(`\`${of}\` has no bone \`${parent}\``);
  let name = text(asked_.name);
  for (let count = 2; name === "" || all.some((one) => one.name === name); ++count) name = `${parent}-${count}`;
  const answer = asked({ op: "rig.insert", node: `${of}/bones`, value: { name, parent, length: asked_.length ?? 20, x: above.length } });
  return { added: name, changed: [{ at: `${of}/bones/${name}`, property: "insert", value: name }], ...undone(answer) };
});

operation("skeleton.designer.turn", (asked_: { of: string; bone: string; degrees: number }) => {
  flat(text(asked_.of), "a setup turned");
  const at = `${text(asked_.of)}/bones/${text(asked_.bone)}`;
  const rotation = props(at).find((one) => one.name === "rotation");
  if (!rotation?.write) throw new Error(`\`${at}\`'s turn is not written here`);
  const after = milli(number(rotation.value) + number(asked_.degrees));
  return { rotation: after, changed: [{ at, property: "rotation", value: after }], ...undone(asked(filled(rotation.write, after))) };
});

operation("skeleton.designer.remove", (asked_: { of: string; bone: string }) => {
  flat(text(asked_.of), "a bone taken out");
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

// A name not taken yet.
const free = (base: string, taken: string[]) => {
  let name = base;
  for (let count = 2; taken.includes(name); ++count) name = `${base}-${count}`;
  return name;
};
// A character's joint given something to look at or to reach for: a node of its world, or the place given (none: where
// the joint is now, so that nothing moves until the place does).
function held(of: string, section: "looks" | "reaches", asked_: { bone: string; target?: string; place?: Triple; bones?: number; time?: number }) {
  const node = figure(of), joint = character(of, number(asked_.time)).joints.find((one) => one.name === asked_.bone);
  if (!joint) throw new Error(`the skeleton has no joint \`${asked_.bone}\`: \`skeleton.designer.bones\` names them`);
  const taken = ["looks", "reaches"].flatMap((one) => nodes(`${node}/${one}`).map((each) => each.address.split("/").pop() ?? ""));
  const name = free(`${asked_.bone}-${section === "looks" ? "look" : "reach"}`, taken);
  const goal = text(asked_.target) || (asked_.place ?? (section === "reaches" ? joint.at : [joint.at[0], joint.at[1], joint.at[2] + 2]));
  const answer = asked({ op: "document.insert", node: `${node}/${section}`, value: { name, joint: joint.name, ...(asked_.bones !== undefined ? { joints: asked_.bones } : {}), [section === "looks" ? "at" : "to"]: goal } });
  return { added: name, target: goal, changed: [{ at: `${node}/${section}/${name}`, property: "insert", value: name }], ...undone(answer) };
}

operation("skeleton.designer.look", (asked_: { of: string; bone: string; target?: string; place?: Triple; bones?: number; time?: number }) => {
  if (!solid(text(asked_.of))) throw new Error("in the plane a bone that looks at a target is one that reaches for it alone: `skeleton.designer.reach` with `bones` 1");
  return held(text(asked_.of), "looks", asked_);
});

operation("skeleton.designer.reach", (asked_: { of: string; bone: string; target?: string; place?: Triple; bones?: number; time?: number }) => {
  const of = text(asked_.of), last = text(asked_.bone);
  if (solid(of)) return held(of, "reaches", asked_);
  const all = bones(of);
  const bone = all.find((one) => one.name === last);
  if (!bone) throw new Error(`\`${of}\` has no bone \`${last}\``);
  // Two bones when the one above has a length of its own, unless one is asked for.
  const above = all.find((one) => one.name === bone.parent);
  const two = (asked_.bones ?? 2) === 2 && above !== undefined && above.length > 0;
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
  const by = subject(node);
  const answer = asked({ op: `${by}.edit`, edits: mixes.map((one) => ({ op: `${by}.set`, node, property: one.name, value: mix })) });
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
  if (!/^[^/]+\/(ik|transforms|paths|clips\/[^/]+\/[a-z]+|world\/[^/]+\/(plays|turns|looks|reaches))\/[^/]+$/.test(node))
    throw new Error(`\`${node}\` is neither a constraint nor a track: \`skeleton.designer.constraints\` and \`skeleton.designer.tracks\` give their nodes`);
  return { released: node, changed: [{ at: node, property: "remove", value: null }], ...undone(asked({ op: `${subject(node)}.remove`, node })) };
});

// ── Clips ──

// A clip of the character's file played from a moment on.
operation("skeleton.designer.play", (asked_: { of: string; clip: string; time?: number; fade?: number }) => {
  const of = text(asked_.of), start = milli(number(asked_.time));
  if (!solid(of)) throw new Error("a rig in the plane plays the clip its area shows: `skeleton.designer.choose` it; a character in a document plays clips one after another");
  const at = `${figure(of)}/plays`, starts = nodes(at).map((one) => number(value(props(one.address), "start")));
  const index = starts.filter((one) => one <= start).length;
  const answer = asked({ op: "document.insert", node: at, index, value: { clip: asked_.clip, start, ...(asked_.fade !== undefined ? { fade: asked_.fade } : {}) } });
  return { plays: asked_.clip, start, changed: [{ at: `${at}/${index}`, property: "insert", value: asked_.clip }], ...undone(answer) };
});

operation("skeleton.designer.clip", (asked_: { of: string; name?: string; duration?: number }) => {
  flat(text(asked_.of), "a clip made");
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

// A joint of the viewport's as a hand left it: turned, it is keyed so at the moment; put elsewhere, it reaches for there.
operation("skeleton.designer.posed", (asked_: { of: string; item: string; scene: { objects?: Asked[] }; time?: number }) => {
  const of = text(asked_.of), time = milli(number(asked_.time)), id = text(asked_.item).replace(/^object\./, "");
  const object = (asked_.scene?.objects ?? []).find((one) => one.id === id);
  const joint = character(of, time).joints.find((one) => joint_id(one.name) === id);
  if (!object || !joint) throw new Error(`\`${id}\` is no joint of the figure shown: name the object the viewport's \`edited\` names`);
  const rotation = object.rotation as Quat, place = object.position as Triple;
  if (Math.abs(joint.rotation.reduce((sum, one, axis) => sum + one * rotation[axis], 0)) < 1 - 1e-7) {
    const answer = asked({ op: "document.key", node: figure(of), joint: joint.name, time, world: rotation });
    return { keyed: joint.name, time, changed: [{ at: figure(of), property: `${joint.name} turn`, value: rotation }], ...undone(answer) };
  }
  if (Math.hypot(...place.map((one, axis) => one - joint.at[axis])) < 1e-5) return { posed: joint.name, changed: [], undo: null };
  // The reach it has for a place is moved; else it gets one.
  const to = place.map(milli) as Triple;
  const own = nodes(`${figure(of)}/reaches`).find((one) => { const properties = props(one.address); return value(properties, "joint") === joint.name && Array.isArray(value(properties, "to")); });
  if (!own) return held(of, "reaches", { bone: joint.name, place: to, time });
  return { placed: joint.name, changed: [{ at: own.address, property: "to", value: to }], ...undone(asked({ op: "document.set", node: own.address, property: "to", value: to })) };
});

operation("skeleton.designer.key", (asked_: { of: string; bone: string; time: number; degrees?: number; axis?: Triple; clip?: string }) => {
  if (solid(text(asked_.of))) {
    const time = milli(number(asked_.time)), node = figure(text(asked_.of));
    const answer = asked({ op: "document.key", node, joint: asked_.bone, time, ...(asked_.degrees !== undefined ? { by: { axis: asked_.axis ?? [0, 1, 0], degrees: asked_.degrees } } : {}) });
    return { keyed: asked_.bone, time, changed: [{ at: node, property: `${asked_.bone} turn`, value: answer.value }], ...undone(answer) };
  }
  const at = moment_of(text(asked_.of), asked_.clip, number(asked_.time));
  const answer = asked({ op: "rig.key", node: at.address, bone: asked_.bone, time: at.time, ...(asked_.degrees !== undefined ? { by: asked_.degrees } : {}) });
  return { keyed: asked_.bone, time: at.time, changed: [{ at: at.address, property: `${asked_.bone} rotate`, value: answer.value }], ...undone(answer) };
});

operation("skeleton.designer.unkey", (asked_: { of: string; bone: string; time: number; clip?: string }) => {
  if (solid(text(asked_.of))) {
    const time = milli(number(asked_.time)), node = `${figure(text(asked_.of))}/turns/${asked_.bone}`;
    const keys = nodes(`${figure(text(asked_.of))}/turns`).some((one) => one.address === node) ? (value(props(node), "keys") as { time: number }[]) : [];
    const left = keys.filter((key) => Math.abs(key.time - time) >= 5e-4);
    if (left.length === keys.length) throw new Error(`\`${asked_.bone}\` has no key at ${time} s: \`skeleton.designer.tracks\` says when each is keyed`);
    const answer = asked(left.length === 0 ? { op: "document.remove", node } : { op: "document.set", node, property: "keys", value: left });
    return { unkeyed: asked_.bone, time, changed: [{ at: node, property: "keys", value: left }], ...undone(answer) };
  }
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
