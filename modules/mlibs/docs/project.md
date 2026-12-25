# Projects and their rules

[`mlibs.project`](../../base/project) (preview) is a project as the tools see it, and its health. It reads a project's manifests (the root's and, in a workspace, every member's) into packages (name, profile, dependencies, own files) and runs rules over them; every finding names its rule, its place and its fix.

```cpp
auto project = mlibs::project::read(".");
auto findings = mlibs::project::check(*project, std::array{mlibs::project::general(), mlibs::project::workspace()});
```

## Profiles

A profile is a set of rules over the same model. The general rules hold for every project, the workspace rules for a workspace. A domain's owner declares its own as data, `<owner>.profile.xdef.ts` (`defineProfile` from `mlibs/define`), whose rules are conditions over a package (`metadata` keys said, a `file` glob, `dependsOn`, or `anyOf` them), each with its doc and fix: omui's `app` and `extension`, hanim's `film`, meng's `game`. A package says its profile in `[package.metadata.openmui] profile`.

| Rule | What it holds |
|---|---|
| `general.manifest` | a package's one project file is `mcpp.toml` |
| `general.path-name` | a member's directory is its name's last part (an ordering prefix such as `02-` aside) |
| `general.module-name` | a library's primary module is its package's name, or the manifest says which it is |
| `general.tests` | tests are in `tests/` and written with mtest |
| `general.data-names` | a declared data file is `<name>.<kind>.xdef.<ts|json|jsonl>` |
| `general.domains` | a declared domain is a lower-case dotted name, said once |
| `general.contributions` | a contribution is filled: a program, or a file that is there |
| `general.layout` | entries and directories are as the manifest says; code is not among data |
| `workspace.members` | every listed member has a manifest; every manifest under the root is listed |

## Layout of a project

Every source file is code, which runs, or data, which is what it says.

| Directory | Holds |
|---|---|
| `src/` | the project's code |
| `assets/` | material, each with its source and licence |
| `data/` | definitions, configuration, tables, texts |
| `tests/` | cases and what they are held to |
| `plugins/` | its own plugins, each a project with this layout |
| `out/` | made from the rest, not kept |
| `.mstudio/` | the workbench's |

A project says where it starts and what its other directories hold; a directory nobody said is listed as another's and not read.

```toml
[package.metadata.openmui.entries]
film = "src/film.ts"
teaser = "src/film.ts#teaser"          # one of what the file exports
[package.metadata.openmui.directories]
shots = { holds = "code", doc = "one module a shot" }
```

`layout()` is the table; `directory_of`, `kind_of` and `entry_of` answer for a file or a name. `domains = ["hanim", "ui"]` under `[package.metadata.openmui]` says what a workbench activates.

## Contributions

A front end never depends on what sits above it. A package above offers itself in its manifest, and the front end finds it at run time in the dependency graph of the project it was started in, the nearest first.

```toml
[package.metadata.omui.contributes]
dev-player = "mstudio-player"                          # a role, and the program that fills it
[package.metadata.mstudio.contributes]
plugin = [{ name = "vector", file = "ui/vector.plugin.xdef.json" }]   # or a file of the package
```

`contributions(root, "omui", "dev-player")` lists them; `launch_of` says how one is started (the program on PATH, else `mcpp run -q <program> --` in its package). `omui doctor`, `omui dev` and `meng` use this and do without when nothing offers a role.
