// The part designer's code: it shows the subject `part`'s reading of a part (part.read) as a viewport's scene, the chosen
// face with the dimensions that hold it, the parameters and a sketch drawn flat, and makes each edit by the part's own
// request. It keeps one thing: which face is chosen.
import { operation, request, state } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Element = { id: number; kind: string; at?: number[]; of?: number[]; radius?: number; clockwise?: boolean; name?: string };
type Constraint = { id: number; relation: string; of: number[]; value?: number | string };
type Step = { step: number; name?: string; how: string; elements?: Element[]; constraints?: Constraint[] };
type Face = { face: string; length?: number; radius?: number; area?: number; held_by?: string[] };
type Part = {
  part: string;
  thickness?: number;
  steps?: Step[];
  parameters?: Record<string, number>;
  region?: { path: string; parts: string[] };
  details?: Face[];
  incomplete?: string;
};

let chosen: { part: string; face: string } = { part: "", face: "" };
state(() => ({ ...chosen }), (kept: Partial<typeof chosen>) => {
  chosen = { part: typeof kept.part === "string" ? kept.part : "", face: typeof kept.face === "string" ? kept.face : "" };
});

const text = (value: unknown) => (typeof value === "string" ? value : "");
const part_of = (of: unknown) => text(of).split("/")[0];

