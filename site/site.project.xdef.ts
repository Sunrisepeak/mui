// Who the site is (D-208, D-310): the system's page and its documents; read by the lint and the export; it lands
// at the root of meng-engine/site.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "site",
    display: "site",
    summary: "The system's site: one page designed live by an agent, and the documents behind it.",
    packages: "site",
    tier: "product",
    layer: 5,
    repository: "https://github.com/meng-engine/site",
    dependsOn: ["mlibs", "mrender", "hanim", "omui", "oweb", "meng", "mstudio", "spec"],
});
