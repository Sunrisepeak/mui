// Who meng is (D-208): read by the lint (the projects' and the repositories' order) and the export. Its parts sit
// at different heights: the simulation kernels below hanim, the media kernels above it, the game layer above omui,
// the toolchain's entry above all of them.
import { defineProject } from "mlibs/define";

const kernels = ["mlibs", "mrender", "meng.sim", "hanim", "meng.media"];
const simulation = ["dynamics", "cellular", "matter", "particles", "field"];

export default defineProject({
    name: "meng",
    display: "meng",
    summary: "An agent-native game engine system in which people and agents develop and play as equals.",
    packages: "meng",
    programs: ["matter-lab", "omui-music", "meng", "meng-inspector", "meng-audition"],
    tier: "engine",
    layer: 4,
    repository: "https://github.com/meng-engine/meng",
    dependsOn: [],
    parts: [
        ...simulation.map((kernel) => ({ path: `kernel/${kernel}`, name: "meng.sim", dependsOn: ["mlibs", "mrender"] })),
        ...["audio", "video"].map((kernel) => ({ path: `kernel/${kernel}`, name: "meng.media", dependsOn: ["mlibs", "mrender", "meng.sim", "hanim"] })),
        // Above the interface; in it only the bridge knows omui (D-162).
        { path: "game", name: "meng.game", dependsOn: [...kernels, "spec", "omui"], through: { omui: "game/ui" } },
        // The toolchain's total entry (`meng`, meng.cli; D-305) and its tools: a composition of every project's toolkit,
        // nothing depends on it. gongfu's studio is a hard edge until the entry finds it by its contribution manifest (SP4).
        { path: "tools", name: "meng.tools", dependsOn: [...kernels, "spec", "omui", "meng.game", "gongfu"] },
    ],
});