// A request whose refusal is the designer's, with what the other side said.
function asked(request_: Asked): Record<string, unknown> {
  const answered = request(request_);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(request_.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}
function read(part: string): Part {
  return asked({ op: "part.read", part }) as unknown as Part;
}
const chosen_of = (part: string) => (chosen.part === part ? chosen.face : "");
const round = (value: number) => Math.round(value * 1000) / 1000;

// The points of a drawing and how far it reaches: from its sketches' places and circles.
function extent(steps: Step[]) {
  let left = Infinity, right = -Infinity, low = Infinity, high = -Infinity;
  const grow = (x: number, y: number) => ((left = Math.min(left, x)), (right = Math.max(right, x)), (low = Math.min(low, y)), (high = Math.max(high, y)));
  for (const step of steps) {
    const at = new Map((step.elements ?? []).filter((one) => one.kind === "point").map((one) => [one.id, one.at!]));
    for (const element of step.elements ?? []) {
      if (element.kind === "point") grow(element.at![0], element.at![1]);
      if (element.kind === "circle") {
        const [x, y] = at.get(element.of![0]) ?? [0, 0];
        grow(x - element.radius!, y - element.radius!), grow(x + element.radius!, y + element.radius!);
      }
    }
  }
  return left <= right ? { left, right, low, high } : { left: 0, right: 100, low: 0, high: 100 };
}

operation("part.designer.show", (asked_: { of?: string }) => {
  const part = part_of(asked_.of);
  if (part === "") return { rows: [], note: "name a part: the area's `of`" };
  const made = read(part);
  if (!made.region) return { rows: [], note: made.incomplete ?? `\`${part}\` has no outline yet` };
  const box = extent(made.steps ?? []);
  const wide = Math.max(box.right - box.left, box.high - box.low, 1);
  const face = chosen_of(part);
  const scene = { objects: [{ id: part, name: part, mesh: { path: made.region.path, parts: made.region.parts, thickness: made.thickness ?? 0 }, locked: true }] };
  return {
    rows: [
      {
        key: "shown",
        part,
        scene,
        selected: face ? `object.${part}/${face}` : "",
        x: (box.left + box.right) / 2,
        y: (box.low + box.high) / 2,
        z: (made.thickness ?? 0) / 2,
        distance: wide * 1.7,
        title: `${part} · ${round(made.thickness ?? 0)} mm thick${face ? ` · ${face}` : ""}`,
      },
    ],
  };
});

operation("part.designer.pick", (asked_: { of: string; item: string }) => {
  const part = part_of(asked_.of);
  const item = text(asked_.item).replace(/^object\./, "");
  const slash = item.indexOf("/");
  // Taken back, what was chosen before is chosen again: of another part too, or nothing.
  const before = { of: chosen.part, item: chosen.face ? `object.${chosen.part}/${chosen.face}` : "" };
  chosen = { part, face: slash < 0 ? "" : item.slice(slash + 1) };
  return { chosen: chosen.face, undo: { op: "part.designer.pick", ...before } };
});

operation("part.designer.face", (asked_: { of?: string }) => {
  const part = part_of(asked_.of);
  const face = chosen_of(part);
  if (face === "") return { rows: [] };
  const found = read(part).details?.find((one) => one.face === face);
  if (!found) return { rows: [] };
  const size =
    found.radius !== undefined ? `radius ${round(found.radius)} mm` : found.area !== undefined ? `area ${round(found.area)} mm²` : `length ${round(found.length ?? 0)} mm`;
  return { rows: [{ key: face, face, shown: `${face} · ${size}` }] };
});

operation("part.designer.dimensions", (asked_: { of?: string }) => {
  const part = part_of(asked_.of);
  const face = chosen_of(part);
  if (face === "") return { rows: [] };
  const made = read(part);
  const held = made.details?.find((one) => one.face === face)?.held_by ?? [];
  const rows = held.flatMap((address) => {
    const [, , step, id] = address.split("/");
    const constraint = made.steps?.[Number(step) - 1]?.constraints?.find((one) => one.id === Number(id));
    if (!constraint || constraint.value === undefined) return [];
    const parameter = typeof constraint.value === "string" ? constraint.value : "";
    const value = parameter ? (made.parameters?.[parameter] ?? 0) : (constraint.value as number);
    // (A row's key is its node's id: a word, with no `/`.)
    return [{ key: `${step}-${constraint.id}`, step: Number(step), constraint: constraint.id, value, shown: parameter ? `${constraint.relation} = ${parameter}` : constraint.relation }];
  });
  return { rows };
});

operation("part.designer.dimension", (asked_: { of: string; step: number; constraint: number; value: number }) => {
  const part = part_of(asked_.of);
  const constraint = read(part).steps?.[asked_.step - 1]?.constraints?.find((one) => one.id === asked_.constraint);
  if (!constraint) throw new Error(`step ${asked_.step} of \`${part}\` has no constraint ${asked_.constraint}`);
  const answer =
    typeof constraint.value === "string"
      ? asked({ op: "part.set", part, parameter: constraint.value, value: asked_.value })
      : asked({ op: "part.constrain", part, step: asked_.step, constraint: asked_.constraint, value: asked_.value });
  return { changed: [{ at: `${part}/steps/${asked_.step}/${asked_.constraint}`, property: "value", value: asked_.value }], undo: answer.undo };
});

operation("part.designer.parameters", (asked_: { of?: string }) => {
  const part = part_of(asked_.of);
  if (part === "") return { rows: [] };
  return { rows: Object.entries(read(part).parameters ?? {}).map(([name, value]) => ({ key: name, name, value })) };
});

operation("part.designer.parameter", (asked_: { of: string; parameter: string; value: number }) => {
  const part = part_of(asked_.of);
  const answer = asked({ op: "part.set", part, parameter: asked_.parameter, value: asked_.value });
  return { changed: [{ at: `${part}/parameters/${asked_.parameter}`, property: "value", value: asked_.value }], undo: answer.undo };
});

operation("part.designer.sketch", (asked_: { of?: string }) => {
  const part = part_of(asked_.of);
  if (part === "") return { rows: [] };
  const made = read(part);
  const sketches = (made.steps ?? []).filter((one) => one.elements);
  if (sketches.length === 0) return { rows: [] };
  // The step that draws the chosen face, else the first.
  const face = chosen_of(part);
  const step =
    sketches.find((one) => one.elements!.some((element) => element.kind !== "point" && (one.name ? `${one.name}.` : "") + (element.name ?? `${element.kind}-${element.id}`) === face)) ?? sketches[0];
  const box = extent([step]);
  const margin = Math.max(box.right - box.left, box.high - box.low, 1) * 0.08;
  const left = box.left - margin, top = box.high + margin, width = box.right - box.left + 2 * margin, height = box.high - box.low + 2 * margin;
  const size = Math.max(width, height) / 30;
  // In the picture's units, +y down.
  const x = (value: number) => round(value - left), y = (value: number) => round(top - value);
  const at = new Map(step.elements!.filter((one) => one.kind === "point").map((one) => [one.id, one.at!]));
  let d = "";
  for (const element of step.elements!) {
    if (element.kind === "line") {
      const from = at.get(element.of![0])!, to = at.get(element.of![1])!;
      d += `M${x(from[0])} ${y(from[1])} L${x(to[0])} ${y(to[1])} `;
    } else if (element.kind === "circle") {
      const [cx, cy] = at.get(element.of![0])!;
      const r = element.radius!;
      d += `M${x(cx + r)} ${y(cy)} A${r} ${r} 0 1 0 ${x(cx - r)} ${y(cy)} A${r} ${r} 0 1 0 ${x(cx + r)} ${y(cy)} `;
    } else if (element.kind === "arc") {
      const middle = at.get(element.of![0])!, from = at.get(element.of![1])!, to = at.get(element.of![2])!;
      const r = Math.hypot(from[0] - middle[0], from[1] - middle[1]);
      let turn = Math.atan2(to[1] - middle[1], to[0] - middle[0]) - Math.atan2(from[1] - middle[1], from[0] - middle[0]);
      if (element.clockwise) turn = -turn;
      if (turn <= 0) turn += 2 * Math.PI;
      // Turned over, a counter-clockwise arc goes the other way round.
      d += `M${x(from[0])} ${y(from[1])} A${round(r)} ${round(r)} 0 ${turn > Math.PI ? 1 : 0} ${element.clockwise ? 1 : 0} ${x(to[0])} ${y(to[1])} `;
    }
  }
  const items = step.elements!
    .filter((one) => one.kind === "point")
    .map((one) => ({ id: `p${one.id}`, x: x(one.at![0]) - size / 2, y: y(one.at![1]) - size / 2, width: size, height: size }));
  return {
    rows: [{ key: "drawn", step: step.step, title: `Sketch ${step.step}${step.name ? ` (${step.name})` : ""}: drag a point`, d: d.trim(), view_box: `0 0 ${round(width)} ${round(height)}`, fit: { width: round(width), height: round(height) }, items, view: { left, top, size } }],
  };
});

operation("part.designer.drag", (asked_: { of: string; step: number; changes: { id: string; x: number; y: number; width: number; height: number }[]; view: { left: number; top: number } }) => {
  const part = part_of(asked_.of);
  let undo: Asked | undefined;
  const changed: Asked[] = [];
  for (const change of asked_.changes) {
    const element = Number(change.id.slice(1));
    const to = [round(asked_.view.left + change.x + change.width / 2), round(asked_.view.top - change.y - change.height / 2)];
    const answer = asked({ op: "part.edit", part, step: asked_.step, element, to });
    // One entry of the history: the part as it was before the first, in place of what the last left.
    const back = answer.undo as Asked | undefined;
    undo = undo && back ? { ...undo, was: back.was } : (undo ?? back);
    changed.push({ at: `${part}/steps/${asked_.step}/${element}`, property: "at", value: to });
  }
  return { changed, ...(undo ? { undo } : {}) };
});
