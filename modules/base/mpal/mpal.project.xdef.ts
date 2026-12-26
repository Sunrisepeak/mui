// Who mpal is (D-208, D-310): read by the lint and the export; it lands at the root of meng-engine/mpal.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "mpal",
    display: "mpal",
    summary: "The services an operating system gives an application, as one contract on every platform.",
    packages: "mcpplibs.mpal",
    tier: "foundation",
    layer: 0,
    repository: "https://github.com/meng-engine/mpal",
    // Its tool (tools/devtools, mpal-devtools) is made on mlibs.devtools; the library itself depends on mcpplibs.os alone.
    dependsOn: ["mlibs"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1): the library is of the base layer (no UI; omui's
    // hosts use it), its tool of the tools'.
    lint: {
        layers: { ".": "base", tools: "tools" },
    },
});
