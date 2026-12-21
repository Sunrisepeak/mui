// The vector tools' code: a shape's outline is its designed property of type `path` (meng.agent.design@1). The tools read
// it with `props`, compute the new outline with Meng Studio's `vector` service (vector.anchors, vector.shape, vector.pen,
// vector.move … vector.combine, vector.offset), and write it with the property's own `write`: the domain records each
// change and its undo. Taking a shape out is the domain's kind's `remove` (from `tree` with its kinds); drawing a new one
// is the domain's insert (hanim's documents: an object whose shape is `path`). Each answer's `undo` is the requests that
// take the change back, in order. It keeps no state.
import { operation, request } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Property = { name: string; type: string; value: unknown; write?: Asked | string };
type Anchor = { at: [number, number]; in?: [number, number]; out?: [number, number]; kind: string; contour: number };

const text = (value: unknown) => (typeof value === "string" ? value : "");
const pair = (value: unknown): [number, number] | undefined =>
  Array.isArray(value) && value.length === 2 && typeof value[0] === "number" && typeof value[1] === "number" ? [value[0], value[1]] : undefined;

// A request whose refusal is the tool's, with what the other side said.
function asked(request_: Asked): Record<string, unknown> {
  const answered = request(request_);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(request_.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}

// A written request with its placeholders filled: `{"$value":{}}` the value, `{"$address":{}}` the node's address.
function filled(template: Asked | string, with_: { value?: unknown; address?: string }): Asked {
  const parsed: unknown = typeof template === "string" ? JSON.parse(template) : template;
  const walk = (value: unknown): unknown => {
    if (Array.isArray(value)) return value.map(walk);
    if (value && typeof value === "object") {
      const keys = Object.keys(value as object);
      if (keys.length === 1 && keys[0] === "$value") return with_.value;
      if (keys.length === 1 && keys[0] === "$address") return with_.address;
      const out: Record<string, unknown> = {};
      for (const key of keys) out[key] = walk((value as Record<string, unknown>)[key]);
      return out;
    }
    return value;
  };
  return walk(parsed) as Asked;
}

// The shape's outline: its property of type `path` (the one named, else its first) and where the shape stands (its
// `at`, a vector property, when it has one: the outline is about the shape's own origin).
function outline(subject: string, node: string, named?: string): { property: Property; d: string; at: [number, number] } {
  if (subject === "" || node === "") throw new Error("name the shape: its `subject` (document: hanim's) and its `node` (its address, as `tree` gives it)");
  const props = asked({ op: "props", subject, at: node });
  const properties = (props.properties as Property[]) ?? [];
  const paths = properties.filter((one) => one.type === "path");
  const property = named ? paths.find((one) => one.name === named) : paths[0];
  if (!property) {
    const listed = paths.map((one) => one.name).join(", ");
    throw new Error(named ? `\`${node}\` has no path property \`${named}\`${listed ? `: it has ${listed}` : ""}` : `\`${node}\` has no property of type path: it is no shape drawn by an outline (a hanim object's \`shape\` set to { "path": … } is one)`);
  }
  if (!property.write) throw new Error(`\`${node}\`.${property.name} is read only here`);
  const at = pair(properties.find((one) => one.name === "at")?.value) ?? [0, 0];
  return { property, d: text(property.value), at };
}

// The outline written; the answer's change and the write that takes it back.
function written(subject: string, node: string, property: Property, before: string, after: string) {
  asked(filled(property.write as Asked | string, { value: after }));
  return {
    d: after,
    changed: [{ at: node, property: property.name, value: after }],
    undo: filled(property.write as Asked | string, { value: before }),
  };
}

// What a view asks with: the area's `of` (the opened shape) and no subject (its editor opens hanim's objects).
const target = (asked_: { subject?: string; node?: string; of?: string }) => ({ subject: text(asked_.subject) || "document", node: text(asked_.node) || text(asked_.of) });
const fixed = (value: number) => String(Math.round(value * 100) / 100);

// The box the anchors and handles lie in, as a path's `view_box` takes it ("x y width height"), with a margin.
function box(anchors: Anchor[]): string {
  const points = anchors.flatMap((one) => [one.at, ...(one.in ? [one.in] : []), ...(one.out ? [one.out] : [])]);
  if (points.length === 0) return "0 0 100 100";
  const xs = points.map((point) => point[0]);
  const ys = points.map((point) => point[1]);
  const left = Math.min(...xs), top = Math.min(...ys);
  const width = Math.max(Math.max(...xs) - left, 1), height = Math.max(Math.max(...ys) - top, 1);
  const margin = Math.max(width, height) * 0.1;
  return [left - margin, top - margin, width + 2 * margin, height + 2 * margin].map(fixed).join(" ");
}

operation("vector.tools.path", (asked_: { subject?: string; node?: string; of?: string; property?: string }) => {
  const { subject, node } = target(asked_);
  if (node === "") return { rows: [], note: "name a shape: the area's `of`" };
  const { property, d, at } = outline(subject, node, asked_.property);
  const read = asked({ op: "vector.anchors", d });
  const anchors = (read.anchors as Anchor[]) ?? [];
  return { rows: [{ key: "path", subject, node, property: property.name, d, at, anchors, segments: read.segments, count: anchors.length, view_box: box(anchors) }] };
});

operation("vector.tools.anchors", (asked_: { subject?: string; node?: string; of?: string; property?: string }) => {
  const { subject, node } = target(asked_);
  if (node === "") return { rows: [] };
  const { d } = outline(subject, node, asked_.property);
  const anchors = (asked({ op: "vector.anchors", d }).anchors as Anchor[]) ?? [];
  const rows = anchors.map((one, index) => ({
    key: `anchor.${index}`,
    index,
    at: one.at,
    kind: one.kind,
    corner: one.kind === "corner",
    shown: `${index} · (${fixed(one.at[0])}, ${fixed(one.at[1])}) · ${one.kind}`,
  }));
  return { rows };
});

// The domains a new shape can be drawn into: what the insert is, given its outline.
function drawn_into(subject: string, into: string, id: string, d: string, at: [number, number], fill: string): Asked {
  if (subject === "document") return { op: "document.insert", node: into, value: { id, shape: { path: d }, fill, at } };
  throw new Error(`the vector tools draw new shapes into hanim's documents (subject \`document\`); in \`${subject}\`, insert a node by its kind's insert and edit its path property`);
}

operation("vector.tools.draw", (asked_: { subject: string; into: string; id?: string; shape?: Asked; points?: unknown; closed?: boolean; at?: unknown; fill?: string }) => {
  const subject = text(asked_.subject);
  const into = text(asked_.into);
  if (into === "") throw new Error("`into` names where the shape goes: a document's objects (`<doc>/objects`)");
  let made: Record<string, unknown>;
  let kind: string;
  if (asked_.shape && typeof asked_.shape === "object") {
    kind = text(asked_.shape.shape) || "shape";
    // About the shape's own origin: a rectangle centred on it.
    const shape: Asked = { ...asked_.shape, op: "vector.shape" };
    if (kind === "rectangle") {
      const size = pair(asked_.shape.size);
      if (!size) throw new Error("a rectangle has its `size`, [width, height]");
      shape.at = [-size[0] / 2, -size[1] / 2];
    } else shape.at = [0, 0];
    made = asked(shape);
  } else if (Array.isArray(asked_.points)) {
    kind = "path";
    made = asked({ op: "vector.pen", points: asked_.points, closed: asked_.closed === true });
  } else throw new Error("draw a `shape` ({ shape: \"star\", radius: 30, … }) or a pen's `points` ([{ at: [x, y], out?: [x, y] }, …])");
  // A new id: the one given, else the kind numbered past those there.
  let id = text(asked_.id);
  if (id === "") {
    const tree = asked({ op: "tree", subject, at: into });
    const taken = new Set(((tree.nodes as { address: string }[]) ?? []).map((one) => one.address.split("/").pop() ?? ""));
    id = kind;
    for (let index = 2; taken.has(id); ++index) id = `${kind}-${index}`;
  }
  const at = pair(asked_.at) ?? [0, 0];
  const answer = asked(drawn_into(subject, into, id, text(made.d), at, text(asked_.fill) || "#8899aa"));
  const prefix = text(drawn_into(subject, into, id, "", at, "").op).split(".")[0];
  return {
    id,
    d: made.d,
    changed: [{ at: into, property: "insert", value: id }],
    undo: { op: `${prefix}.remove`, file: answer.file, pointer: answer.pointer },
  };
});

operation("vector.tools.edit", (asked_: { subject?: string; node?: string; of?: string; property?: string; what: string; anchor?: number; segment?: number; t?: number; to?: unknown; side?: string; mirror?: string; kind?: string }) => {
  const { subject, node } = target(asked_);
  const { property, d } = outline(subject, node, asked_.property);
  const what = text(asked_.what);
  const computed: Asked = { d };
  switch (what) {
    case "move": Object.assign(computed, { op: "vector.move", anchor: asked_.anchor, to: asked_.to }); break;
    case "handle": Object.assign(computed, { op: "vector.handle", anchor: asked_.anchor, side: asked_.side, to: asked_.to, mirror: asked_.mirror ?? "none" }); break;
    case "insert": Object.assign(computed, { op: "vector.insert", segment: asked_.segment, t: asked_.t }); break;
    case "remove": Object.assign(computed, { op: "vector.remove", anchor: asked_.anchor }); break;
    case "kind": Object.assign(computed, { op: "vector.kind", anchor: asked_.anchor, kind: asked_.kind }); break;
    default: throw new Error(`\`${what}\` is no edit of a path: move, handle, insert, remove or kind`);
  }
  const made = asked(computed);
  return written(subject, node, property, d, text(made.d));
});

// The kind's remove of a node, from the subject's kinds; and what puts it back, from the remove's answer.
function taken_out(subject: string, node: string): Asked {
  const parent = node.includes("/") ? node.slice(0, node.lastIndexOf("/")) : "";
  const tree = asked({ op: "tree", subject, at: parent, kinds: true });
  const shown = ((tree.nodes as { address: string; kind: string }[]) ?? []).find((one) => one.address === node);
  if (!shown) throw new Error(`no node \`${node}\` in \`${subject}\` (ask \`tree\`)`);
  const kind = ((tree.kinds as { kind: string; remove?: Asked | null }[]) ?? []).find((one) => one.kind === shown.kind);
  if (!kind || !kind.remove) throw new Error(`a \`${shown.kind}\` of \`${subject}\` is not taken out by its kind: give \`keep\``);
  const answer = asked(filled(kind.remove, { address: node }));
  const prefix = text(kind.remove.op).split(".")[0];
  const pointer = text(answer.pointer);
  return { op: `${prefix}.insert`, file: answer.file, pointer: pointer.replace(/\/\d+$/, ""), index: Number(pointer.split("/").pop()), value: answer.before ?? null };
}

operation("vector.tools.combine", (asked_: { subject?: string; node?: string; of?: string; property?: string; with: string; how: string; keep?: boolean }) => {
  const { subject, node } = target(asked_);
  const other = text(asked_.with);
  if (other === "" || other === node) throw new Error("`with` names the second shape: another node's address");
  const first = outline(subject, node, asked_.property);
  const second = outline(subject, other);
  // The second outline in the first's space: moved by where it stands less where the first does.
  const placed = asked({ op: "vector.transform", d: second.d, by: [second.at[0] - first.at[0], second.at[1] - first.at[1]] });
  const made = asked({ op: "vector.combine", d: first.d, with: placed.d, how: asked_.how });
  const change = written(subject, node, first.property, first.d, text(made.d));
  if (asked_.keep === true) return change;
  // The second taken out: if that is refused, the first is put back as it was.
  let back: Asked;
  try {
    back = taken_out(subject, other);
  } catch (failed) {
    request(change.undo);
    throw failed;
  }
  return { d: change.d, changed: [...change.changed, { at: other, property: "remove", value: null }], undo: [back, change.undo] };
});

operation("vector.tools.offset", (asked_: { subject?: string; node?: string; of?: string; property?: string; distance: number; join?: string }) => {
  const { subject, node } = target(asked_);
  const { property, d } = outline(subject, node, asked_.property);
  const made = asked({ op: "vector.offset", d, distance: asked_.distance, join: asked_.join ?? "miter" });
  return written(subject, node, property, d, text(made.d));
});
