// Who magent is (D-208, D-310): read by the lint and the export; it lands at the root of meng-engine/magent.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "magent",
    display: "magent",
    summary: "The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas.",
    packages: "meng.agent",
    tier: "foundation",
    layer: 0,
    repository: "https://github.com/meng-engine/magent",
    // The kernel depends on mlibs (utils, json) and openas; its suite on mlibs.cts; its tool on mlibs.devtools.
    dependsOn: ["mlibs"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1): the kernel and its packages are of the base layer,
    // below every engine; its tool of the tools'.
    lint: {
        layers: { ".": "base", tools: "tools" },
        closures: [
            // the agent kernel: below every engine, knowing none of them (D-173)
            { package: "meng.agent", never: ["omui", "meng", "hanim", "sunrisepeak.hanim", "mrender", "gongfu"] },
        ],
    },
});
