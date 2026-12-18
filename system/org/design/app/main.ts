// meng's architecture and progress, two boards for the organisation's page: the layers, each repository a card in
// its layer, the standards every layer speaks and the one tree under it all; then each repository's state — its
// packages' labels and its closure checklist. Designed in Meng Studio (design/architecture.replay.xdef.json); the
// facts are app/progress.ts, written from the repositories (`meng-system org`).
import { signal, eq, when, row, column, stack, text, path, segmented, mount } from "openmui";
import { updated, repositories } from "./progress";

const paper = "#faf9f6";
const ink = "#1e1b4b";
const muted = "#64748b";
const hairline = "#e2e8f0";
const tiers: { [tier: string]: { name: string; color: string; tint: string } } = {
  foundation: { name: "foundation", color: "#475569", tint: "#f1f5f9" },
  framework: { name: "framework", color: "#4f46e5", tint: "#eef2ff" },
  engine: { name: "engine", color: "#c2410c", tint: "#fff7ed" },
  product: { name: "product", color: "#047857", tint: "#ecfdf5" },
};
const labels = [
  { name: "stable", color: "#15803d" },
  { name: "preview", color: "#2563eb" },
  { name: "experimental", color: "#d97706" },
];
const owed = "#cbd5e1";
const items = ["definition and features", "API review", "errors", "agent surface", "ops and skill", "tests", "benchmarks",
  "side by side", "independent use", "known limitations"];

// ── the architecture: the layers, highest first ──
// The cards of a layer share its row: 740 of the board's width beside the layer's number.
const card = (repository: typeof repositories[number], width: number) => {
  const tier = tiers[repository.tier];
  const shown = repository.parts.slice(0, 9).join(" · ") + (repository.parts.length > 9 ? ` · +${repository.parts.length - 9}` : "");
  return column({ id: `card-${repository.name}`, label: repository.name, width, gap: 6, padding: 14, radius: 14,
                  background: tier.tint, borderColor: tier.color, borderWidth: 1.5 }, [
    text({ id: `name-${repository.name}`, style: "heading", color: tier.color, text: repository.name }),
    text({ style: "caption", color: ink, wrap: true, text: repository.summary }),
    text({ style: "caption", color: muted, wrap: true, text: shown }),
  ]);
};

const layer = (number: number) => {
  const here = repositories.filter((repository) => repository.layer === number);
  const kinds = here.map((repository) => repository.tier).filter((tier, at, all) => all.indexOf(tier) === at);
  return row({ id: `layer-${number}`, gap: 12, alignItems: "stretch" }, [
    column({ width: 96, gap: 2, justify: "center" }, [
      text({ style: "title", color: kinds.length === 1 ? tiers[kinds[0]].color : ink, text: `L${number}` }),
      text({ style: "caption", color: muted, wrap: true, text: kinds.join(" · ") }),
    ]),
    ...here.map((repository) => card(repository, Math.floor((740 - 12 * (here.length - 1)) / here.length))),
  ]);
};

// Only downward: a line the layers' height, its head at the bottom.
const downward = column({ id: "downward", width: 22, alignItems: "center", label: "a repository depends only on the layers below it" }, [
  stack({ width: 2, grow: 1, background: muted }),
  path({ d: "M2 2L11 13L20 2", stroke: muted, strokeWidth: 2, viewBox: "0 0 22 15", width: 22, height: 15 }),
]);

const layered = row({ id: "layers", gap: 10, grow: 1, alignItems: "stretch" }, [
  column({ gap: 12, grow: 1 }, [5, 4, 3, 2, 1, 0].map(layer)),
  downward,
]);

const standard = (name: string, says: string, parts: string) =>
  column({ id: `standard-${name}`, gap: 6, padding: 14, radius: 14, background: "#ffffff", borderColor: ink, borderWidth: 1.5 }, [
    text({ style: "heading", color: ink, text: name }),
    text({ style: "caption", color: ink, wrap: true, text: says }),
    text({ style: "caption", color: muted, wrap: true, text: parts }),
  ]);

const standards = column({ id: "standards", width: 230, gap: 12 }, [
  text({ style: "label", color: muted, text: "Every layer follows" }),
  standard("openmui", "The UI specification: views, components' contracts, the C ABI.", "view · contract · native · define"),
  standard("openas", "The agent protocol: who acts, what an act changes, who allowed it.", "actor · effect · envelope · authority"),
  column({ id: "primitives", gap: 6, padding: 14, radius: 14, background: "#ffffff", borderColor: hairline, borderWidth: 1 }, [
    text({ style: "label", color: ink, text: "Each engine, for an agent" }),
    text({ style: "caption", color: muted, wrap: true, text: "state · observation · control · time · causality · identity and authority" }),
  ]),
  column({ id: "kinds", gap: 8, padding: 14, radius: 14, background: "#ffffff", borderColor: hairline, borderWidth: 1 }, [
    text({ style: "label", color: ink, text: "Kinds" }),
    ...Object.keys(tiers).map((kind) => row({ gap: 8, alignItems: "center" }, [
      stack({ width: 12, height: 12, radius: 4, background: tiers[kind].tint, borderColor: tiers[kind].color, borderWidth: 1.5 }),
      text({ style: "caption", color: muted, text: kind }),
    ])),
  ]),
]);

const view = (name: string, owner: string) =>
  column({ id: `view-${name}`, width: 160, gap: 2, padding: 10, radius: 10, background: "#ffffff", alignItems: "center" }, [
    text({ style: "label", color: ink, text: name }),
    text({ style: "caption", color: muted, text: owner }),
  ]);

