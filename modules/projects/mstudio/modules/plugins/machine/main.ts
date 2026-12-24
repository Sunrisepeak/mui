// The state machine designer's code: it reads a statechart — an animation state machine through hanim's `machine`
// subject (`machine.check`, and `machine.at` for its trial at the area's moment), or a canvas's behaviour through
// omui's `behavior` (`behavior.check`) — and draws it as a graph, and it turns an edit of the graph into that subject's
// own request. It keeps one setting, the compound state it shows (`scope`: the path of its names, empty for the top).
// It writes no file itself: every change is one request of the subject's (`<subject>.edit` for several as one), and the
// answer's `undo` is what the subject says takes it back.
import { operation, request, state } from "mstudio/plugin";

let scope = "";

state(() => ({ scope }), (kept: { scope: string }) => {
  scope = typeof kept.scope === "string" ? kept.scope : "";
});

type State = { name: string; parallel?: boolean; initial?: string; at?: [number, number]; plays?: string; length?: number; states?: State[] };
type Operations = string | string[];
type Transition = { from: string; to?: string; taken: string; fade?: number; do?: Operations };
type Tried = { active: string[]; inputs: Record<string, number>; sources: { layer: number; state: string; source: string; time: number; weight: number }[] };
// What is drawn, of either subject: `at` its address there, its transitions by the index their addresses have.
type Chart = {
  subject: "machine" | "behavior";
  at: string;
  initial: string;
  states: State[];
  transitions: Transition[];
  inputs: { name: string; type: string }[];
  length: number;
  tried?: Tried;
};
type Graph = { nodes?: { id: string; at?: [number, number] }[]; edges?: { id: string; from: string; to: string }[] };
type Asked = Record<string, unknown>;

const text = (value: unknown) => (typeof value === "string" ? value : "");
const seconds = (value: unknown) => (typeof value === "number" && Number.isFinite(value) && value >= 0 ? value : 0);
const rounded = (value: number) => Math.round(value * 1000) / 1000;
const fixed = (value: number) => String(rounded(value));
const listed = (operations: Operations | undefined) => (operations === undefined ? [] : typeof operations === "string" ? [operations] : operations);

// ── Reading ──

type Checked = Omit<Chart, "subject" | "at" | "tried">;
type Behavior = { name: string; node: string; initial?: string; states: State[]; transitions: Transition[]; vars: { name: string; type: string }[] };

// The statechart `of` names, or why there is none to draw: a machine by its name (`button`), a canvas's behaviour by its
// file and its name (`note/note`), or by its file alone when no machine has that name (its first behaviour).
function read(of: string, time: number): { chart?: Chart; note?: string } {
  if (of === "") return { note: "name a machine or a canvas's behaviour: the area's `of`" };
  const [stem, name] = of.split("/");
  let note = "";
  if (name === undefined) {
    const checked = request({ op: "machine.check", file: `${stem}.machine.xdef.json` });
    if (checked.data) {
      const tried = request({ op: "machine.at", file: `${stem}.machine.xdef.json`, time });
      return { chart: { ...(checked.data as Checked), subject: "machine", at: stem, tried: tried.data ? (tried.data as Tried) : undefined } };
    }
    note = checked.error ? checked.error.text : `no machine \`${of}\` here`;
  }
  const checked = request({ op: "behavior.check", file: `${stem}.behavior.xdef.ts`, ...(name === undefined ? {} : { behavior: name }) });
  const found = checked.data ? (checked.data as { behaviors: Behavior[] }).behaviors[0] : undefined;
  // No such behaviours' file: what is said is of the machine, unless a behaviour was asked for.
  if (!found) return { note: checked.error && (note === "" || checked.error.code !== "not-found") ? checked.error.text : note };
  return {
    chart: { subject: "behavior", at: found.node, initial: found.initial ?? "", states: found.states, transitions: found.transitions, inputs: found.vars, length: 0 },
  };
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
function level(chart: Chart, path: string): { states: State[]; initial: string } | undefined {
  let here = chart.states;
  let initial = chart.initial;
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
  const { chart, note } = read(of, time);
  if (!chart) return { rows: [], note };
  const here = level(chart, scope);
  if (!here) return { rows: [], note: `\`${scope}\` is no compound state of \`${of}\`: machine.designer.scope with an empty state shows the top` };
  const path = paths(chart.states, "", new Map());
  const active = chart.tried ? chart.tried.active : [];
  const nodes: Asked[] = here.states.map((one) => {
    const kind = active.includes(one.name) ? "active" : one.name === here.initial ? "initial" : one.parallel ? "parallel" : one.states ? "compound" : "";
    const label = one.plays ? `${one.name} · ${one.plays}` : one.name;
    return one.at ? { id: one.name, label, kind, at: one.at } : { id: one.name, label, kind };
  });
  const edges: Asked[] = [];
  chart.transitions.forEach((transition, index) => {
    if (transition.to === undefined) return; // it stays where it is: `machine.designer.sources` lists it
    const to = shownOf(path.get(transition.to) ?? "");
    const from = transition.from === "*" ? (scope === "" ? "*" : undefined) : shownOf(path.get(transition.from) ?? "");
    if (from === undefined || to === undefined) return;
    const label = transition.fade ? `${transition.taken} · ${fixed(transition.fade)} s` : transition.taken;
    edges.push({ id: `t${index}`, from, to, label });
  });
  // A transition from any state leaves a node of its own, which is not edited.
  if (edges.some((edge) => edge.from === "*")) nodes.unshift({ id: "*", label: "*", kind: "any", locked: true });
  const machine = chart.subject === "machine";
  return {
    rows: [
      {
        key: "machine",
        of,
        scope,
        time: rounded(time),
        length: chart.length,
        active,
        graph: { nodes, edges },
        machine,
        inputs: chart.inputs.length,
        plays: playing(chart).length,
      },
    ],
  };
});

