// The 3D designer's code: a world is what a designed subject places in three dimensions (meng.agent.design@1's facet
// `world`, asked as `space` with `dimensions: 3`) — hanim's documents, meng's worlds, any subject that answers it. The designer shows it as a viewport's scene, writes a viewport's edit by
// the kernel's `place` (the requests the node's placement names, in one transaction), adds a node by the world's own
// kind's insert (from `tree` with its kinds), and paints a node or aims the camera by the properties' own writes. Each
// answer's `undo` is the requests that take the change back. It keeps where each world was seen whole from, so that the view
// stays as things in it move.
import { operation, request } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Property = { name: string; type: string; value: unknown; write?: Asked | string };
type Placement = { address: string; label: string; shape: string; position: number[]; rotation: number[]; size: number[]; colour: number[] | null; moves: string | null; turns: string | null; sizes: string | null };
type Kind = { kind: string; insert: Asked | null; remove: Asked | null };

const text = (value: unknown) => (typeof value === "string" ? value : "");

// A request whose refusal is the designer's, with what the other side said.
function asked(request_: Asked): Record<string, unknown> {
  const answered = request(request_);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(request_.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}

// A written request with its placeholders filled: `{"$value":{}}`, `{"$address":{}}`, `{"$parent":{}}`, `{"$index":{}}`.
function filled(template: Asked | string, with_: { value?: unknown; address?: string; parent?: string; index?: number }): Asked {
  const parsed: unknown = typeof template === "string" ? JSON.parse(template) : template;
  const walk = (value: unknown): unknown => {
    if (Array.isArray(value)) return value.map(walk);
    if (value && typeof value === "object") {
      const keys = Object.keys(value as object);
      if (keys.length === 1 && keys[0] === "$value") return with_.value;
      if (keys.length === 1 && keys[0] === "$address") return with_.address;
      if (keys.length === 1 && keys[0] === "$parent") return with_.parent;
      if (keys.length === 1 && keys[0] === "$index") return with_.index;
      const out: Record<string, unknown> = {};
      for (const key of keys) out[key] = walk((value as Record<string, unknown>)[key]);
      return out;
    }
    return value;
  };
  return walk(parsed) as Asked;
}

// The designed subject a world is in: the one asked, or the one whose tree has it (hanim's documents, meng's worlds).
function subject_of(of: string): string {
  const listed = (request({ op: "subjects" }).data as { subjects?: { name: string; design?: unknown }[] } | undefined)?.subjects ?? [];
  for (const one of listed) if (one.design && of !== "" && request({ op: "tree", subject: one.name, at: of }).data) return one.name;
  return "document";
}
const where = (asked_: { subject?: string; of?: string }) => ({ subject: text(asked_.subject) || subject_of(text(asked_.of)), of: text(asked_.of) });

// The world's placements at a moment.
function placements(subject: string, of: string, time = 0): Placement[] {
  if (of === "") throw new Error("name the world: its address, as `tree` gives it (hanim: `<doc>/world`)");
  return (asked({ op: "space", subject, of, time, dimensions: 3 }).placements as Placement[]) ?? [];
}

// An object's id in the viewport: the node's address with what is not a letter, a digit, `-` or `_` made `_`.
const object_id = (address: string) => address.replace(/[^A-Za-z0-9_-]/g, "_");
// An axis of no size (a flat surface) is shown at 1: a viewport scales by no 0.
const shown_size = (size: number[]) => size.map((one) => (one > 1e-9 ? one : 1));
const hex = (colour: number[] | null) =>
  colour ? `#${colour.map((one) => Math.round(Math.min(Math.max(one, 0), 1) * 255).toString(16).padStart(2, "0")).join("")}` : "";
// What a node is drawn as: the viewport's own forms at its size; a capsule (a character's) by its outline turned, as large
// as it is, so that its ends stay round; anything else as a box. It stays what it is in the domain.
const capsule = (radius: number, half: number) =>
  `M0 ${-(half + radius)} A${radius} ${radius} 0 0 1 ${radius} ${-half} ${half > 0 ? `L${radius} ${half} ` : ""}A${radius} ${radius} 0 0 1 0 ${half + radius} Z`;
const drawn = (placed: { shape: string; size: number[] }, own = "") => {
  // The form the node has itself, given to the viewport by its name.
  if (placed.shape === "own" && own !== "") return { mesh: { named: own }, scale: shown_size(placed.size) };
  if (placed.shape === "capsule" && placed.size[0] > 1e-9) {
    const radius = placed.size[0] / 2, half = Math.max(0, placed.size[1] / 2 - radius);
    return { mesh: { path: capsule(radius, half), parts: ["lower-cap", ...(half > 0 ? ["side"] : []), "upper-cap", "axis"], turned: true }, scale: [1, 1, 1] };
  }
  return { mesh: ["box", "sphere", "cylinder", "plane"].includes(placed.shape) ? placed.shape : "box", scale: shown_size(placed.size) };
};
const differ = (one: number[], other: number[]) => one.some((value, index) => Math.abs(value - other[index]) > 1e-6 * Math.max(1, Math.abs(value)));
const numbers = (value: unknown, count: number) => (Array.isArray(value) && value.length === count && value.every((one) => typeof one === "number") ? (value as number[]) : undefined);

// Where a world is seen whole from, found the first time it is shown: its middle, and how far.
type Seen = { x: number; y: number; z: number; distance: number };
const seen = new Map<string, Seen>();
function seen_whole(key: string, placed: Placement[]): Seen {
  const kept = seen.get(key);
  if (kept || placed.length === 0) return kept ?? { x: 0, y: 0, z: 0, distance: 9 };
  const low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
  for (const one of placed)
    for (let axis = 0; axis < 3; ++axis) {
      const half = Math.max(...one.size) / 2;
      low[axis] = Math.min(low[axis], one.position[axis] - (one.shape === "plane" ? one.size[axis] / 2 : half));
      high[axis] = Math.max(high[axis], one.position[axis] + (one.shape === "plane" ? one.size[axis] / 2 : half));
    }
  const [x, y, z] = [0, 1, 2].map((axis) => (low[axis] + high[axis]) / 2);
  const out = { x, y, z, distance: Math.max(1, Math.hypot(...[0, 1, 2].map((axis) => high[axis] - low[axis])) * 1.15) };
  seen.set(key, out);
  return out;
}
const chosen_in = (nodes: unknown) => (Array.isArray(nodes) ? nodes.filter((one): one is string => typeof one === "string") : []);

operation("scene.designer.world", (asked_: { subject?: string; of?: string; time?: number; nodes?: string[] }) => {
  const { subject, of } = where(asked_);
  if (of === "") return { rows: [], note: "name a world: the area's `of`" };
  const placed = placements(subject, of, asked_.time ?? 0);
  const objects = placed.map((one) => ({
    id: object_id(one.address),
    name: one.label,
    ...drawn(one, `${subject}:${one.address}@${asked_.time ?? 0}`),
    position: one.position,
    rotation: one.rotation,
    ...(one.colour ? { colour: one.colour } : {}),
    ...(one.moves || one.turns || one.sizes ? {} : { locked: true }),
  }));
  const chosen = placed.find((one) => chosen_in(asked_.nodes).includes(one.address));
  return { rows: [{ key: "shown", of, count: objects.length, scene: { objects }, selected: chosen ? `object.${object_id(chosen.address)}` : "", ...seen_whole(`${subject}:${of}`, placed) }] };
});

operation("scene.designer.nodes", (asked_: { subject?: string; of?: string; time?: number; nodes?: string[] }) => {
  const { subject, of } = where(asked_);
  if (of === "") return { rows: [] };
  const only = asked_.nodes === undefined ? undefined : chosen_in(asked_.nodes);
  const rows = placements(subject, of, asked_.time ?? 0).filter((one) => !only || only.includes(one.address)).map((placed) => {
    const properties = (asked({ op: "props", subject, at: placed.address }).properties as Property[]) ?? [];
    const property = (name: string) => properties.find((one) => one.name === name);
    const value = (name: string) => property(name)?.value;
    return {
      key: object_id(placed.address),
      address: placed.address,
      name: placed.label,
      shape: placed.shape,
      colour: text(value("color")) || hex(placed.colour),
      painted: Boolean(property("color")?.write),
      roughness: typeof value("roughness") === "number" ? value("roughness") : null,
      metallic: typeof value("metallic") === "number" ? value("metallic") : null,
      shown: `${placed.label} · ${placed.shape} · ${text(value("color")) || hex(placed.colour)}`,
    };
  });
  return { rows };
});

operation("scene.designer.choose", (asked_: { subject?: string; of?: string; item?: string }) => {
  const { subject, of } = where(asked_);
  const id = text(asked_.item).replace(/^object\./, "").split("/")[0];
  const found = id === "" ? undefined : placements(subject, of).find((one) => object_id(one.address) === id);
  asked({ op: "select", subject, at: found ? [found.address] : [] });
  return { chosen: found ? found.address : "" };
});

operation("scene.designer.edited", (asked_: { subject?: string; of?: string; item: string; scene: { objects?: Asked[] } }) => {
  const { subject, of } = where(asked_);
  const id = text(asked_.item).replace(/^object\./, "");
  const object = (asked_.scene?.objects ?? []).find((one) => one.id === id);
  if (!object) throw new Error(`the scene has no object \`${id}\`: name the one the viewport's \`edited\` names`);
  const placed = placements(subject, of).find((one) => object_id(one.address) === id);
  if (!placed) throw new Error(`\`${of}\` places no node shown as \`${id}\``);
  // What changed, placed by the kernel: the place, the turn, the size (an axis of no size stays as it is).
  const place: Asked = { op: "place", subject, of, at: placed.address };
  const position = numbers(object.position, 3), rotation = numbers(object.rotation, 4), size = numbers(object.scale, 3);
  if (placed.moves && position && differ(position, placed.position)) place.position = position;
  if (placed.turns && rotation && differ(rotation, placed.rotation)) place.rotation = rotation;
  const shown = drawn(placed).scale;
  if (placed.sizes && size && differ(size, shown)) place.size = size.map((one, axis) => (placed.size[axis] > 1e-9 ? (one / shown[axis]) * placed.size[axis] : 0));
  if (!("position" in place || "rotation" in place || "size" in place)) return { placed: placed.address, written: [] };
  const answer = asked(place);
  return { placed: placed.address, written: answer.written, changed: [{ at: placed.address, property: "placement", value: place }], undo: answer.undo };
});

operation("scene.designer.add", (asked_: { subject?: string; of?: string; shape: string; at?: unknown }) => {
  const { subject, of } = where(asked_);
  // The world's own kind's insert (its kind from `tree` above it), then the mesh set by the new node's write.
  const parent = of.includes("/") ? of.slice(0, of.lastIndexOf("/")) : "";
  const listed = asked({ op: "tree", subject, at: parent, kinds: true });
  const world = ((listed.nodes as Asked[]) ?? []).find((one) => one.address === of);
  const kinds = (listed.kinds as Kind[]) ?? [];
  const insert = kinds.find((one) => one.kind === text(world?.kind))?.insert;
  if (!insert) throw new Error(`\`${of}\` takes no node here: its kind has no insert`);
  const before = new Set((((asked({ op: "tree", subject, at: of }).nodes as Asked[]) ?? []).map((one) => text(one.address))));
  asked(filled(insert, { parent: of, index: before.size }));
  const after = ((asked({ op: "tree", subject, at: of, kinds: true }).nodes as Asked[]) ?? []).map((one) => ({ address: text(one.address), kind: text(one.kind) }));
  const made = after.find((one) => !before.has(one.address));
  if (!made) throw new Error(`the insert into \`${of}\` made no node`);
  const remove = kinds.find((one) => one.kind === made.kind)?.remove;
  // Its mesh: a unit of the shape asked (hanim's `mesh`), its place.
  const properties = (asked({ op: "props", subject, at: made.address }).properties as Property[]) ?? [];
  const write = (name: string, value: unknown) => {
    const property = properties.find((one) => one.name === name);
    if (property?.write) asked(filled(property.write, { value }));
  };
  const shape = text(asked_.shape);
  if (shape === "sphere") write("mesh", { sphere: 0.5 });
  if (shape === "cylinder") write("mesh", { cylinder: { radius: 0.5, height: 1 } });
  const at = numbers(asked_.at, 3);
  if (at) write("at", at);
  return {
    added: made.address,
    changed: [{ at: made.address, property: "insert", value: shape }],
    ...(remove ? { undo: filled(remove, { address: made.address }) } : {}),
  };
});

operation("scene.designer.paint", (asked_: { subject?: string; at: string; colour?: string; roughness?: number; metallic?: number }) => {
  const subject = text(asked_.subject) || "document";
  const at = text(asked_.at);
  const properties = (asked({ op: "props", subject, at }).properties as Property[]) ?? [];
  const writes: Asked[] = [], undos: Asked[] = [];
  const set = (name: string, value: unknown) => {
    if (value === undefined) return;
    const property = properties.find((one) => one.name === name);
    if (!property?.write) throw new Error(`\`${at}\`'s ${name} is not written here`);
    writes.push(filled(property.write, { value }));
    undos.push(filled(property.write, { value: property.value ?? null }));
  };
  set("color", asked_.colour);
  set("roughness", asked_.roughness);
  set("metallic", asked_.metallic);
  if (writes.length === 0) throw new Error("`scene.designer.paint` sets `colour`, `roughness` or `metallic`");
  for (const one of writes) asked(one);
  return { painted: at, changed: [{ at, property: "material", value: { colour: asked_.colour, roughness: asked_.roughness, metallic: asked_.metallic } }], undo: undos.reverse() };
});

operation("scene.designer.look", (asked_: { subject?: string; of?: string; at: string }) => {
  const { subject, of } = where(asked_);
  const placed = placements(subject, of).find((one) => one.address === text(asked_.at));
  if (!placed) throw new Error(`\`${of}\` places no node \`${text(asked_.at)}\``);
  // The camera's aim: a property `look` (hanim's `camera/look`).
  const look = ((asked({ op: "props", subject, at: of }).properties as Property[]) ?? []).find((one) => one.name === "look" || one.name.endsWith("/look"));
  if (!look?.write) throw new Error(`\`${of}\` has no camera aim written here (a property \`look\`)`);
  asked(filled(look.write, { value: placed.position }));
  return { look: placed.position, changed: [{ at: of, property: "look", value: placed.position }], undo: filled(look.write, { value: look.value ?? null }) };
});
