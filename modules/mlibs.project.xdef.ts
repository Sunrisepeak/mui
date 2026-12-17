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
    // mpal: the contributors' tool reads AT-SPI through its D-Bus until that check moves to omui's (SP4).
    dependsOn: ["mpal"],
});
