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
    dependsOn: [],
});
