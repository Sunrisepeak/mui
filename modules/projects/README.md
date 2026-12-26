# modules/projects

Mature projects: branded engines, frameworks and tools, each complex enough to be a repository of its own.

| Project | One sentence |
|---|---|
| [magent](magent) | The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas |
| [mrender](mrender) | A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents |
| [hanim](hanim) | A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation |
| [omui](omui) | A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests |
| [meng](meng) | An agent-native game engine system in which people and agents develop and play as equals |
| [gongfu](gongfu) | A deterministic, rollback-ready fighting-game framework whose characters are data |
| [oweb](oweb) | A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way |
| [mstudio](mstudio) | Meng Studio: people and agents design one project together, and the work itself plays back and becomes a film |

**Identity.** Each says who it is in `<name>.project.xdef.ts`: its name, its sentence, its packages' prefix, its programs, its layer and what it may depend on. The lint's order of projects and of repositories is read from there.

**Admission.** A project here:

1. is described in one sentence, the first line of its README and wherever it is introduced;
2. has a few signature features that lead the field, each with its evidence: a benchmark against the best, or a task only this design makes possible;
3. meets the graduation criteria of [modules](../README.md), or goes back to meng or mlibs.

**Layout.** `src/` is the main package, `modules/` the libraries, `apps/` the programs, `docs/` the design, `tests/`, `tools/`, `examples/`. Projects reach each other through declared dependencies, never by a path into another's sources.

**Agent surface.** Every engine gives an agent state, observation, control, time, causes and authority through the agent kernel. A package says so in its manifest and its README before its code is written: [how](magent/docs/agent-surface.md).
