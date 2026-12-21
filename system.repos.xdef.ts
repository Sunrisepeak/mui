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

const omui = "modules/projects/omui";
const hanim = "modules/projects/hanim";
const gongfu = "modules/projects/gongfu";
const oweb = "modules/projects/oweb";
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
            paths: {
                "modules/projects/mrender": "modules",
                ...root("modules/projects/mrender"),
                "modules/projects/mrender/mrender.project.xdef.ts": "mrender.project.xdef.ts",
                "modules/projects/mrender/tool": "tools/tool",
                "modules/projects/mrender/tools/devtools": "tools/devtools",
                "tests/size/yard": "tests/size/yard",
            },
        },
        {
            name: "hanim",
            // The layout of a repository (D-327): its tree here is the repository's, root for root; its consumer
            // probes, out-of-tree projects run by the repositories' tool, are its own checks (tools/consumers).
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
                [omui]: "modules",
                ...root(omui),
                [`${omui}/omui.project.xdef.ts`]: "omui.project.xdef.ts",
                [`${omui}/components`]: "components",
                ...each(`${omui}/tools`, "tools", ["cli", "devtools", "gen", "mcp"]),
                [`${omui}/sdk/templates`]: "templates",
                "mcpp/build": "tools/build",
                examples: "examples",
                ...each("showcase", "gallery", ["markdown-wall", "style-gallery"]),
                "tests/size": "tests/size",
                "tests/plugins": "tests/plugins",
                "tools/ci/omui-hanim-consumer": "tests/consumers/omui-hanim",
            },
        },
        {
            name: "gongfu",
            paths: {
                ...each(gongfu, "modules/gongfu", ["mcpp.toml", "src", "tests"]),
                ...each(gongfu, "modules", ["data", "present2d", "rules"]),
                ...root(gongfu),
                [`${gongfu}/gongfu.project.xdef.ts`]: "gongfu.project.xdef.ts",
                [`${gongfu}/studio`]: "tools/studio",
                [`${gongfu}/tools/devtools`]: "tools/devtools",
            },
        },
        {
            name: "oweb",
            paths: {
                ...each(oweb, "modules/oweb", ["mcpp.toml", "build.mcpp", "api.omui.txt", "oweb.ops.xdef.ts", "src", "tests"]),
                ...each(oweb, "modules", ["reader", "rules", "shell"]),
                ...root(oweb),
                [`${oweb}/tools`]: "tools",
                [`${oweb}/oweb.project.xdef.ts`]: "oweb.project.xdef.ts",
                [`${oweb}/templates`]: "templates",
            },
        },
        {
            name: "meng",
            paths: {
                "modules/projects/meng": "modules",
                ...root("modules/projects/meng"),
                "modules/projects/meng/meng.project.xdef.ts": "meng.project.xdef.ts",
                "modules/projects/meng/tools": "tools",
                "tools/ci/meng-consumer": "tests/consumers/meng",
            },
        },
        {
            name: "mstudio",
            // Its tree here is the repository's, root for root (D-327); `repository/tests` holds the README of
            // `tests/`, where the evaluations' data lands.
            paths: {
                "modules/projects/mstudio": "",
                "modules/projects/mstudio/repository/tests": "tests",
                "tools/eval": "tests/eval",
            },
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
                // The tools' lists where each tool sits in this tree (a link `../tool`); the export's are in `repository/tools/`.
                // hanim's tree is its repository's (D-327): its list is its own.
                ...each("modules/projects", "modules/projects", ["gongfu", "mrender", "omui"].map((project) => `${project}/tools/README.md`)),
                "modules/projects/README.md": "modules/projects/README.md",
                "tests/README.md": "tests/README.md",
                "docs/release.claims.xdef.json": "docs/release.claims.xdef.json",
                "docs/release.platforms.xdef.json": "docs/release.platforms.xdef.json",
            },
        },
    ],
});
