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
    dependsOn: ["mlibs", "mpal", "mrender", "hanim", "omui", "gongfu", "oweb", "meng", "spec"],
});
