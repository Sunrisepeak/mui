# The design of showcase

## The problem

An engine's tests show that its parts behave. They do not show that the public API builds something a person wants to use, or how it compares with the best of its field. The repository holds both proofs outside every engine, so that a gap in an engine stays visible as a gap and is not hidden by code written inside a work.

## The model

```
   mlibs  mpal  magent  mrender  hanim  omui  gongfu  oweb  meng      public API only
          ▲ consumed by                          ▲ measured by
   work (a directory each)                  benchmarks (tests/bench)
     simulation and rules, no window          budgets ────────────► pass or fail
     window, device, program (native)         competitors, pinned ─► lead ledger
     signature shot ──► media                 applications, sites, terminal
```

## The contracts

| Contract | What it says | Where it lives |
|---|---|---|
| A work consumes | It writes no engine code. A gap goes back to the capability's owner. | [AGENTS.md](../AGENTS.md) |
| A shot replays | The same inputs give the same bits under the headless host. The README shows the shot, generated headlessly. | each work's tests |
| A game is a subject | An agent plays it through `world.observe`, `world.act` and `world.step`; the agent contract's suite passes on it. | `meng.runtime`, `meng.agent` |
| Rules are apart | A `headless` member holds the rules and simulation, with no interface. | the identity's closures, lint |
| A label is honest | An experimental work states its target, gap, limits and graduation. | its README, lint `maturity` |
| A story is kept | `dev-story.md` says how a work was built with the framework, assets included, and reviews it. | each work |
| A benchmark is a case | A case of mtest's; what it measures are its metrics, its budgets the case's bounds. | [budgets.bench.xdef.json](../../tests/bench/budgets.bench.xdef.json) |
| A lead is a ratio | Sides alternate round by round in one job; the verdict is the median ratio with a bootstrap interval. | [lead.metrics.xdef.json](../../tests/bench/competitors/lead.metrics.xdef.json) |

## Decisions

1. **Works live apart from the engines.** A work is an acceptance test of public capability. Not taken: engine code inside a work. Where an engine lacks something, the work substitutes it locally, notes it and does not copy it from elsewhere.
2. **Rules and simulation are apart from the window.** The `headless` member builds for the Web and runs with no display; a window or a command line with standard input is for the native systems only. Not taken: one package per work.
3. **The CPU reference is the picture's truth.** Device frames are compared with it. Not taken: device frames as reference images.
4. **Competitors run in their own runtimes, pinned.** A reimplementation would measure a reading of them. Not taken: published numbers of theirs.
5. **Only ratios measured side by side make a verdict.** Absolute times move with the machine and its load. Not taken: absolute thresholds against competitors.
6. **A budget only tightens.** It is set from measurement and is not loosened to pass.
7. **Software rasterisation is not performance data.** Speed claims come from a real GPU.

## What bounds it

- A work is bounded by what the public API offers; the engines' limits are the works' limits.
- A measurement holds for the machine it was taken on. Platforms that were not measured are not claimed.
- Labels and their evidence are in [status.md](status.md); packages in [packages.md](packages.md).