const core = row({ id: "core", gap: 10, padding: 14, radius: 14, background: ink, alignItems: "center" }, [
  column({ width: 190, gap: 2 }, [
    text({ style: "heading", color: "#ffffff", text: "One semantic tree" }),
    text({ style: "caption", color: "#c7d2fe", text: "many renderings of it" }),
  ]),
  view("pixels", "mrender"),
  view("motion", "hanim"),
  view("accessibility", "omui"),
  view("agents", "openas"),
  view("tests", "mtest · CTS"),
]);

const architectureHead = column({ gap: 4 }, [
  text({ id: "title", role: "heading", level: 1, style: "display", color: ink, text: "meng" }),
  text({ style: "body", color: muted, wrap: true,
         text: "An agent-native engine system: people and agents develop and play as equals. Each repository uses only the layers below it." }),
]);

const board = (id: string, label: string, parts: any[]) =>
  column({ id, label, width: 1200, gap: 18, padding: 36, background: paper }, parts);

const architecture = board("architecture", "meng's architecture and layers", [architectureHead, row({ gap: 18, alignItems: "stretch" }, [layered, standards]), core]);

// ── the progress: each repository, lowest first ──
const bar = (counts: number[]) => {
  const total = counts.reduce((sum, count) => sum + count, 0);
  const width = 240;
  return row({ width, height: 14, radius: 7, background: hairline, clip: true }, counts.map((count, at) =>
    stack({ width: total === 0 ? 0 : Math.round((width * count) / total), height: 14, background: labels[at].color })));
};

const cell = (mark: string, at: number) =>
  stack({ width: 18, height: 18, radius: 5, label: `${items[at]}: ${mark === "p" ? "passed" : mark === "o" ? "owed" : mark === "e" ? "an exception" : "not required"}`,
          background: mark === "p" ? labels[0].color : mark === "e" ? "#94a3b8" : "#ffffff",
          borderColor: mark === "o" ? owed : mark === "-" ? hairline : "transparent", borderWidth: mark === "o" ? 2 : 1 });

const progressRow = (repository: typeof repositories[number]) => {
  const tier = tiers[repository.tier];
  const required = repository.closure.split("").filter((mark) => mark !== "-").length;
  const passed = repository.closure.split("").filter((mark) => mark === "p" || mark === "e").length;
  const packages = repository.labels.reduce((sum, count) => sum + count, 0);
  return row({ id: `progress-${repository.name}`, label: repository.name, gap: 16, alignItems: "center", paddingY: 6 }, [
    row({ width: 150, gap: 8, alignItems: "center" }, [
      stack({ width: 10, height: 10, radius: 5, background: tier.color }),
      text({ style: "label", color: ink, text: repository.name }),
    ]),
    bar(repository.labels),
    text({ width: 300, style: "caption", color: muted,
           text: `${packages}: ${repository.labels.map((count, at) => `${count} ${labels[at].name}`).filter((said) => !said.startsWith("0 ")).join(" · ")}` }),
    repository.closure === ""
      ? text({ width: 240, style: "caption", color: muted, text: "closure: not tracked yet" })
      : row({ width: 240, gap: 5 }, repository.closure.split("").map(cell)),
    text({ style: "label", color: ink, text: repository.closure === "" ? "" : `${passed} / ${required}` }),
  ]);
};

const legendItem = (color: string, said: string, hollow = false) =>
  row({ gap: 6, alignItems: "center" }, [
    stack({ width: 12, height: 12, radius: 3, background: hollow ? "#ffffff" : color, borderColor: hollow ? color : "transparent", borderWidth: 2 }),
    text({ style: "caption", color: muted, text: said }),
  ]);

const legend = row({ id: "legend", gap: 18, wrap: true }, [
  ...labels.map((label) => legendItem(label.color, `${label.name} package`)),
  legendItem(labels[0].color, "closure item passed"),
  legendItem(owed, "owed", true),
  legendItem("#94a3b8", "an exception, said"),
]);

const progressHead = column({ gap: 4 }, [
  text({ id: "progress-title", role: "heading", level: 2, style: "title", color: ink, text: "Progress" }),
  text({ style: "body", color: muted, wrap: true,
         text: "Each repository's packages by label, and its closure checklist: the ten items a stable or preview project passes." }),
]);

const columnsHead = row({ id: "columns", gap: 16, paddingY: 4 }, [
  text({ width: 150, style: "caption", color: muted, text: "repository" }),
  text({ width: 240, style: "caption", color: muted, text: "packages by label" }),
  text({ width: 300, style: "caption", color: muted, text: "how many" }),
  text({ width: 240, style: "caption", color: muted, text: "closure checklist, items 1–10" }),
  text({ style: "caption", color: muted, text: "passed" }),
]);
const rows = column({ id: "rows", gap: 2 }, [columnsHead, ...repositories.map(progressRow)]);
const dated = text({ id: "dated", style: "caption", color: muted, text: `Read from the repositories on ${updated}.` });

const progress = board("progress", "meng's progress", [progressHead, rows, legend, dated]);

// One board at a time, the window's size; the page shows both, each a picture of its own.
const shown = signal("architecture", "org.board");
const boards = row({ id: "switch", paddingX: 36, paddingTop: 14, background: paper }, [
  segmented({ id: "board", options: ["architecture", "progress"], labels: ["Architecture", "Progress"], value: shown, label: "Board" }),
]);

mount("main", column({ background: paper }, [boards, when(eq(shown, "architecture"), [architecture], [progress])]));
