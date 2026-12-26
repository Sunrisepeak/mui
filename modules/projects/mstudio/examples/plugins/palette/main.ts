import { design, operation, request, state } from "mstudio/plugin";

type Colour = { name: string; value: string };
let colours: Colour[] = [
  { name: "ink", value: "#0f172a" },
  { name: "paper", value: "#f8fafc" },
  { name: "accent", value: "#ff7a3d" },
];
state(
  () => colours,
  (kept: Colour[]) => {
    colours = kept;
  },
);

const find = (name: string) => colours.findIndex((colour) => colour.name === name);

operation("palette.set", ({ name, value, index }: Colour & { index?: number }) => {
  if (!/^[a-z][a-z0-9-]*$/.test(name ?? "")) throw new Error(`\`${name}\` is no name: a word of lowercase letters, digits and '-'`);
  if (!/^#[0-9a-f]{6}$/i.test(value ?? "")) throw new Error(`\`${value}\` is no colour: #rrggbb`);
  const at = find(name);
  const undo = at < 0 ? { op: "palette.remove", name } : { op: "palette.set", name, value: colours[at].value };
  if (at < 0) colours.splice(index ?? colours.length, 0, { name, value });
  else colours[at] = { name, value };
  return { name, value, undo, changed: [{ at: name, property: at < 0 ? "" : "value", kind: at < 0 ? "insert" : "set", value }] };
});

operation("palette.remove", ({ name }: { name: string }) => {
  const at = find(name);
  if (at < 0) throw new Error(`no colour \`${name}\` here`);
  const [taken] = colours.splice(at, 1);
  return { name, undo: { op: "palette.set", ...taken, index: at }, changed: [{ at: name, kind: "remove" }] };
});

operation("palette.pairs", () => {
  const pairs = [];
  for (const ink of colours)
    for (const paper of colours) {
      if (ink.name === paper.name) continue;
      const answered = request({ op: "contrast.check", ink: ink.value, paper: paper.value });
      if (!answered.data) throw new Error(answered.error ? answered.error.text : "contrast answered nothing");
      pairs.push({ ink: ink.name, paper: paper.name, ...(answered.data as object) });
    }
  return { pairs };
});

design({
  children: (address: string) => (address === "" ? colours.map((colour) => ({ address: colour.name, kind: "colour", label: colour.name, children: 0 })) : []),
  properties: (address: string) => {
    const at = find(address);
    if (at < 0) throw new Error(`no colour \`${address}\` here`);
    return [{ name: "value", type: "color", value: colours[at].value, write: { op: "palette.set", name: address, value: { $value: {} } } }];
  },
  kinds: () => [{ kind: "colour", summary: "A named colour", remove: { op: "palette.remove", name: { $address: {} } } }],
});
