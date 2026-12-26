// Who omui is (D-208): read by the lint (the projects' order) and the rename command.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "omui",
    display: "omui",
    summary: "A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.",
    packages: "omui",
    programs: ["omui", "omui-gen", "omui-mcp", "omui-devtools"],
    stateDir: ".omui",
    metadata: "package.metadata.openmui",
    tier: "framework",
    layer: 3,
    repository: "https://github.com/meng-engine/omui",
    dependsOn: ["mlibs", "mpal", "magent", "mrender", "hanim", "spec"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        // The interface's layers (D-82): the root package (the runtime), then its hosts, components, languages and SDK
        // above it; its build plugins are build code; the player and the launcher, the examples and the works are the
        // composition roots.
        layers: {
            ".": "ui",
            modules: "ui",
            "modules/host": "host",
            "modules/lang": "lang",
            "modules/sdk": "sdk",
            "modules/components": "components",
            apps: "tools",
            "apps/omui-player": "app",
            "apps/omui-launch": "app",
            "apps/markdown-wall": "app",
            "apps/style-gallery": "app",
            tools: "tools",
            "tools/build": "mcpp",
            examples: "app",
            tests: "app",
        },
        deterministic: [".", "modules/native"],
        closures: [
            // a terminal's host links no shaper and no window's host (terminal design §9: the host brings its text measure)
            { package: "omui.host.terminal", never: ["mlibs.text.harfbuzz", "omui.host.sdl3", "omui.host.headless", "omui.host.web", "omui.host.android"] },
            // an application that draws in two dimensions links nothing of three (a world is shown as a picture its owner drew)
            { package: "omui.sdk", never: ["mrender.mesh", "mrender.scene"] },
            { package: "omui.host.sdl3", never: ["mrender.mesh", "mrender.scene"] },
            { package: "omui.host.web", never: ["mrender.mesh", "mrender.scene"] },
            { package: "omui.host.headless", never: ["mrender.mesh", "mrender.scene"] },
        ],
        agentSurface: ["src", "modules", "apps", "tools"],
        scripts: [
            { pattern: "modules/**/src/js/*.js", kind: "platform-glue", why: "the Web host's JavaScript half: what the browser requires in its own language" },
            { pattern: "modules/**/tests/js/*.mjs", kind: "platform-glue", why: "that half tested under node's test runner with a fake DOM" },
            { pattern: "modules/agent/clients/python/**/*", kind: "client-sdk", why: "the Python client of the agent protocol" },
            { pattern: "apps/markdown-wall/scripts/tour.py", kind: "client-sdk", why: "the Python client's worked example: the wall's tour as an agent drives it" },
            { pattern: "modules/lang/js/tests/*.js", kind: "application", why: "the conformance scenarios as an application writes them in JavaScript (D-138)" },
        ],
    },
});
