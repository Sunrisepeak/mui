// ME · Meng Engine: its architecture and its progress, two boards for the organisation's page. The architecture is
// the engine's five layers — each part a block with the technique it stands on, the relations between them drawn —
// beside the standards and the agent's primitives every part keeps; the progress is each repository's packages by
// label and its closure checklist. Designed in Meng Studio (design/architecture.replay.xdef.json); the facts are
// app/progress.ts, written from the repositories (`meng-system org`).
import { signal, eq, when, row, column, stack, text, path, segmented, mount } from "openmui";
import { updated, repositories } from "./progress";

const paper = "#faf9f6";
const ink = "#1e1b4b";
const muted = "#64748b";
const hairline = "#e2e8f0";
const band = "#f3f2ee";
const kinds: { [kind: string]: string } = { foundation: "#475569", framework: "#4f46e5", engine: "#c2410c", product: "#047857" };
const labels = [
  { name: "stable", color: "#15803d" },
  { name: "preview", color: "#2563eb" },
  { name: "experimental", color: "#d97706" },
];
const owed = "#cbd5e1";
const items = ["definition and features", "API review", "errors", "agent surface", "ops and skill", "tests", "benchmarks",
  "side by side", "independent use", "known limitations"];

// ── the architecture: the engine's layers, highest first, on one plane of 820 × 640 ──
const plane = { width: 820, height: 640 };
const bandHeight = 104;
const bandGap = 30;
const top = (layer: number) => (4 - layer) * (bandHeight + bandGap);  // layer 4 (works) at the top, 0 at the bottom
const layers = [
  { at: 4, name: "Works" },
  { at: 3, name: "Products · game" },
  { at: 2, name: "UI" },
  { at: 1, name: "Kernels" },
  { at: 0, name: "Foundation" },
];

// A part: its name, the technique it stands on, a few of its modules; where it sits on its layer.
const parts = [
  { id: "site", layer: 4, x: 0, w: 268, kind: "product", name: "site", key: "designed live by an agent", has: "page · documents" },
  { id: "showcase", layer: 4, x: 280, w: 540, kind: "product", name: "showcase", key: "real tools, each shot replays exactly", has: "Kiln · Quay · Glade · Swarm · Fighting · bench" },
  { id: "mstudio", layer: 3, x: 0, w: 190, kind: "product", name: "mstudio", key: "the app is its own designer", has: "Live Design · variants · film" },
  { id: "oweb", layer: 3, x: 202, w: 190, kind: "framework", name: "oweb", key: "one tree → a site", has: "shell · reader · rules" },
  { id: "gongfu", layer: 3, x: 404, w: 156, kind: "engine", name: "gongfu", key: "rollback; data-driven", has: "rules · data" },
  { id: "game", layer: 3, x: 572, w: 248, kind: "engine", name: "meng · game core", key: "deterministic, replayable play", has: "world · runtime · nav · playtest" },
  { id: "omui", layer: 2, x: 0, w: 600, kind: "framework", name: "omui", key: "one semantic tree → pixels · accessibility · agents · tests", has: "view · semantic · host · agent endpoint · components · TS" },
  { id: "bridge", layer: 2, x: 612, w: 150, kind: "engine", name: "meng.ui", key: "the one bridge", has: "engine ↔ UI" },
  { id: "mrender", layer: 1, x: 0, w: 250, kind: "foundation", name: "mrender", key: "CPU ≡ GPU, one source", has: "graph · vector · mesh · particle · Web" },
  { id: "hanim", layer: 1, x: 262, w: 250, kind: "foundation", name: "hanim", key: "motion as a function of time", has: "curves · channels · timelines" },
  { id: "kernel", layer: 1, x: 524, w: 296, kind: "engine", name: "meng · kernel", key: "laws over properties; the world is a value", has: "matter · dynamics · field · audio · video" },
  { id: "mlibs", layer: 0, x: 0, w: 640, kind: "foundation", name: "mlibs", key: "the agent kernel; data as TypeScript; one CTS", has: "math · geom · rhi · shader · text · json · xdef · agent" },
  { id: "mpal", layer: 0, x: 652, w: 168, kind: "foundation", name: "mpal", key: "OS services by purpose", has: "notify · pick · launch" },
];

