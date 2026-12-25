# How a package says what an agent reaches

Agent-native is the architecture, not an adapter: every engine gives an agent, from its data model on, state, observation, control, time, causes, and identity and authority — through the agent kernel ([meng.agent](..)), the same way whatever the subject is. **A new engine, kernel package or design adapter writes this first, then its code.**

Every package here says in its manifest how an agent reaches what it holds (lint `agent-surface`):

```toml
[package.metadata.openmui]
agent = "subject"                        # it serves a subject of the agent kernel
agent = "tool"                           # a command line an agent runs, with its catalog (operations, tasks)
agent = { part = "meng.cellular" }    # what it holds is reached through that package's subject
agent = { library = "a function of the query and the candidates" }   # nothing an agent could reach, and why
```

A **subject**'s package has a catalog of its own (`<product>.ops.xdef.ts`: its operations, the tasks that are its procedure, its rules; `ops-gen` makes the table, the listings and the reference page), a test that runs the contract suite on it ([meng.agent.cts](../modules/cts): the eight native properties — passed, failed or unsupported, the last only from what the subject says it cannot do), and this section in its README:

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

What a subject cannot do it says (`capabilities()`), and its README says under "Not here": a capability is never pretended.
