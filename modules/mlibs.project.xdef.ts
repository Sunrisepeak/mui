// Who mlibs is (D-208, D-310): read by the lint (the projects' and the repositories' order) and the export; it
// lands at the root of meng-engine/mlibs.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "mlibs",
    display: "mlibs",
    summary: "Domain-free libraries, pure abstract interfaces and the general toolchain under every engine of the system.",
    packages: "mlibs",
    tier: "foundation",
    layer: 0,
    repository: "https://github.com/meng-engine/mlibs",
    dependsOn: [],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        // The layer groups (D-82): the small tools at the bottom, the standard library alone.
        layers: {
            "modules/base/utils": "utils",
            "modules/base": "base",
            "modules/gfx": "gfx",
            "modules/content": "content",
            tools: "tools",
            tests: "app",
        },
        scripts: [
            { pattern: "modules/base/http/src/js/*.js", kind: "platform-glue", why: "a page's WebSocket: what the browser requires in its own language (mlibs.http's Link)" },
            { pattern: "modules/gfx/rhi/src/js/*.js", kind: "platform-glue", why: "a page's half of a device (rhi.webgpu, rhi.webgl): the wire's numbers in the browser's own language (mlibs.rhi)" },
            { pattern: "modules/base/ts/typescript/knob.js", kind: "application", why: "\"mlibs/knob\": a module a project's TypeScript imports by name, its types beside it (D-425)" },
        ],
        // Results that are identical bits (A-level conformance): no libm transcendental.
        deterministic: [
            "modules/base/math",
            "modules/base/utils",
            "modules/base/dynamics",
            "modules/base/geom",
            "modules/content/layout",
            "modules/content/text",
            "modules/content/i18n",
        ],
        // Closures that stay small (D-55): `only` nothing else; `never` none of these (a name and those below it).
        closures: [
            // text lays out and gives glyphs as geometry; mrender.text draws them
            { package: "mlibs.text", never: ["mrender"] },
            // the stepping substrate: the standard library and the small tools only, no solver (D-133)
            { package: "mlibs.simulation", only: ["mlibs.simulation", "mlibs.utils"] },
            // the solver core (D-133, D-231): the small tools alone — no UI, game, renderer, GPU, agent kernel or table;
            // what hanim's engine links (hanim's consumer probes hold hanim to that)
            { package: "mlibs.dynamics", only: ["mlibs.dynamics", "mlibs.utils"] },
            // the state machine kernel (D-358): below every domain, the small tools and the one expression tree alone (D-398)
            { package: "mlibs.statechart", only: ["mlibs.statechart", "mlibs.utils", "mlibs.expr"] },
            // the Lottie format (D-359, D-377): below every engine, JSON and the small tools alone — no renderer,
            // animation engine or text layout
            { package: "mlibs.lottie", only: ["mlibs.lottie", "mlibs.json", "mlibs.utils"] },
        ],
    },
});
