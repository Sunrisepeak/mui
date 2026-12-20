// The state machine designer's code: it reads a machine through hanim's `machine` subject (`machine.check`, and
// `machine.at` for its trial at the area's moment) and draws it as a graph, and it turns an edit of the graph into the
// machine's own requests. It keeps one setting, the compound state it shows (`scope`: the path of its names, empty for
// the top). It writes no machine itself: every change is the subject's `machine.set`, `machine.insert` or
// `machine.remove`, and the answer's `undo` is those requests' inverses, in order.
import { operation, request, state } from "mstudio/plugin";

let scope = "";

state(() => ({ scope }), (kept: { scope: string }) => {
  scope = typeof kept.scope === "string" ? kept.scope : "";
});

type State = { name: string; parallel?: boolean; initial?: string; at?: [number, number]; plays?: string; length?: number; states?: State[] };
type Transition = { from: string; to: string; label: string; taken: string; fade: number };
type Checked = { initial: string; states: State[]; inputs: { name: string; type: string }[]; transitions: Transition[]; length: number };
type Tried = { active: string[]; inputs: Record<string, number>; sources: { layer: number; state: string; source: string; time: number; weight: number }[] };
type Graph = { nodes?: { id: string; at?: [number, number] }[]; edges?: { id: string; from: string; to: string }[] };
type Asked = Record<string, unknown>;

const file = (of: string) => `${of}.machine.xdef.json`;
const text = (value: unknown) => (typeof value === "string" ? value : "");
const seconds = (value: unknown) => (typeof value === "number" && Number.isFinite(value) && value >= 0 ? value : 0);
const fixed = (value: number) => String(Math.round(value * 1000) / 1000);

// ── Reading ──

// The machine and its trial at a moment, or why there is none to draw.
function read(of: string, time: number): { checked?: Checked; tried?: Tried; note?: string } {
  if (of === "") return { note: "name a machine: the area's `of`" };
  const checked = request({ op: "machine.check", file: file(of) });
  if (!checked.data) return { note: checked.error ? checked.error.text : `no machine \`${of}\` here` };
  const tried = request({ op: "machine.at", file: file(of), time });
  return { checked: checked.data as Checked, tried: tried.data ? (tried.data as Tried) : undefined };
}

// Every state's path of names from the top ("on/high"), by its name (a chart's names are each once).
function paths(states: State[], base: string, out: Map<string, string>) {
  for (const one of states) {
    const path = base === "" ? one.name : `${base}/${one.name}`;
    out.set(one.name, path);
    if (one.states) paths(one.states, path, out);
  }
  return out;
}

function find(states: State[], name: string): State | undefined {
  for (const one of states) {
    if (one.name === name) return one;
    const inside = one.states ? find(one.states, name) : undefined;
    if (inside) return inside;
  }
  return undefined;
}

// The states the scope shows (its children) and which of them it enters first; none when it names no compound state.
function level(states: State[], path: string): { states: State[]; initial: string } | undefined {
  let here = states;
  let initial = "";
  for (const name of path === "" ? [] : path.split("/")) {
    const found = here.find((one) => one.name === name);
    if (!found || !found.states) return undefined;
    here = found.states;
    initial = found.initial ?? (here.length > 0 ? here[0].name : "");
  }
  return { states: here, initial };
}

// The shown state that holds the one at `path` (it, or its ancestor among the scope's children); none outside it.
function shownOf(path: string): string | undefined {
  const prefix = scope === "" ? "" : `${scope}/`;
  if (path === "" || path === scope || !path.startsWith(prefix)) return undefined;
  return path.slice(prefix.length).split("/")[0];
}

operation("machine.designer.machine", (asked: { of?: string; time?: number }) => {
  const of = text(asked.of);
  const time = seconds(asked.time);
  const { checked, tried, note } = read(of, time);
  if (!checked) return { rows: [], note };
  const here = level(checked.states, scope);
  if (!here) return { rows: [], note: `\`${scope}\` is no compound state of \`${of}\`: machine.designer.scope with an empty state shows the top` };
  const path = paths(checked.states, "", new Map());
  const active = new Set(tried ? tried.active : []);
  const initial = scope === "" ? checked.initial : here.initial;
  const nodes: Asked[] = here.states.map((one) => {
    const kind = active.has(one.name) ? "active" : one.name === initial ? "initial" : one.parallel ? "parallel" : one.states ? "compound" : "";
    const label = one.plays ? `${one.name} · ${one.plays}` : one.name;
    return one.at ? { id: one.name, label, kind, at: one.at } : { id: one.name, label, kind };
  });
  const edges: Asked[] = [];
  checked.transitions.forEach((transition, index) => {
    const to = shownOf(path.get(transition.to) ?? "");
    const from = transition.from === "*" ? (scope === "" ? "*" : undefined) : shownOf(path.get(transition.from) ?? "");
    if (from === undefined || to === undefined) return;
    const label = transition.fade > 0 ? `${transition.taken} · ${fixed(transition.fade)} s` : transition.taken;
    edges.push({ id: `t${index}`, from, to, label });
  });
  // A transition from any state leaves a node of its own, which is not edited.
  if (edges.some((edge) => edge.from === "*")) nodes.unshift({ id: "*", label: "any state", kind: "any", locked: true });
  return { rows: [{ key: "machine", of, scope, time, length: checked.length, active: tried ? tried.active : [], graph: { nodes, edges } }] };
});