// What uses what, by the parts' ids: a straight vertical line inside where the two blocks overlap across (at `at`, a
// fraction of that overlap: 0.5, its middle, unless said), from the user's bottom edge to the used part's top, its
// head along it; the word beside it in the first gap. Derived from the blocks, so a moved block moves its lines.
const uses = [
  { from: "site", to: "mstudio", say: "designer" },
  { from: "site", to: "oweb", say: "pages" },
  { from: "showcase", to: "game", say: "built on" },
  { from: "mstudio", to: "omui", say: "designs" },
  { from: "oweb", to: "omui", say: "renders" },
  { from: "game", to: "bridge", say: "UI", at: 0.35 },
  { from: "game", to: "kernel", say: "simulation", at: 0.88, left: true },
  { from: "omui", to: "mrender", say: "pixels" },
  { from: "omui", to: "hanim", say: "motion" },
  { from: "bridge", to: "kernel", say: "state" },
  { from: "mrender", to: "mlibs", say: "" },
  { from: "hanim", to: "mlibs", say: "" },
  { from: "kernel", to: "mlibs", say: "" },
];
const part = (id: string) => parts.find((one) => one.id === id)!;
const line = (use: typeof uses[number]) => {
  const from = part(use.from), to = part(use.to);
  const left = Math.max(from.x, to.x), right = Math.min(from.x + from.w, to.x + to.w);
  const x = Math.round(left + (right - left) * ("at" in use ? use.at! : 0.5));
  return { x, y0: top(from.layer) + bandHeight - 8, y1: top(to.layer) + 8, gapTop: top(from.layer) + bandHeight - 8 };
};

const block = (part: typeof parts[number]) =>
  column({ id: part.id, label: part.name, position: "absolute", left: part.x, top: top(part.layer) + 8, width: part.w, height: bandHeight - 16,
           gap: 3, paddingX: 12, paddingY: 9, radius: 10, background: "#ffffff", borderColor: hairline, borderWidth: 1 }, [
    row({ gap: 7, alignItems: "center" }, [
      stack({ width: 8, height: 8, radius: 4, background: kinds[part.kind] }),
      text({ style: "label", color: ink, text: part.name }),
    ]),
    text({ style: "caption", color: kinds[part.kind], maxLines: 1, text: part.key }),
    text({ style: "caption", color: muted, maxLines: 1, text: part.has }),
  ]);

// The lines (stroked) stop where their heads begin; the heads (filled) end on the used part's edge.
const head = 7;
const shafts = uses.map((use) => {
  const at = line(use);
  return `M${at.x} ${at.y0}L${at.x} ${at.y1 - head}`;
}).join("");
const heads = uses.map((use) => {
  const at = line(use);
  return `M${at.x - 4} ${at.y1 - head}L${at.x + 4} ${at.y1 - head}L${at.x} ${at.y1}Z`;
}).join("");

// Each relation's word beside its line, in the middle of the first gap (to its left where the line runs at the
// plane's edge).
const gap = bandGap + 16;  // from a block's bottom to the next block's top
const words = uses.filter((use) => use.say !== "").map((use) => {
  const at = line(use);
  const y = at.gapTop + gap / 2 - 8;
  return "left" in use
    ? text({ position: "absolute", right: plane.width - at.x + 6, top: y, style: "caption", color: muted, text: use.say })
    : text({ position: "absolute", left: at.x + 6, top: y, style: "caption", color: muted, text: use.say });
});

