// Who Meng Studio is (D-208, D-294, D-310): Live Design's product — the designer and its adapters, the
// development host and player, its evaluations (design 2026-12-17 §3.3); read by the lint and the export; it
// lands at the root of meng-engine/mstudio.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "mstudio",
    display: "Meng Studio",
    summary: "People and agents design one project together, an application, an animation, a film or a world, and the work itself plays back and becomes a film.",
    packages: "mstudio",
    programs: ["mstudio", "mstudio-player", "mstudio-devhost"],
    tier: "product",
    layer: 4,
    repository: "https://github.com/meng-engine/mstudio",
    // meng: its worlds, designed and played in the editor (the built-in domain `meng.world`, meng.runtime's `World`).
    dependsOn: ["mlibs", "magent", "mrender", "hanim", "omui", "spec", "meng"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1): its packages, tools and examples each say how an
    // agent reaches what they hold (D-174).
    lint: {
        layers: { tools: "tools" },
        agentSurface: ["modules", "tools", "examples"],
        // The comparisons' other tools, each driven in its own language.
        scripts: [{ pattern: "tests/eval/film/exact/manim/*", kind: "competitor-runtime", why: "Manim Community's scenes are Python (eval exact)" },
                  { pattern: "tests/eval/film/exact/blender/*", kind: "competitor-runtime", why: "Blender's scenes are made in its own Python (eval exact)" }],
    },
});