operation("machine.designer.inputs", (asked: { of?: string; time?: number }) => {
  const { checked, tried, note } = read(text(asked.of), seconds(asked.time));
  if (!checked) return { rows: [], note };
  const rows = checked.inputs.map((input) => {
    const value = tried && typeof tried.inputs[input.name] === "number" ? tried.inputs[input.name] : 0;
    const shown = input.type === "boolean" ? (value ? "true" : "false") : input.type === "trigger" ? (value ? "fired" : "") : fixed(value);
    return { key: `input.${input.name}`, name: input.name, type: input.type, value, shown };
  });
  return { rows };
});

operation("machine.designer.sources", (asked: { of?: string; time?: number }) => {
  const { checked, tried, note } = read(text(asked.of), seconds(asked.time));
  if (!checked) return { rows: [], note };
  // What plays: a source a fade has not yet brought in, or has taken out, has no weight and is left out.
  const rows = (tried ? tried.sources : []).filter((source) => source.weight > 0).map((source, index) => ({
    key: `source${index}`,
    layer: source.layer,
    state: source.state,
    source: source.source,
    time: source.time,
    weight: source.weight,
    shown: `${source.source} (${source.state}) at ${fixed(source.time)} s × ${fixed(source.weight)}`,
  }));
  return { rows };
});

// ── Editing ──