const plan = stack({ id: "plan", width: plane.width, height: plane.height }, [
  ...layers.map((layer) => stack({ position: "absolute", left: -8, top: top(layer.at), width: plane.width + 16, height: bandHeight, radius: 14, background: band })),
  path({ id: "uses", d: shafts, stroke: "#94a3b8", strokeWidth: 1.5, viewBox: `0 0 ${plane.width} ${plane.height}`, width: plane.width, height: plane.height,
         position: "absolute", left: 0, top: 0, label: "what each part uses, downward only" }),
  path({ id: "heads", d: heads, fill: "#94a3b8", viewBox: `0 0 ${plane.width} ${plane.height}`, width: plane.width, height: plane.height,
         position: "absolute", left: 0, top: 0 }),
  ...parts.map(block),
  ...words,
]);

const names = column({ width: 88, height: plane.height, gap: bandGap }, layers.map((layer) =>
  column({ height: bandHeight, justify: "center", gap: 2 }, [
    text({ style: "label", color: ink, text: layer.name }),
    text({ style: "caption", color: muted, text: `layer ${layer.at}` }),
  ])));

// Each box as tall as what it holds; the kinds' legend at the foot, level with the foundation's band.
const rail = column({ id: "rail", width: 152, height: plane.height, gap: 10, justify: "space_between" }, [
  column({ id: "standards", gap: 8, padding: 12, radius: 10, background: ink }, [
    text({ style: "caption", color: "#c7d2fe", text: "every part speaks" }),
    text({ style: "label", color: "#ffffff", text: "openmui" }),
    text({ style: "caption", color: "#e0e7ff", wrap: true, text: "views · contracts · ABI" }),
    text({ style: "label", color: "#ffffff", text: "openas" }),
    text({ style: "caption", color: "#e0e7ff", wrap: true, text: "actors · effects · authority" }),
  ]),
  column({ id: "agent", gap: 6, padding: 12, radius: 10, background: "#ffffff", borderColor: hairline, borderWidth: 1 }, [
    text({ style: "label", color: ink, wrap: true, text: "Each part, for an agent" }),
    ...["state", "observation", "control", "time", "causality", "identity"].map((primitive) =>
      row({ gap: 8, alignItems: "center" }, [
        stack({ width: 6, height: 6, radius: 3, background: kinds.framework }),
        text({ style: "caption", color: muted, text: primitive }),
      ])),
  ]),
  column({ id: "kinds", gap: 6, padding: 12, radius: 10, background: "#ffffff", borderColor: hairline, borderWidth: 1 }, [
    ...Object.keys(kinds).map((kind) => row({ gap: 8, alignItems: "center" }, [
      stack({ width: 8, height: 8, radius: 4, background: kinds[kind] }),
      text({ style: "caption", color: muted, text: kind }),
    ])),
  ]),
]);

const tree = row({ id: "core", gap: 14, paddingX: 18, paddingY: 12, radius: 12, background: ink, alignItems: "center" }, [
  text({ style: "label", color: "#ffffff", text: "One semantic tree, many renderings" }),
  text({ style: "caption", color: "#c7d2fe", text: "pixels · motion · accessibility · agents · tests — and the same tree is what an agent reads and operates" }),
]);

const architectureHead = row({ alignItems: "end", gap: 14 }, [
  text({ id: "title", role: "heading", level: 1, style: "display", color: ink, text: "ME · Meng Engine" }),
  text({ style: "body", color: muted, paddingBottom: 6, text: "architecture" }),
]);

const board = (id: string, label: string, parts: any[]) =>
  column({ id, label, width: 1200, gap: 22, padding: 40, background: paper }, parts);

const architecture = board("architecture", "Meng Engine's architecture", [architectureHead, row({ gap: 20 }, [names, plan, rail]), tree]);

// ── the progress: each repository, lowest first ──
const bar = (counts: number[]) => {
  const total = counts.reduce((sum, count) => sum + count, 0);
  const width = 240;
  return row({ width, height: 12, radius: 6, background: hairline, clip: true }, counts.map((count, at) =>
    stack({ width: total === 0 ? 0 : Math.round((width * count) / total), height: 12, background: labels[at].color })));
};

