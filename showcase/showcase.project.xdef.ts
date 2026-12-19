// Who the showcases are (D-208, D-310): the works and the system's benchmarks, the verification line (D-63);
// read by the lint and the export; it lands at the root of meng-engine/showcase.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "showcase",
    display: "showcase",
    summary: "Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks.",
    packages: "showcase",
    tier: "product",
    layer: 5,
    repository: "https://github.com/meng-engine/showcase",
    dependsOn: ["mlibs", "mpal", "magent", "mrender", "hanim", "omui", "gongfu", "oweb", "meng", "spec"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        layers: { tools: "tools" },
        deterministic: ["works/widget-breakout/headless", "works/glade/headless", "works/promo-video"],
        closures: [
            // the breakout on its own: its simulation and the runtime, nothing of omui's interface
            {
                package: "showcase.widget_breakout.headless",
                never: ["omui.core", "omui.view", "omui.semantic", "omui.agent", "omui.viewdoc", "omui.player", "mstudio.designer", "omui.sdk", "omui.host",
                        "omui.ui", "omui.theme", "omui.lang", "meng.ui"],
            },
        ],
        // The comparisons' competitors, each in its own runtime, pinned and driven by C++.
        scripts: [
            { pattern: "bench/competitors/js/*", kind: "competitor-runtime", why: "GSAP, Skia (@napi-rs/canvas), resvg and the markdown parsers in their own JavaScript" },
            { pattern: "bench/competitors/py/*", kind: "competitor-runtime", why: "ThorVG's and rlottie's C libraries through their Python bindings" },
            { pattern: "bench/competitors/compare/**/*", kind: "competitor-runtime", why: "Material 3's own web components (@material/web) drawn beside ours" },
            { pattern: "bench/competitors/sites/**/*", kind: "competitor-runtime", why: "VitePress's and Astro Starlight's own configurations, pinned" },
            { pattern: "bench/competitors/terminal/ink/*", kind: "competitor-runtime", why: "Ink's counter (Ink 8.0.0, React 19.3.1), pinned in its package lock" },
        ],
    },
});
