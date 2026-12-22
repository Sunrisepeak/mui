# mlibs.project

A project as the tools see it, and its health: the tool kernel's project model and doctor (stage 0 of D-205; D-207). It reads a project's manifests — the root's and, in a workspace, every member's — into packages (name, profile, dependencies, own files), and runs rules over them. Every finding names its rule, its place and its fix.

```cpp
auto project = mlibs::project::read(".");
auto findings = mlibs::project::check(*project, std::array{mlibs::project::general(), mlibs::project::workspace()});
```

## Profiles

A **profile** is a set of rules over the same model. The **general** rules hold for every project; the **workspace** rules for a workspace; a domain's owner declares its own as data, a `<owner>.profile.xdef.ts` (`defineProfile` from `mlibs/define`) whose rules are conditions over a package — `metadata` keys said, a `file` matching a glob, `dependsOn` a package, or `anyOf` them — each with its doc and its fix: omui's `app` and `extension` (omui.cli, carried by `omui doctor`), hanim's `film` (hanim.studio), meng's `game` (meng.runtime). `profiles_in(root)` reads every profile a tree declares; `omui doctor` runs omui's and the project's own. A package says its profile in `[package.metadata.openmui] profile = "app"`; `kind = "app"`, as omui's templates write it, says it too. A profile's rules look only at the packages that say it.

| Rule | What it holds |
|---|---|
| `general.manifest` | a package's one project file is `mcpp.toml` (no CMakeLists.txt, package.json, meson.build …) |
| `general.path-name` | a member's directory is its name's last part (an ordering prefix such as `02-` aside; a submodule is its own repository's) |
| `general.module-name` | a library's primary module is its package's name, or the manifest says which it is (`primary-module = "omui"`) or that it is a collection (`"*"`) |
| `general.tests` | tests are in `tests/` and written with mtest |
| `general.data-names` | a declared data file is `<name>.<kind>.xdef.<ts|json|jsonl>`; the earlier suffix is `xdef migrate`'s |
| `general.domains` | a declared domain is a name — lower-case words of letters, digits and `-`, joined by `.` — said once |
| `general.contributions` | a contribution is filled: a program, or a file that is there |
| `general.layout` | entries and directories are as the manifest says; code is not among data, nor material among code |
| `workspace.members` | every member listed has a manifest; every manifest under the root is listed |

## Layout

Any project, whatever it is of — an application, a film, a game, a plugin, a library — keeps one layout. Every source file is one of two: **code**, which runs, or **data**, which is itself what it says.

| Directory | Holds | |
|---|---|---|
| `src/` | code | the project's code |
| `assets/` | data | material, each with its source and licence |
| `data/` | data | definitions, configuration, tables, texts |
| `tests/` | code | cases, and beside them what they are held to |
| `plugins/` | code | its own plugins, each a project with this layout |
| `out/` | made | made from the rest; not kept in the repository |
| `.mstudio/` | own | the workbench's |

A directory not used need not be there. A project says what it starts from, and what its other directories hold; one nobody said is listed as another's and not read:

```toml
[package.metadata.openmui.entries]
film = "src/film.ts"
teaser = "src/film.ts#teaser"          # one of what the file exports
[package.metadata.openmui.directories]
shots = { holds = "code", doc = "one module a shot" }
```

`layout()` is the table, `directory_of(package, file)` where a file is, `kind_of(file)` which of the two it is, `entry_of(package, "teaser")` what an entry names.

## Domains

A project says the domains it holds beside its profile, and a workbench that opens it activates the plugins that name them (a plugin's `activation.domains`):

```toml
[package.metadata.openmui]
domains = ["hanim", "ui"]
```

`Package::domains` is what a package says, `domains_of(project)` every domain of the root package and the members, each once, in the order said.

The repository's examples and showcases are the corpus: its tests hold them to the general rules, and omui.cli's tests to omui's profiles (`omui doctor`).

## Contributions

A front end never depends on what sits above it (D-313). A package above offers itself in its manifest, and the front end finds it at run time in the dependency graph of the project it was started in: the project's package or its workspace's members, the workspace it is a member of, and every package their path dependencies reach (dev, build, a feature's, a platform's), the nearest first.

```toml
[package.metadata.omui.contributes]
dev-player = "mstudio-player"                          # a role, and the program that fills it
[package.metadata.meng.contributes]
toolkit = { name = "studio", program = "mstudio" }      # … named as the front end calls it
```

A role may have several, each a table in an array, and an entry may name a file of its package instead of a program — a plugin is a package's contribution, its manifest the file:

```toml
[package.metadata.mstudio.contributes]
plugin = [{ name = "vector", file = "ui/vector.plugin.xdef.json" }, { name = "notes", file = "notes/notes.plugin.xdef.json" }]
```

`contributions(root, "omui", "dev-player")` lists them; `launch_of` says how one is started — the program on PATH (an installed toolkit), else `mcpp run -q <program> --` in its package's directory. `omui dev` finds Meng Studio's development player and host this way, `meng` the toolkits above it (gongfu's studio, Meng Studio); absent, each does without and says how to add it.