// A request of the machine's; its refusal is the designer's, with what the machine said.
function made(asked: Asked): { pointer?: string; before?: unknown } {
  const answered = request(asked);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${asked.op} answered nothing`);
  return answered.data as { pointer?: string; before?: unknown };
}
const parentOf = (pointer: string) => pointer.replace(/\/\d+$/, "");
const indexOf = (pointer: string) => Number(pointer.split("/").pop());

// What takes back a `machine.remove` of `pointer` whose value was `before`.
const putBack = (of: string, pointer: string, before: unknown): Asked => ({ op: "machine.insert", file: file(of), pointer: parentOf(pointer), index: indexOf(pointer), value: before ?? null });

operation("machine.designer.edited", (asked: { of: string; what: string; item: string; graph: Graph }) => {
  const of = text(asked.of);
  if (of === "") throw new Error("`of` names the machine the graph shows: the area's `of`");
  const item = text(asked.item);
  const id = item.replace(/^(node|edge)\./, "");
  const graph: Graph = asked.graph ?? {};
  const stateAt = (name: string) => `${of}/states/${scope === "" ? name : `${scope}/${name}`}`;
  const placed = (name: string) => {
    const node = (graph.nodes ?? []).find((one) => one.id === name);
    if (!node || !node.at) throw new Error(`the graph has no placed node \`${name}\``);
    return node.at;
  };
  // A state's place written; its old one is what takes it back.
  const place = (name: string, undo: Asked[]) => {
    const at = stateAt(name);
    const answer = made({ op: "machine.set", node: at, property: "at", value: placed(name) });
    undo.unshift({ op: "machine.set", node: at, property: "at", value: answer.before ?? null });
    return { at, property: "at", value: placed(name) };
  };
  const undo: Asked[] = [];
  switch (asked.what) {
    case "move_node": {
      // The first place written fixes the others where they are drawn: a state without one would be laid out apart
      // from the placed ones.
      const checked = request({ op: "machine.check", file: file(of) });
      const here = checked.data ? level((checked.data as Checked).states, scope) : undefined;
      const unplaced = new Set((here ? here.states : []).filter((one) => !one.at).map((one) => one.name));
      const changed = [place(id, undo)];
      for (const one of graph.nodes ?? []) if (one.id !== id && unplaced.has(one.id)) changed.push(place(one.id, undo));
      return { changed, undo: undo.length === 1 ? undo[0] : undo };
    }
    case "layout": {
      const changed = (graph.nodes ?? []).filter((one) => one.id !== "*").map((one) => place(one.id, undo));
      return { changed, undo };
    }
    case "add_node": {
      const at = scope === "" ? `${of}/states` : `${of}/states/${scope}`;
      const node = (graph.nodes ?? []).find((one) => one.id === id);
      const value = node && node.at ? { name: id, at: node.at } : { name: id };
      const answer = made({ op: "machine.insert", node: at, value });
      return { changed: [{ at, property: "insert", value }], undo: { op: "machine.remove", file: file(of), pointer: answer.pointer ?? "" } };
    }
    case "connect": {
      const edge = (graph.edges ?? []).find((one) => one.id === id);
      if (!edge) throw new Error(`the graph has no edge \`${id}\``);
      const from = edge.from.split(".")[0];
      const to = edge.to.split(".")[0];
      if (from === "*" || to === "*") throw new Error("a transition from any state is written with its `from` left out (machine.insert): a drawn edge joins two states");
      // A drawn edge is a transition taken once the state it leaves has played (its length, else a second); its
      // condition is then set in its properties.
      const checked = request({ op: "machine.check", file: file(of) });
      const leaving = checked.data ? find((checked.data as Checked).states, from) : undefined;
      const value = { from, to, after: leaving && leaving.length ? leaving.length : 1 };
      const answer = made({ op: "machine.insert", node: `${of}/transitions`, value });
      return { changed: [{ at: `${of}/transitions`, property: "insert", value }], undo: { op: "machine.remove", file: file(of), pointer: answer.pointer ?? "" } };
    }
    case "disconnect": {
      if (!/^t\d+$/.test(id)) throw new Error(`\`${item}\` is no transition this designer drew (edge.t<i>)`);
      const at = `${of}/transitions/${id.slice(1)}`;
      const answer = made({ op: "machine.remove", node: at });
      return { changed: [{ at, property: "remove", value: null }], undo: putBack(of, answer.pointer ?? "", answer.before) };
    }
    case "remove_node": {
      // The state and the transitions that name it or a state inside it, those first (the last first): what is left
      // reads. One that fails puts back what went before it.
      const checked = request({ op: "machine.check", file: file(of) });
      if (!checked.data) throw new Error(checked.error ? checked.error.text : `no machine \`${of}\` here`);
      const path = paths((checked.data as Checked).states, "", new Map());
      const gone = (scope === "" ? id : `${scope}/${id}`);
      const inside = (name: string) => {
        const at = path.get(name) ?? "";
        return at === gone || at.startsWith(`${gone}/`);
      };
      const naming: number[] = [];
      (checked.data as Checked).transitions.forEach((transition, index) => {
        if (inside(transition.to) || (transition.from !== "*" && inside(transition.from))) naming.push(index);
      });
      const taken: Asked[] = [];
      try {
        for (const index of naming.reverse()) {
          const answer = made({ op: "machine.remove", node: `${of}/transitions/${index}` });
          taken.unshift(putBack(of, answer.pointer ?? "", answer.before));
        }
        const answer = made({ op: "machine.remove", node: stateAt(id) });
        taken.unshift(putBack(of, answer.pointer ?? "", answer.before));
      } catch (failed) {
        for (const back of taken) request(back);
        throw failed;
      }
      return { changed: [{ at: stateAt(id), property: "remove", value: null }], undo: taken };
    }
    default:
      throw new Error(`\`${asked.what}\` is not an edit this designer writes to the machine (move_node, layout, add_node, connect, disconnect, remove_node): a state's name and a transition's condition are set in their properties`);
  }
});

// The live trial: a write at the moment, so the machine answers it from there on (a trial's writes are sorted by when,
// those at the same moment in the order written).
operation("machine.designer.input", (asked: { of: string; time: number; name: string; value?: number }) => {
  const of = text(asked.of);
  const time = seconds(asked.time);
  const name = text(asked.name);
  const { checked, tried, note } = read(of, time);
  if (!checked) throw new Error(note ?? `no machine \`${of}\` here`);
  const input = checked.inputs.find((one) => one.name === name);
  if (!input) throw new Error(`\`${of}\` has no input \`${name}\`: its inputs are ${checked.inputs.map((one) => one.name).join(", ") || "none"}`);
  let write: Asked;
  if (input.type === "trigger") write = { at: time, fire: name };
  else if (input.type === "boolean") write = { at: time, set: name, value: !(tried && tried.inputs[name]) };
  else {
    if (typeof asked.value !== "number" || !Number.isFinite(asked.value)) throw new Error(`\`${name}\` is a number: give its \`value\``);
    write = { at: time, set: name, value: asked.value };
  }
  const answer = made({ op: "machine.insert", node: `${of}/trial`, value: write });
  return { write, changed: [{ at: `${of}/trial`, property: "insert", value: write }], undo: { op: "machine.remove", file: file(of), pointer: answer.pointer ?? "" } };
});

operation("machine.designer.scope", (asked: { state: string }) => {
  const given = text(asked.state);
  const before = scope;
  if (given === "") scope = "";
  else if (given.startsWith("node.")) scope = scope === "" ? given.slice(5) : `${scope}/${given.slice(5)}`;
  else scope = given;
  return { scope, undo: { op: "machine.designer.scope", state: before }, changed: [{ at: "scope", property: "state", value: scope }] };
});
