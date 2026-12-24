// The repositories of the split (design 2026-12-17, §4.1 and §4.5): each one's name and which of this tree's
// paths it takes, each to where in it ("" its root; the longest prefix decides). Every tracked file lands in
// exactly one repository, `mui` keeping what stays here; the files in `shared` go to every repository.
// Who a repository is (its layer, its address, the repositories it depends on) is its identity's — the
// `<name>.project.xdef.ts` that lands at its root — not this table's (D-310). Read by the lint (`repo-dag`)
// and by the export (SP7).
import { defineRepos } from "mlibs/devtools";

// `from/<name>` → `to/<name>` for each name.
const each = (from: string, to: string, names: string[]) =>
    Object.fromEntries(names.map((name) => [`${from}/${name}`, `${to}/${name}`]));

// A repository's root files (design §4.3) written beside its project: the README's twin, its own rules, its
// record, its documents; and `repository/`, the READMEs of the root-level directories only the export has.
const root = (from: string, names = ["README.md", "README.zh.md", "AGENTS.md", "STATUS.md", "docs"]) => ({
    ...Object.fromEntries(names.map((name) => [`${from}/${name}`, name])),
    [`${from}/repository`]: "",
});

// A project's tree here is its repository's, root for root (D-327, D-468); beside it, `repository/` holds what only
// the export has: the READMEs of the directories other paths of this tree land in.
const only = (project: string, names: string[]) => Object.fromEntries(names.map((name) => [`${project}/repository/${name}`, name]));

const mrender = "modules/projects/mrender";
const omui = "modules/projects/omui";
const hanim = "modules/projects/hanim";
const gongfu = "modules/projects/gongfu";
const oweb = "modules/projects/oweb";
const meng = "modules/projects/meng";
const mstudio = "modules/projects/mstudio";
const works = ["fighting", "glade", "kiln", "promo-video", "quay", "swarm", "widget-breakout"];

export default defineRepos({
    // What every repository carries: its build's settings, the licence, and the two tables the lint reads in each one
    // (which owner has each capability, every package's licences).
    shared: [".clang-format", ".gitattributes", ".gitignore", ".xlings.json", "LICENSE", "tools/lint/capabilities.owners.xdef.json", "tools/lint/licenses.toml"],
    // Another organisation's repository, taken by git (the specification, openlifa/openmui).
    external: { spec: "https://github.com/openlifa/openmui" },
    repos: [
        {
            name: "mlibs",
            paths: {
                "modules/mlibs.project.xdef.ts": "mlibs.project.xdef.ts",
                // Its root files: beside its identity, in the directory it has of its own here.
                ...root("modules/mlibs"),
                "modules/base": "modules/base",
                "modules/gfx": "modules/gfx",
                "modules/content": "modules/content",
                "tools/README.md": "tools/README.md",
                "tools/devtools": "tools/devtools",
                "tools/lint": "tools/lint",
                "tests/features": "tests/features",
                "tools/ci/features-consumer": "tests/consumers/features",
            },
        },
        { name: "mpal", paths: { "modules/base/mpal": "" } },
        // The agent kernel (design 2026-12-20): its package root is the repository's root.
        { name: "magent", paths: { "modules/projects/magent": "" } },
        {
            name: "mrender",
            paths: { [mrender]: "", ...only(mrender, ["tests"]), "tests/size/yard": "tests/size/yard" },
        },
        {
            name: "hanim",
            // Its consumer probes, out-of-tree projects run by the repositories' tool, are its own checks (tools/consumers).
            // Outside the organisation (its owner's, D-292): the cut-over pushes and merges with its owner's login.
            account: "Sunrisepeak",
            paths: {
                [hanim]: "",
                "tools/ci/hanim-api-probe": "tools/consumers/api-probe",
                "tools/ci/hanim-core-consumer": "tools/consumers/core",
                "tools/ci/hanim-features": "tools/consumers/features",
                "tools/ci/hanim-play-consumer": "tools/consumers/play",
            },
        },
        {
            name: "omui",
            paths: {
                [omui]: "",
                ...only(omui, ["gallery", "tests", "tools"]),
                "mcpp/build": "tools/build",
                examples: "examples",
                ...each("showcase", "gallery", ["markdown-wall", "style-gallery"]),
                "tests/size": "tests/size",
                "tests/plugins": "tests/plugins",
                "tools/ci/omui-hanim-consumer": "tests/consumers/omui-hanim",
            },
        },
        { name: "gongfu", paths: { [gongfu]: "" } },
        { name: "oweb", paths: { [oweb]: "" } },
        { name: "meng", paths: { [meng]: "", ...only(meng, ["tests"]), "tools/ci/meng-consumer": "tests/consumers/meng" } },
        {
            name: "mstudio",
            // `repository/tests` holds the README of `tests/`, where the evaluations' data lands.
            paths: { [mstudio]: "", ...only(mstudio, ["tests"]), "tools/eval": "tests/eval" },
        },
        {
            name: "showcase",
            paths: {
                ...root("showcase"),
                "showcase/showcase.project.xdef.ts": "showcase.project.xdef.ts",
                "showcase/tools": "tools",
                ...each("showcase", "works", works),
                "tests/bench": "bench",
                "docs/benchmarks": "docs/benchmarks",
            },
        },
        { name: "site", paths: { site: "", docs: "docs" } },
        {
            // What stays here: the internal records, the system's gates and this table.
            name: "mui",
            paths: {
                ".agents": ".agents",
                ".github": ".github",
                ".gitmodules": ".gitmodules",
                "AGENTS.md": "AGENTS.md",
                "README.md": "README.md",
                "README.zh.md": "README.zh.md",
                "mcpp.toml": "mcpp.toml",
                "system.repos.xdef.ts": "system.repos.xdef.ts",
                "train.xdef.json": "train.xdef.json",  // the system at one set of commits (D-296), written by `meng-system cutover`
                "system": "system",
                "mcpp/README.md": "mcpp/README.md",
                "modules/README.md": "modules/README.md",
                // omui's tools as they sit in this tree, its build plugins elsewhere; the export's list is in `repository/tools/`.
                [`${omui}/tools/README.md`]: `${omui}/tools/README.md`,
                "modules/projects/README.md": "modules/projects/README.md",
                "tests/README.md": "tests/README.md",
                "docs/release.claims.xdef.json": "docs/release.claims.xdef.json",
                "docs/release.platforms.xdef.json": "docs/release.platforms.xdef.json",
            },
        },
    ],
});
