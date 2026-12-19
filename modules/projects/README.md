# modules/projects

Mature projects: branded engines, frameworks and modules that are complex enough to stand as a project or repository of their own (convergence plan §9). A project may span layers — the layer of each package comes from the lint's path-to-layer table, not from this directory — and holds its own subsystems that have not graduated yet.

| Project | One sentence | |
|---|---|---|
| [omui](omui) | A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests (its motion is hanim's) | `openmui.*` (ui, components, lang, sdk; `omui.*` after M1's rename) |
| [hanim](hanim) | A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation | `hanim.core` (base), `hanim` (gfx) |
| [meng](meng) | An agent-native game engine system in which people and agents develop and play as equals | `meng.dynamics` (base), `meng.cellular*` (base, gfx), `meng.{audio,video,timeline}*` (media), `meng.{world,input,physics,net,ui}` (game), `meng.cli` (the total entry `meng`, D-305), `meng.inspector`, `meng.audition` (tools) |
| [gongfu](gongfu) | A deterministic, rollback-ready fighting-game framework whose characters are data | `gongfu` (the standard library only), `gongfu.{data,ai,training}`, `gongfu.{present2d,studio,rules}` |
| [magent](magent) | The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas | `meng.agent`, `meng.agent.control`, `meng.agent.cts` (base) |
| [mrender](mrender) | A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents | `mrender.graph`, `mrender.vector`, `mrender.effect`, `mrender.raster`, `mrender.rhi.*`, `mrender.cts` (gfx) |
| [oweb](oweb) | A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way (0.1.0, preview; D-275) | `oweb` (site) |
| [mstudio](mstudio) | Meng Studio, Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work (founded by the split, D-294; the designer, its catalog and commands, the development player and host and the Live Design example moved here in SP8) | `mstudio.*` (product) |

**Identity** (D-208, D-310): each project says who it is in `<name>.project.xdef.ts` (`defineProject`), evaluated where it is read — no snapshot is committed: its name (its file's), display name, one sentence, whether it is a code name, its packages' prefix, programs, state directory, manifest section, its tier, the projects it may depend on (a project's name covers its parts) and the parts of it that sit lower (meng's kernels, gongfu's core; the bridge through which alone a part reaches a project). A project that is a repository of its own (the split, [design](../../.agents/docs/2026-12-17-architecture-repository-split-design.md)) also states its layer and its address; mlibs', mpal's, the showcases' and the site's identities are in their own directories, and `system.repos.xdef.ts` says which repository each file lands in. The lint's projects' order (`project-dag`) and the repositories' (`repo-dag`) are read from these; a code name is renamed across the repository by one command, `mlibs-devtools rename FROM TO` (then lint and build what moved).

**Admission** — a project here must:

1. be describable in one sentence, written as the first line of its README and used as the first sentence anywhere it is introduced;
2. have a few signature features that lead the industry or are designed for what comes next, each with its evidence: a benchmark against the best alternatives, or a real task only this design makes possible. Until the evidence exists a feature is a *candidate* and is not claimed outside the repository;
3. meet the graduation criteria of [modules](../README.md) by milestone M5 (at least two independent consumers, a frozen v1 API, an operation catalog with its tasks, a CTS, documentation, benchmarks) — or go back to meng or mlibs.

**What each project has** (plan §9.4): a README whose first line is the definition, then its signature features and their evidence, responsibilities, public entry points by level (L0–L4), its dependency closure and the state of the graduation criteria; an operation catalog (`<product>.ops.xdef.ts`) with its tasks (M4); a CTS, benchmark budgets and independent consumer tests. Projects reach each other only through declared package dependencies, never by relative source paths; inside, responsibilities are `src/<role>/` directories selected by features, and a sub-package exists only where isolation requires it (D-99).

## Agent surface

Agent-native is the architecture, not an adapter (D-173, D-174): every engine gives an agent, from its data model on, state, observation, control, time, causes, and identity and authority — through the agent kernel ([meng.agent](magent)), the same way whatever the subject is. **A new engine, kernel package or design adapter writes this first, then its code.**

Every package here says in its manifest how an agent reaches what it holds (lint `agent-surface`):

```toml
[package.metadata.openmui]
agent = "subject"                        # it serves a subject of the agent kernel
agent = "tool"                           # a command line an agent runs, with its catalog (operations, tasks)
agent = { part = "meng.cellular" }    # what it holds is reached through that package's subject
agent = { library = "a function of the query and the candidates" }   # nothing an agent could reach, and why
```

A **subject**'s package has a catalog of its own (`<product>.ops.xdef.ts`: its operations, the tasks that are its procedure, its rules; `ops-gen` makes the table, the listings and the reference page), a test that runs the contract suite on it ([meng.agent.cts](magent/modules/cts): the eight native properties — passed, failed or unsupported, the last only from what the subject says it cannot do), and this section in its README:

```markdown
## Agent surface

| | |
|---|---|
| Subject and addresses | its name, the interface its operations speak (`name@version`), how what it holds is addressed (ids, regions, frames) |
| State | what its state is (plain data, copied whole), and what its hash covers |
| Observation | the projections made for an agent — brief first, by region or kind, within a budget — never the state dumped |
| Control | the operations that change it, each with its effect and how it is taken back |
| Time | steps, seeks, replays; who steps it |
| Preview | what would be, asked before acting, the state untouched |
| Causes | why its state is what it is, and who made each change |
| Source | from what it puts out (a pixel, a sound, a value) to what made it |
| Budgets and tiers | the limits a request may ask within; the tiers of what a player is shown and how fast it may act |
| Not here | each capability it says it has not, and why or what brings it |
```

Where a package's consumers must not all link the agent kernel (a solver family, an engine's core), the subject is the package's feature `agent` (`src/agent/`, its dependencies under `[feature-deps.agent]`), and its contract test lives in a member that turns the feature on — lint `closure` keeps the package's default closure free of the kernel.

What a subject cannot do it says (`capabilities()`), and its README says under "Not here": a capability is never pretended. [meng.runtime](meng/game/runtime) is the first written this way.
