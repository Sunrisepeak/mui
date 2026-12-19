// Who gongfu is (D-208): read by the lint (the projects' order) and the rename command.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "gongfu",
    display: "gongfu",
    summary: "A deterministic, rollback-ready fighting-game framework whose characters are data.",
    packages: "gongfu",
    programs: ["gongfu-studio"],
    tier: "engine",
    layer: 3,
    repository: "https://github.com/meng-engine/gongfu",
    dependsOn: ["mlibs", "magent", "mrender", "hanim", "gongfu.core"],
    parts: [
        // Its core alone (the standard library; mlibs for its tests): a fixture the game layer's tests may take.
        { path: "modules/gongfu", name: "gongfu.core", exact: true, dependsOn: ["mlibs"] },
    ],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        // Its core depends on the standard library alone, so that it can leave unchanged; the rest on no UI (D-82).
        layers: { modules: "gongfu", tools: "tools", "tools/studio": "gongfu" },
        exactLayers: { "modules/gongfu": "gongfu.core" },
        agentSurface: ["modules", "tools"],
        owed: { "modules/gongfu": "after M6.2: a match on meng.runtime as a subject (its studio's tool is declared)" },
    },
});
