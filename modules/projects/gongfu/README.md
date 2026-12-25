# gongfu

A deterministic, rollback-ready fighting-game framework whose characters are data.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| A fixed-point rollback core on the standard library alone: 10,000 random-depth rollbacks replay byte-identical, the hash pinned on every platform | experimental | [gongfu_test](tests/gongfu_test.cpp) |
| Fighters and rules as data, compiled with every problem named at its move, field, line and column | experimental | [rules_test](tests/rules_test.cpp) |
| Opponents and training measured from the match: bots, the frame meter, frame advantage, a recorded dummy | experimental | [ai_test](tests/ai_test.cpp), [training_test](tests/training_test.cpp) |
| Fighters made headless by people and agents: baked boxes, contact sheets, every pair played for balance | experimental | [studio_test](apps/gongfu-studio/tests/studio_test.cpp) |

## Start

Depend on `gongfu = { git = "https://github.com/meng-engine/gongfu", rev = "…" }` and `import gongfu;`. Its fighters are drawn by the fighting work in [showcase](https://github.com/meng-engine/showcase).

## Layout

| Directory | What it holds |
|---|---|
| [src](src), [modules](modules/README.md), [apps](apps/README.md) | The core; `data`, `rules`, `present2d`; the `gongfu-studio` command |
| [docs](docs/README.md), [tools](tools/README.md) | [Design](docs/design.md) ([中文](docs/design.zh.md)), [framework](docs/framework.md), [status](docs/status.md); `gongfu-devtools` |

## Agent surface

The command `gongfu-studio` is the subject `gongfu` (catalog [gongfu.ops.xdef.ts](apps/gongfu-studio/gongfu.ops.xdef.ts)); `meng` finds it as its `gongfu` toolkit. A match is played by agents as a game of meng's runtime, on a person's tier.

## Status

### Experimental

- **Target**: a fighting framework at the level of the best (side by side with Street Fighter 6 on hit feel, readability and rollback), characters as data.
- **Now**: the core is deterministic in fixed point — 10,000 random-depth rollbacks byte-identical; characters compile from data with diagnostics at line and column; seven fighters play in the fighting work from the keyboard, a gamepad or an agent; a match is a game of meng.runtime, which an agent plays through on a person's tier.
- **Gap**: presentation (supers, hit impact, interface) is behind SF6 in the side-by-side; drawing is 2D only; agents as remote rollback opponents are not done.
- **Limits**: one playfield — a flat floor between two walls (`stage_width`), the work's six stages pictures over it — and 2D; no network transport (meng.net has none).
- **Graduation to preview**: two characters play a whole match from the release's packages; an agent plays one at a person's tier; the match's contract runs green on every tier-1 row; the SF6 comparison at par on hit feel and readability.

### Known limitations

- **Presentation behind the best** (specialised): supers, hit impact and the interface are behind Street Fighter 6 side by side.
- **2D only, one playfield** (specialised): drawing is 2D; a stage is a flat floor between two walls, its pictures the only difference.
- **No network play** (foundation): meng.net has no transport, so there is no remote opponent.

## In the system

Layer 3, beside omui: the core needs only the standard library; drawing and the studio use [mlibs](https://github.com/meng-engine/mlibs), [mrender](https://github.com/meng-engine/mrender) and [hanim](https://github.com/Sunrisepeak/hanim). Apache-2.0.
