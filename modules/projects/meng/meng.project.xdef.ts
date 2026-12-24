// Who meng is (D-208): read by the lint (the projects' and the repositories' order) and the export. Its parts sit
// at different heights: the simulation kernels below hanim, the media kernels above it, the game layer above omui,
// the toolchain's entry above all of them. Every path is the repository's own (it lands at its root).
import { defineProject } from "mlibs/define";

const kernels = ["mlibs", "magent", "mrender", "meng.sim", "hanim", "meng.media"];
const simulation = ["dynamics", "cellular", "matter", "particles", "field"];

export default defineProject({
    name: "meng",
    display: "meng",
    summary: "An agent-native game engine system in which people and agents develop and play as equals.",
    packages: "meng",
    programs: ["matter-lab", "omui-music", "meng", "meng-inspector"],
    tier: "engine",
    layer: 4,
    repository: "https://github.com/meng-engine/meng",
    dependsOn: [],
    parts: [
        ...simulation.map((kernel) => ({ path: `modules/kernel/${kernel}`, name: "meng.sim", dependsOn: ["mlibs", "magent", "mrender"] })),
        ...["audio", "video"].map((kernel) => ({ path: `modules/kernel/${kernel}`, name: "meng.media", dependsOn: ["mlibs", "magent", "mrender", "meng.sim", "hanim"] })),
        // Above the interface; in it only the bridge knows omui (D-162).
        { path: "modules/game", name: "meng.game", dependsOn: [...kernels, "spec", "omui"], through: { omui: "modules/game/ui" } },
        // The toolchain's total entry (`meng`, meng.cli; D-305) and its tools: a composition of the toolkits below it; the
        // ones beside or above (gongfu's studio, Meng Studio) it finds at run time by their contributions (D-313). Nothing depends on it.
        ...["apps", "modules/audition", "tools"].map((path) => ({ path, name: "meng.tools", dependsOn: [...kernels, "spec", "omui", "meng.game"] })),
    ],
    // What the lint keeps of its paths (design 2026-12-17 §5.1).
    lint: {
        scripts: [{ pattern: "modules/kernel/*/typescript/*.js", kind: "script-module", why: "the modules \"meng/audio\" and \"meng/video\": what music, sounds and films made in code import" }],
        // The kernels below the interface each at their own layer (D-82): the solved simulation and the carriers of
        // matter in base, what puts them on screen in gfx, the media kernels in media; the game layer above the interface.
        layers: {
            "modules/kernel/dynamics": "base",
            "modules/kernel/cellular": "base",
            "modules/kernel/cellular/rhi": "gfx",
            "modules/kernel/cellular/present": "gfx",
            "modules/kernel/matter": "base",
            "modules/kernel/matter/lab": "gfx",
            "modules/kernel/particles": "base",
            "modules/kernel/field": "base",
            "modules/kernel/audio": "media",
            "modules/kernel/video": "media",
            "modules/game": "game",
            "modules/audition": "tools",
            apps: "tools",
            tools: "tools",
            ".": "app",
        },
        deterministic: ["modules/kernel/audio", "modules/kernel/video", "modules/kernel/dynamics", "modules/kernel/particles", "modules/kernel/field"],
        closures: [
            // the engine's solved simulation: no UI, game, renderer, GPU or compiler (D-133); taken alone, no agent kernel
            // either — a body or a field as an agent's subject is their feature `agent`; what a body is made of (meng.matter's
            // table) is a feature too
            {
                package: "meng.dynamics",
                never: ["omui", "meng.world", "meng.input", "meng.net", "meng.ui", "mrender", "mlibs.rhi", "mlibs.shader", "meng.cellular", "meng.agent",
                        "mlibs.json", "meng.agent.control", "meng.matter"],
            },
            {
                package: "meng.cellular",
                never: ["omui", "meng.world", "meng.input", "meng.net", "meng.ui", "mrender", "mlibs.rhi", "mlibs.shader", "meng.agent", "mlibs.json",
                        "meng.agent.control", "meng.matter"],
            },
            { package: "meng.cellular.rhi", never: ["omui", "meng.world", "meng.input", "meng.net", "meng.ui", "mrender"] },
            // the field on screen: the renderer's resources (and what they reach), no UI, game, animation, effect loader or shader compiler
            {
                package: "meng.cellular.present",
                never: ["omui", "meng.world", "meng.input", "meng.net", "meng.ui", "meng.runtime", "hanim", "sunrisepeak.hanim", "mlibs.shader", "mrender.effect"],
            },
            // a game on its own: no interface, no bridge to one (D-162)
            { package: "meng.runtime", never: ["omui", "meng.ui"] },
            // a world is shown as a picture its owner drew: the bridge links nothing of three dimensions
            { package: "meng.ui", never: ["mrender.mesh", "mrender.scene"] },
        ],
        agentSurface: ["modules", "apps", "tools"],
        owed: {
            "modules/kernel/audio": "M6.4: what is sounding, each bus's loudness, a sound back to its event (the plan's §3.4: a structured way to listen)",
            "modules/game/world": "M6.2: entities and scenes as the game subject's addresses and observation by region and kind (§3.4)",
        },
    },
});
