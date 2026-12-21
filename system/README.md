# system

`meng.system`, the system's tool (`meng-system`): before the cut-over, every repository's commands over the whole tree — mlibs.devtools' (`lint`, `ci`, `govern`, `api`, `docs` …) and omui's (`check`, `eval`, `bench` …) — and the system's own:

| Command | |
|---|---|
| `split` | a repository of `system.repos.xdef.ts` exported as a tree of its own: its files where they land, its members' dependencies on lower repositories rewritten (beside it by path, or by address and commit); `split --all --test` tests each written repository as its own workspace (the drill) |
| `release` | the release channel: the templates' closure and its index entries, the tool and the runtime as a release ships them, the release tried as a new user meets it |
| `platforms` | the platform pages from `docs/release.platforms.xdef.json` |
| `local [MEMBER…]` | CI's matrix on this one Linux machine, for when hosted runners are unavailable (wine for the Windows row) |
| `cutover` | each repository, lowest first, exported by address at the train's commits, committed on its `design` branch, pushed (`--push`), proposed (`--pr`) and, at release quality, merged into main with a merge commit (`--merge`); the train (`train.xdef.json`) written after each. A repository outside the organisation names in the table the account that acts on it (`account`: hanim's owner): git's credential helper and `GH_TOKEN` are that login's for it alone, so no step of its round is manual |

It stays in the system's repository; the repositories it exports carry their own tools (`<repository>-devtools`, made on mlibs.devtools).

## split

A project as a repository of its own (RC3.13, D-55): its members and every member they reach by `path` (their tests' too), with the repository's root files, copied to a tree whose root manifest lists only them. Building and testing that tree is the drill: whatever the project needs and does not declare is missing there. A tier (D-231) is split the same way: `foundation` (mlibs' groups, the foundation's projects, these tools), `framework` (and omui), `engine` (and the engine's projects); a tier whose members reach one of a tier above is refused, naming the member. CI's `split` rows do the three tiers.

```sh
meng-system split foundation --list                       # the members and how many files
meng-system split framework --out /tmp/framework          # the tree; then mcpp test --workspace there
meng-system split modules/projects/omui --list            # one project and what it reaches
```

## release

The release channel (RC3.1): the packages a new project needs published — the templates' dependencies and every member they reach by `path` through any table but the development ones, on every platform and feature — with the external versions missing from mcpp-index; then `mcpp publish --dry-run` over the closure (mcpp 2026.11.17.2: each member's archive by its full identity, its siblings at their own versions, SHA256SUMS; mcpp#947) and its descriptors laid out as the index is. Nothing is published; the descriptors name the release's URLs only (a CN mirror's table is the index maintainers', or mcpp's to emit). `check templates` uses the same table of members to point a template's published versions at the checkout.

```sh
meng-system release index --list                      # the closure, by project and maturity, and its blockers
meng-system release index                             # mcpp publish --dry-run: descriptors, SHA256SUMS and closure.json under target/release/index
meng-system release try [--template app-cpp]          # the release as a new user meets it (E1): clean home, new project, build, first window
meng-system release runtime [--version V] [--check [--omui FILE]]   # the shared runtime packed (E3b), its xlings descriptor; --check: two versions side by side
```

**`release runtime`** (E3b, D-250) packs the shared runtime as a release ships it: the player without the designer and the launcher (`omui-launch`, preview: `omui.entry.launcher` is the one part of this tool it rests on, for comparing versions as the launcher does), self-contained, with `runtime.json` (the player's `--runtime`: its version, the openmui specification it implements, its capabilities) as `omui-runtime-<version>-<platform>/` and its archive under `target/release/runtime`, and writes the xlings descriptor of every version there (`omui-runtime.lua`: installed, each program's loader and libraries are the package's own, through xlings' elfpatch). `--check`, in an xlings home of its own: every version installed side by side through the descriptor (each archive seeded where xlings downloads to: nothing is published); two applications from the app-ts template, `first` pinned to the oldest version and `second` taking the newest, each one's `omui-launch --which` and the player it becomes (`-- --runtime`: where it runs from); both running at the same time; each drawing its text; `first` refused once its version is removed, the command the refusal gives run as written, and started again; each application's package ≤ 100 KB. With `--omui FILE`, that `omui` also runs `omui run` in `second`, the newest version's launcher on PATH, and it must start on that version's runtime. Its report: `target/release/runtime/check.json`.

**`release try`** (E1) takes the release on this machine the way a new user would, before anything is published: `release index` first; then a clean mcpp home (`MCPP_HOME` under `target/release/try`) whose default index is this machine's copy of mcpp-index with the closure's descriptors added (a git repository), each archive seeded into the home's store where mcpp looks for that version (mcpp docs 11); `mcpp new hello --template omui.sdk:<template>` as `omui new` runs it — and a project from every other template beside it, each manifest read by a strict TOML reader (toml++, as the player reads its own; mcpp's parser takes more, mcpp#964); `mcpp build` — the toolchain, the system libraries and every outside package fetched into the clean home; and the first window drawn with SDL's offscreen driver and read back (not one colour). Each step's time and the home's and the project's bytes are in `target/release/try/try.json`.

The stand-in carries one workaround for what mcpp does with a published member, named where it is applied and removed when mcpp fixes it: the paths publish leaves in `[feature-deps.*]` and under a key with the package's own name pinned to the members' versions (mcpp#962). The descriptors are publish's own: since mcpp 2026.11.19.1 it writes the build field as the package's manifest (`mcpp = "*/mcpp.toml"`, mcpp#960), named and filed as mcpp-index files them (a package of the default namespace `mcpplibs` by its own name: `pkgs/m/mpal.lua`).