// A machine's inputs with their values, each with what its button does; a behaviour's variables with their types (what
// its operations `set`).
operation("machine.designer.inputs", (asked: { of?: string; time?: number }) => {
  const { chart, note } = read(text(asked.of), seconds(asked.time));
  if (!chart) return { rows: [], note };
  const rows = chart.inputs.map((input) => {
    const row = { key: `input.${input.name}`, name: input.name, type: input.type };
    if (chart.subject === "behavior") return { ...row, value: 0, shown: input.type, fired: false, write: "" };
    const value = chart.tried && typeof chart.tried.inputs[input.name] === "number" ? chart.tried.inputs[input.name] : 0;
    const shown = input.type === "boolean" ? (value ? "true" : "false") : input.type === "trigger" ? "" : fixed(value);
    return { ...row, value, shown, fired: input.type === "trigger" && value !== 0, write: input.type === "trigger" ? "fire" : input.type === "boolean" ? "turn" : "set" };
  });
  return { rows };
});

// What each layer of a machine plays at the moment (a source a fade has not yet brought in, or has taken out, has no
// weight and is left out); what a behaviour does without leaving a state (its transitions with no `to`, which the graph
// has no edge for), of the states shown and what is inside them.
function playing(chart: Chart): Asked[] {
  if (chart.subject === "behavior") {
    const path = paths(chart.states, "", new Map());
    const rows: Asked[] = [];
    chart.transitions.forEach((transition, index) => {
      const from = path.get(transition.from) ?? "";
      if (transition.to !== undefined || (from !== scope && shownOf(from) === undefined)) return;
      const does = listed(transition.do).join("; ");
      rows.push({ key: `t${index}`, state: transition.from, source: "", shown: `${transition.from} ${transition.taken}${does === "" ? "" : `: ${does}`}` });
    });
    return rows;
  }
  return (chart.tried ? chart.tried.sources : [])
    .filter((source) => source.weight > 0)
    .map((source, index) => ({ key: `source${index}`, layer: source.layer, state: source.state, source: source.source, time: rounded(source.time), weight: rounded(source.weight) }));
}

operation("machine.designer.sources", (asked: { of?: string; time?: number }) => {
  const { chart, note } = read(text(asked.of), seconds(asked.time));
  return chart ? { rows: playing(chart) } : { rows: [], note };
});

// ── Editing ──

