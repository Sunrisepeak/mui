// The formula designer's code: a formula is an object of a designed subject whose shape is a `formula` (hanim's
// documents, meng.agent.design@1). The designer reads its terms with `tree` and `props` (the object's source is its
// property `shape/formula/latex`, a term's own LaTeX its property `latex`), and writes through the properties' own
// writes: a term's LaTeX in place, or the object's whole source. A derivation is laid out with the domain's inserts: an object a step, and the program's morphs. Each answer's
// `undo` is the requests that take the change back. It keeps no state.
import { operation, request } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Property = { name: string; type: string; value: unknown; write?: Asked | string };
type Node_ = { address: string; kind: string; label: string; children: number };

const text = (value: unknown) => (typeof value === "string" ? value : "");

function asked(request_: Asked): Record<string, unknown> {
  const answered = request(request_);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(request_.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}

// A written request with its value put in: `{"$value":{}}`.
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

const subject_of = (asked_: { subject?: string }) => text(asked_.subject) || "document";
const nodes = (subject: string, at: string, depth = 1) => (asked({ op: "tree", subject, at, depth }).nodes as Node_[]) ?? [];
const props = (subject: string, at: string) => (asked({ op: "props", subject, at }).properties as Property[]) ?? [];
const property = (properties: Property[], name: string) => properties.find((one) => one.name === name);
const key_of = (address: string) => address.replace(/[^A-Za-z0-9_-]/g, "_");

// A formula object's source: its shape's LaTeX.
const source_property = "shape/formula/latex";

// The formula's source and the request that writes it.
function source_of(subject: string, at: string) {
  const latex = property(props(subject, at), source_property);
  if (!latex?.write) throw new Error(`\`${at}\` is no formula object (its property \`${source_property}\`): name one as formula.designer.formulas lists them`);
  return { latex: text(latex.value), write: latex.write };
}

operation("formula.designer.formulas", (asked_: { subject?: string; of?: string }) => {
  const subject = subject_of(asked_), of = text(asked_.of);
  if (of === "") return { rows: [] };
  const rows: Asked[] = [];
  for (const object of nodes(subject, `${of}/objects`)) {
    const latex = property(props(subject, object.address), source_property);
    if (!latex) continue;
    rows.push({ key: key_of(object.address), address: object.address, id: object.address.split("/").pop(), latex: text(latex.value), shown: `${object.address.split("/").pop()}: ${text(latex.value)}` });
  }
  return { rows };
});

// The source as it is written, a row for the view's box (a view's reads are asked `of` what its area shows).
operation("formula.designer.written", (asked_: { subject?: string; of?: string }) => {
  const subject = subject_of(asked_), of = text(asked_.of);
  if (of === "") return { rows: [] };
  return { rows: [{ key: "source", latex: source_of(subject, of).latex }] };
});

operation("formula.designer.terms", (asked_: { subject?: string; of?: string }) => {
  const subject = subject_of(asked_), at = text(asked_.of);
  if (at === "") return { rows: [] };
  const rows: Asked[] = [];
  // Depth first, in reading order: a term, then its terms.
  const visit = (address: string, depth: number) => {
    for (const term of nodes(subject, address)) {
      const properties = props(subject, term.address);
      const latex = text(property(properties, "latex")?.value);
      const kind = text(property(properties, "kind")?.value);
      rows.push({ key: key_of(term.address), term: term.address, address: term.address.slice(at.length + 1), kind, depth, latex, shown: `${"· ".repeat(depth)}${kind} · ${latex}` });
      if (term.children > 0) visit(term.address, depth + 1);
    }
  };
  visit(at, 0);
  return { rows };
});

operation("formula.designer.term", (asked_: { subject?: string; term: string; latex: string }) => {
  const subject = subject_of(asked_), term = text(asked_.term);
  const object = term.slice(0, term.lastIndexOf("/"));
  const before = source_of(subject, object);
  const written = property(props(subject, term), "latex");
  if (!written?.write) throw new Error(`\`${term}\` is no term of a formula (ask formula.designer.terms)`);
  asked(filled(written.write, text(asked_.latex)));
  const after = source_of(subject, object);
  return { latex: after.latex, changed: [{ at: term, property: "latex", value: asked_.latex }], undo: filled(before.write, before.latex) };
});

operation("formula.designer.source", (asked_: { subject?: string; at: string; latex: string }) => {
  const subject = subject_of(asked_), at = text(asked_.at);
  const before = source_of(subject, at);
  asked(filled(before.write, text(asked_.latex)));
  return { latex: source_of(subject, at).latex, changed: [{ at, property: "latex", value: asked_.latex }], undo: filled(before.write, before.latex) };
});

operation("formula.designer.preview", (asked_: { subject?: string; of: string; time?: number }) => {
  const shown = asked({ op: "preview", subject: subject_of(asked_), at: text(asked_.of), time: asked_.time ?? 0, bytes: false });
  return { hash: shown.hash, width: shown.width, height: shown.height, time: shown.time };
});

// A derivation in a hanim document, whose formulas each morph with one other (their terms are matched as a pair): each
// step's formula an object of its own (`<id>-<n>`, hidden: a morph's target), and from the second step on a copy of the
// step before (`<id>-<n>-from`), as small as a document's scale goes (a twentieth of a pixel) until, at the moment it
// takes over from what shows that step, the two swap sizes: the cut is between two identical pictures. (Scale, not
// opacity: a formula's ink is its terms', so it has no fill of its own to fade.) The program holds each step `hold`
// seconds, then morphs it into the next over `change` seconds: one sequence after what the program does. The objects
// and the sequence are one change of the document (document.edit): one check, one write, one undo.
operation("formula.designer.derive", (asked_: { subject?: string; at: string; steps: unknown; hold?: number; change?: number }) => {
  const subject = subject_of(asked_), at = text(asked_.at);
  const steps = Array.isArray(asked_.steps) ? asked_.steps.map(text).filter((one) => one !== "") : [];
  if (steps.length === 0) throw new Error("`steps` lists the derivation's steps after the formula, each its LaTeX: [\"2x = 4\", \"x = 2\"]");
  const document = at.slice(0, at.indexOf("/"));
  const id = at.split("/").pop() ?? "";
  const properties = props(subject, at);
  const value = (name: string) => property(properties, name)?.value;
  if (!property(properties, source_property)) throw new Error(`\`${at}\` is no formula object (its property \`${source_property}\`): name one as formula.designer.formulas lists them`);
  const first = text(value(source_property));
  const size = (value("shape") as { formula?: { size?: number } } | undefined)?.formula?.size ?? 48;
  const fill = text(value("fill")) || "#f2f2f7";
  const place = value("at") ?? [0, 0];
  // The document's objects and its program, in one reading.
  const read = nodes(subject, document, 2);
  const root = read.find((one) => one.kind === "step" && one.address === `${document}/program`);
  if (!root) throw new Error(`\`${document}\` has no program to lay the steps in`);
  const objects = read.filter((one) => one.kind === "object");
  const formulas = [first, ...steps];
  const target = (step: number) => `${id}-${step + 1}`;  // step 1 … n: its formula
  const copy = (step: number) => `${id}-${step}-from`;    // step 2 … n: a copy of the one before
  const made: string[] = [];
  for (let step = 1; step <= steps.length; ++step) made.push(target(step));
  for (let step = 2; step <= steps.length; ++step) made.push(copy(step));
  for (const one of made)
    if (objects.some((object) => object.address.endsWith(`/${one}`))) throw new Error(`\`${document}\` has an object \`${one}\` already: a derivation of \`${id}\` is there; take it back first`);
  const unseen = 1e-4;  // the least scale a document takes
  const object = (name: string, latex: string, extra: Asked) => ({ id: name, shape: { formula: { latex, size } }, fill, at: place, ...extra });
  // The objects and the sequence as one change of the document: one check, one write (document.edit).
  const edits: Asked[] = [];
  let added = objects.length;
  for (let step = 1; step <= steps.length; ++step) edits.push({ op: "document.insert", node: `${document}/objects`, index: added++, value: object(target(step), formulas[step], { hidden: true }) });
  for (let step = 2; step <= steps.length; ++step) edits.push({ op: "document.insert", node: `${document}/objects`, index: added++, value: object(copy(step), formulas[step - 1], { scale: unseen }) });
  const sized = (name: string, factor: number) => ({ do: "scale_to", object: name, to: factor, duration: 0 });
  const items: Asked[] = [];
  let shown = id;
  for (let step = 1; step <= steps.length; ++step) {
    items.push({ do: "wait", duration: asked_.hold ?? 0.6 });
    const moving = step > 1 ? copy(step) : id;
    if (step > 1) items.push({ do: "parallel", items: [sized(shown, unseen), sized(moving, 1)] });
    items.push({ do: "morph", object: moving, into: target(step), duration: asked_.change ?? 1 });
    shown = moving;
  }
  edits.push({ op: "document.insert", node: root.address, index: root.children, value: { do: "sequence", items } });
  asked({ op: "document.edit", edits });
  // Taken back as one change, the last first: the sequence, then the objects.
  const removals: Asked[] = [{ op: "document.remove", node: `${root.address}/${root.children}` }];
  for (const one of [...made].reverse()) removals.push({ op: "document.remove", node: `${document}/objects/${one}` });
  const undo: Asked[] = [{ op: "document.edit", edits: removals }];
  return { steps: steps.length, last: target(steps.length), objects: made, changed: [{ at: `${document}/program`, property: "insert", value: steps }], undo };
});