const cell = (mark: string, at: number) =>
  stack({ width: 16, height: 16, radius: 4, label: `${items[at]}: ${mark === "p" ? "passed" : mark === "o" ? "owed" : mark === "e" ? "an exception" : "not required"}`,
          background: mark === "p" ? labels[0].color : mark === "e" ? "#94a3b8" : "#ffffff",
          borderColor: mark === "o" ? owed : mark === "-" ? hairline : "transparent", borderWidth: mark === "o" ? 2 : 1 });

const progressRow = (repository: typeof repositories[number]) => {
  const required = repository.closure.split("").filter((mark) => mark !== "-").length;
  const passed = repository.closure.split("").filter((mark) => mark === "p" || mark === "e").length;
  const packages = repository.labels.reduce((sum, count) => sum + count, 0);
  return row({ id: `progress-${repository.name}`, label: repository.name, gap: 16, alignItems: "center", paddingY: 5 }, [
    row({ width: 130, gap: 8, alignItems: "center" }, [
      stack({ width: 8, height: 8, radius: 4, background: kinds[repository.tier] }),
      text({ style: "label", color: ink, text: repository.name }),
    ]),
    bar(repository.labels),
    text({ width: 300, style: "caption", color: muted,
           text: `${packages}: ${repository.labels.map((count, at) => `${count} ${labels[at].name}`).filter((said) => !said.startsWith("0 ")).join(" · ")}` }),
    repository.closure === ""
      ? text({ width: 214, style: "caption", color: muted, text: "closure: not tracked yet" })
      : row({ width: 214, gap: 4 }, repository.closure.split("").map(cell)),
    text({ style: "label", color: ink, text: repository.closure === "" ? "" : `${passed} / ${required}` }),
  ]);
};

const legendItem = (color: string, said: string, hollow = false) =>
  row({ gap: 6, alignItems: "center" }, [
    stack({ width: 10, height: 10, radius: 3, background: hollow ? "#ffffff" : color, borderColor: hollow ? color : "transparent", borderWidth: 2 }),
    text({ style: "caption", color: muted, text: said }),
  ]);

const legend = row({ id: "legend", gap: 18, wrap: true }, [
  ...labels.map((label) => legendItem(label.color, `${label.name} package`)),
  legendItem(labels[0].color, "closure item passed"),
  legendItem(owed, "owed", true),
  legendItem("#94a3b8", "an exception, said"),
]);

const progressHead = row({ alignItems: "end", gap: 14 }, [
  text({ id: "progress-title", role: "heading", level: 2, style: "title", color: ink, text: "Progress" }),
  text({ style: "body", color: muted, paddingBottom: 3, text: `each repository's packages by label, and its closure checklist · ${updated}` }),
]);

const columnsHead = row({ id: "columns", gap: 16, paddingY: 2 }, [
  text({ width: 130, style: "caption", color: muted, text: "repository" }),
  text({ width: 240, style: "caption", color: muted, text: "packages by label" }),
  text({ width: 300, style: "caption", color: muted, text: "how many" }),
  text({ width: 214, style: "caption", color: muted, text: "closure checklist, items 1–10" }),
  text({ style: "caption", color: muted, text: "passed" }),
]);
const rows = column({ id: "rows", gap: 1 }, [columnsHead, ...repositories.map(progressRow)]);

const progress = board("progress", "Meng Engine's progress", [progressHead, rows, legend]);

// One board at a time, the window's size; the page shows both, each a picture of its own.
const shown = signal("architecture", "org.board");
const boards = row({ id: "switch", paddingX: 40, paddingTop: 14, background: paper }, [
  segmented({ id: "board", options: ["architecture", "progress"], labels: ["Architecture", "Progress"], value: shown, label: "Board" }),
]);

mount("main", column({ background: paper }, [boards, when(eq(shown, "architecture"), [architecture], [progress])]));