// A request of the subject's, and what takes it back; its refusal is the designer's, with what the subject said.
function made(asked: Asked): unknown {
  const answered = request(asked);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${asked.op} answered nothing`);
  return (answered.data as { undo?: unknown }).undo;
}

operation("machine.designer.edited", (asked: { of: string; what: string; item: string; graph: Graph }) => {
  const of = text(asked.of);
  if (of === "") throw new Error("`of` names the machine or the behaviour the graph shows: the area's `of`");
  const { chart, note } = read(of, 0);
  if (!chart) throw new Error(note);
  const { subject, at } = chart;
  const item = text(asked.item);
  const id = item.replace(/^(node|edge)\./, "");
  const graph: Graph = asked.graph ?? {};
  const stateAt = (name: string) => `${at}/states/${scope === "" ? name : `${scope}/${name}`}`;
  // The shown states' places, written together.
  const place = (names: string[]) => {
    const changed = names.map((name) => {
      const node = (graph.nodes ?? []).find((one) => one.id === name);
      if (!node || !node.at) throw new Error(`the graph has no placed node \`${name}\``);
      return { at: stateAt(name), property: "at", value: node.at };
    });
    const edits = changed.map((one) => ({ op: `${subject}.set`, node: one.at, property: one.property, value: one.value }));
    return { changed, undo: made({ op: `${subject}.edit`, edits }) };
  };
  const insert = (node: string, value: Asked) => ({ changed: [{ at: node, property: "insert", value }], undo: made({ op: `${subject}.insert`, node, value }) });
  switch (asked.what) {
    case "move_node": {
      // The first place written fixes the others where they are drawn: a state without one would be laid out apart
      // from the placed ones.
      const here = level(chart, scope);
      const unplaced = new Set((here ? here.states : []).filter((one) => !one.at).map((one) => one.name));
      return place([id, ...(graph.nodes ?? []).map((one) => one.id).filter((name) => name !== id && unplaced.has(name))]);
    }
    case "layout":
      return place((graph.nodes ?? []).map((one) => one.id).filter((name) => name !== "*"));
    case "add_node": {
      const node = (graph.nodes ?? []).find((one) => one.id === id);
      return insert(scope === "" ? `${at}/states` : `${at}/states/${scope}`, node && node.at ? { name: id, at: node.at } : { name: id });
    }
    case "connect": {
      const edge = (graph.edges ?? []).find((one) => one.id === id);
      if (!edge) throw new Error(`the graph has no edge \`${id}\``);
      const from = edge.from.split(".")[0];
      const to = edge.to.split(".")[0];
      if (from === "*" || to === "*") throw new Error("a transition from any state is written with its `from` left out (machine.insert): a drawn edge joins two states");
      // A drawn edge is a transition whose condition is then set in its properties: a machine's is taken once the state
      // it leaves has played (its length, else a second), a behaviour's on a tap.
      if (subject === "behavior") return insert(`${at}/transitions`, { from, on: "tap", to });
      const leaving = find(chart.states, from);
      return insert(`${at}/transitions`, { from, to, after: leaving && leaving.length ? leaving.length : 1 });
    }
    case "disconnect": {
      if (!/^t\d+$/.test(id)) throw new Error(`\`${item}\` is no transition this designer drew (edge.t<i>)`);
      const node = `${at}/transitions/${id.slice(1)}`;
      return { changed: [{ at: node, property: "remove", value: null }], undo: made({ op: `${subject}.remove`, node }) };
    }
    case "remove_node": {
      // The state and the transitions that name it or a state inside it, as one change: the transitions first, the last
      // of them first, so that what is left reads and each index is still its transition's.
      const path = paths(chart.states, "", new Map());
      const gone = scope === "" ? id : `${scope}/${id}`;
      const inside = (name: string | undefined) => {
        const where = path.get(name ?? "") ?? "";
        return where === gone || where.startsWith(`${gone}/`);
      };
      const naming = chart.transitions.map((transition, index) => (inside(transition.to) || inside(transition.from) ? index : -1)).filter((index) => index >= 0);
      const edits = [...naming.reverse().map((index) => `${at}/transitions/${index}`), stateAt(id)].map((node) => ({ op: `${subject}.remove`, node }));
      return { changed: [{ at: stateAt(id), property: "remove", value: null }], undo: made({ op: `${subject}.edit`, edits }) };
    }
    default:
      throw new Error(`\`${asked.what}\` is not an edit this designer writes (move_node, layout, add_node, connect, disconnect, remove_node): a state's name and a transition's condition are set in their properties`);
  }
});

// The live trial: a write at the moment, so the machine answers it from there on (a trial's writes are sorted by when,
// those at the same moment in the order written).
operation("machine.designer.input", (asked: { of: string; time: number; name: string; value?: number }) => {
  const of = text(asked.of);
  const time = seconds(asked.time);
  const name = text(asked.name);
  const { chart, note } = read(of, time);
  if (!chart) throw new Error(note);
  if (chart.subject === "behavior") throw new Error(`\`${of}\` is a canvas's behaviour, which has no trial: it is tried on a canvas that names it`);
  const input = chart.inputs.find((one) => one.name === name);
  if (!input) throw new Error(`\`${of}\` has no input \`${name}\`: its inputs are ${chart.inputs.map((one) => one.name).join(", ") || "none"}`);
  let write: Asked;
  if (input.type === "trigger") write = { at: time, fire: name };
  else if (input.type === "boolean") write = { at: time, set: name, value: !(chart.tried && chart.tried.inputs[name]) };
  else {
    if (typeof asked.value !== "number" || !Number.isFinite(asked.value)) throw new Error(`\`${name}\` is a number: give its \`value\``);
    write = { at: time, set: name, value: asked.value };
  }
  const node = `${chart.at}/trial`;
  return { write, changed: [{ at: node, property: "insert", value: write }], undo: made({ op: "machine.insert", node, value: write }) };
});

// What is chosen in the graph chosen in its subject: a state, a transition; nothing, the machine itself no more.
operation("machine.designer.choose", (asked: { of: string; item?: string }) => {
  const { chart, note } = read(text(asked.of), 0);
  if (!chart) throw new Error(note);
  const item = text(asked.item);
  const id = item.replace(/^(node|edge)\./, "");
  const at = item === "" || id === "*" ? [] : [item.startsWith("edge.") ? `${chart.at}/transitions/${id.slice(1)}` : `${chart.at}/states/${scope === "" ? id : `${scope}/${id}`}`];
  const answered = request({ op: "select", subject: chart.subject, at });
  if (answered.error) throw new Error(answered.error.text);
  return { chosen: at };
});

operation("machine.designer.scope", (asked: { state: string }) => {
  const given = text(asked.state);
  const before = scope;
  if (given === "") scope = "";
  else if (given.startsWith("node.")) scope = scope === "" ? given.slice(5) : `${scope}/${given.slice(5)}`;
  else scope = given;
  return { scope, undo: { op: "machine.designer.scope", state: before }, changed: [{ at: "scope", property: "state", value: scope }] };
});
