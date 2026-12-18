// The facts the page draws, read from the repositories by `meng-system org` on 2026-12-18: do not edit.
// Each repository, lowest layer first: its layer, tier and sentence (its identity), its packages' own names, how
// many of its packages are stable, preview and experimental, and its closure checklist's ten items (p passed,
// o owed, e an exception, - not required; empty: not tracked).
export const updated = "2026-12-18";

export interface Repository {
  name: string;
  layer: number;
  tier: string;
  summary: string;
  parts: string[];
  labels: number[];
  closure: string;
}

export const repositories: Repository[] = [
  { name: "mlibs", layer: 0, tier: "foundation", summary: "Domain-free libraries, pure abstract interfaces and the general toolchain under every engine of the system.",
    parts: ["control", "agent", "build", "compose", "delivery", "dynamics", "geom", "image", "json", "project", "ts", "xdef", "math", "memory", "pipeline", "simulation", "unicode", "utils", "rhi", "shader", "i18n", "layout", "markdown", "text"],
    labels: [35, 5, 0], closure: "ppppepppop" },
  { name: "mpal", layer: 0, tier: "foundation", summary: "The services an operating system gives an application, as one contract on every platform.",
    parts: [],
    labels: [1, 1, 0], closure: "" },
  { name: "mrender", layer: 1, tier: "foundation", summary: "A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents.",
    parts: ["raster", "text", "graph", "cells", "display", "vector", "frame", "scene", "mesh", "particle", "asset", "effect", "tool"],
    labels: [13, 9, 0], closure: "ppppppppop" },
  { name: "hanim", layer: 2, tier: "foundation", summary: "A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.",
    parts: ["core", "timeline", "visual", "rhi", "studio", "skeleton"],
    labels: [6, 4, 0], closure: "ppppppppop" },
  { name: "omui", layer: 3, tier: "framework", summary: "A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.",
    parts: ["abi", "accessibility", "agent", "core", "sdk", "expr", "native", "player", "reflect", "semantic", "theme", "view", "viewdoc", "lang", "cli", "gen", "mcp", "build"],
    labels: [44, 7, 1], closure: "pppppepoop" },
  { name: "gongfu", layer: 3, tier: "engine", summary: "A deterministic, rollback-ready fighting-game framework whose characters are data.",
    parts: ["data", "present2d", "rules", "studio"],
    labels: [0, 0, 6], closure: "p--p-p---p" },
  { name: "oweb", layer: 4, tier: "framework", summary: "A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way.",
    parts: ["shell", "reader", "rules"],
    labels: [0, 5, 0], closure: "" },
  { name: "meng", layer: 4, tier: "engine", summary: "An agent-native game engine system in which people and agents develop and play as equals.",
    parts: ["dynamics", "cellular", "matter", "particles", "field", "audio", "video", "cli", "inspector", "audition", "world", "runtime", "playtest", "input", "ui", "nav"],
    labels: [2, 21, 4], closure: "pppppppoop" },
  { name: "mstudio", layer: 4, tier: "product", summary: "Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work.",
    parts: ["designer", "workspace", "cli", "devhost", "player"],
    labels: [2, 4, 1], closure: "" },
  { name: "showcase", layer: 5, tier: "product", summary: "Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks.",
    parts: ["fighting", "promo_video", "widget_breakout", "kiln", "quay"],
    labels: [3, 9, 5], closure: "" },
  { name: "site", layer: 5, tier: "product", summary: "The system's site: one page designed live by an agent, and the documents behind it.",
    parts: [],
    labels: [0, 2, 0], closure: "" },
];
