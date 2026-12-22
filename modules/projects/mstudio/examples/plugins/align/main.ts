import { operation, request } from "mstudio/plugin";

type Asked = { of?: string; nodes?: string[]; subject?: string };
type Box = { address: string; label: string; box: [number, number, number, number]; moves: [string, string] | null };
type Write = { op: string } & Record<string, unknown>;

function asked(what: Record<string, unknown>): Record<string, unknown> {
  const answered = request(what);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(what.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}
const round = (value: number) => Math.round(value * 1000) / 1000 + 0;

// The nodes named, or those the person at the window holds selected, with where the picture draws them.
function boxes({ of, nodes, subject = "document" }: Asked): Box[] {
  const wanted = nodes && nodes.length > 0 ? nodes : ((asked({ op: "workbench.selection.get", participant: "person:you" }).addresses as string[]) ?? []);
  if (wanted.length === 0) return [];
  const picture = of && of !== "" ? of.split("/")[0] : wanted[0].split("/")[0];
  const drawn = asked({ op: "space", subject, of: picture }).boxes as Box[];
  return drawn.filter((one) => wanted.includes(one.address));
}

// The writes that move a box by an amount: a number property, or a component of a vector one (`at/0`).
function moved(subject: string, one: Box, by: [number, number]): Write[] {
  if (!one.moves) throw new Error(`\`${one.address}\` is not moved by hand`);
  const properties = asked({ op: "props", subject, at: one.address }).properties as { name: string; value: unknown; write: Write | null }[];
  const values = new Map<string, unknown>();
  one.moves.forEach((path, axis) => {
    if (by[axis] === 0) return;
    const [name, part] = path.split("/");
    const property = properties.find((each) => each.name === name);
    if (!property?.write) throw new Error(`\`${one.address}\`'s ${name} is not written here`);
    const now = values.has(name) ? values.get(name) : property.value;
    if (part === undefined) values.set(name, round((now as number) + by[axis]));
    else values.set(name, (now as number[]).map((each, index) => (index === Number(part) ? round(each + by[axis]) : each)));
  });
  return [...values].map(([name, value]) => JSON.parse(JSON.stringify(properties.find((each) => each.name === name)!.write).replace('{"$value":{}}', JSON.stringify(value))) as Write);
}

// A gesture: its writes one after another, one change to whoever asked, its `undo` all of theirs in reverse; one refused
// takes back those before it.
function gesture(subject: string, moves: [Box, [number, number]][]) {
  const undo: Record<string, unknown>[] = [];
  try {
    for (const [one, by] of moves) for (const write of moved(subject, one, by)) undo.unshift(asked(write).undo as Record<string, unknown>);
  } catch (error) {
    for (const back of undo) request(back);
    throw error;
  }
  return { moved: moves.filter(([, by]) => by[0] !== 0 || by[1] !== 0).length, undo, changed: moves.map(([one]) => ({ at: one.address, kind: "move" })) };
}

operation("align.boxes", (what: Asked) => ({
  rows: boxes(what).map((one) => ({ key: one.address.replace(/[^A-Za-z0-9_-]/g, "_"), at: one.address, shown: `${one.label} · ${one.box.map((each) => Math.round(each)).join(", ")}` })),
}));

operation("align.to", (what: Asked & { edge: string }) => {
  const held = boxes(what);
  if (held.length < 2) throw new Error("line up two nodes or more: select them, or name them in `nodes`");
  const axis = ["left", "center", "right"].includes(what.edge) ? 0 : 1;
  const share = { left: 0, center: 0.5, right: 1, top: 0, middle: 0.5, bottom: 1 }[what.edge]!;
  const start = Math.min(...held.map((one) => one.box[axis])), end = Math.max(...held.map((one) => one.box[axis] + one.box[axis + 2]));
  const line = start + (end - start) * share;
  return gesture(what.subject ?? "document", held.map((one) => {
    const by = round(line - (one.box[axis] + one.box[axis + 2] * share));
    return [one, axis === 0 ? [by, 0] : [0, by]];
  }));
});

operation("align.spread", (what: Asked & { along: string }) => {
  const axis = what.along === "y" ? 1 : 0;
  const held = boxes(what).sort((one, other) => one.box[axis] - other.box[axis]);
  if (held.length < 3) throw new Error("spread three nodes or more: the first and the last stay");
  const last = held[held.length - 1];
  const room = last.box[axis] + last.box[axis + 2] - held[0].box[axis] - held.reduce((sum, one) => sum + one.box[axis + 2], 0);
  const gap = room / (held.length - 1);
  let at = held[0].box[axis];
  return gesture(what.subject ?? "document", held.map((one) => {
    const by = round(at - one.box[axis]);
    at += one.box[axis + 2] + gap;
    return [one, axis === 0 ? [by, 0] : [0, by]];
  }));
});
