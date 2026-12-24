# gongfu

A deterministic, rollback-ready fighting-game framework whose characters are data.

No picture of its own yet: its fighters are drawn by the fighting work in [meng-engine/showcase](https://github.com/meng-engine/showcase).

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| A fixed-point rollback core on the standard library alone: 10,000 random-depth rollbacks replay byte-identical, the run's hash pinned on every platform | experimental | [gongfu_test](tests/gongfu_test.cpp) |
| Fighters and rules as data, compiled with every problem named at its move, field, line and column | experimental | [rules_test](tests/rules_test.cpp) |
| Opponents and training measured from the match: bots, the frame meter, frame advantage, a recorded dummy | experimental | [ai_test](tests/ai_test.cpp), [training_test](tests/training_test.cpp) |
| Fighters made headless by people and agents: baked boxes, contact sheets, every pair played for balance | experimental | [studio_test](apps/gongfu-studio/tests/studio_test.cpp) |

## Start

```toml
[dependencies]
gongfu = { git = "https://github.com/meng-engine/gongfu", rev = "…" }  # the commit the train names; `import gongfu;`
```

Ten thousand frames of random inputs, rolled back every frame by 1–10 frames and replayed: every frame's checksum is the straight run's:

<!-- code: tests/gongfu_test.cpp#rollback -->
```cpp
for (int i = 0; i < frames; ++i) {
    saved.push_back(rolled.state());
    rolled.tick(inputs[static_cast<std::size_t>(i)].first, inputs[static_cast<std::size_t>(i)].second);
    const int back = 1 + static_cast<int>(depth.next() % 10);
    if (back <= i + 1) {
        rolled.restore(saved[static_cast<std::size_t>(i + 1 - back)]);
        for (int j = i + 1 - back; j <= i; ++j) rolled.tick(inputs[static_cast<std::size_t>(j)].first, inputs[static_cast<std::size_t>(j)].second);
        ++rollbacks;
    }
    if (rolled.checksum() != hashes[static_cast<std::size_t>(i)]) ++mismatches;
}
expect(rollbacks >= 9990 && mismatches == 0) << std::format("{} rollbacks, {} frames differ", rollbacks, mismatches);
```

## Agent surface

The command `gongfu-studio` is the subject `gongfu` behind the tool kernel: `fighter.bake`, `fighter.check`, `fighter.embed`, `fighter.sheet`, `roster.versus`; catalog [gongfu.ops.xdef.ts](apps/gongfu-studio/gongfu.ops.xdef.ts), tasks [gongfu.ops.md](apps/gongfu-studio/src/catalog/gongfu.ops.md), `gongfu-studio mcp`; `meng` finds it at run time as its `gongfu` toolkit. A match is played by agents as a game of meng's runtime, on a person's tier (the fighting work).

## Packages

| Package | Label | What it is |
|---|---|---|
| `gongfu` | experimental | The core: a match one 1/60 s frame at a time in fixed point, with rollback; training and the computer opponent as its modules; the standard library alone |
| [gongfu.data](modules/data) | experimental | Characters and rules as files, read with every problem at its line and column; moves in numpad notation |
| [gongfu.rules](modules/rules) | experimental | The build rule: a program's fighters (looks and baked hurtboxes) carried as a module partition; a stale bake fails the build |
| [gongfu.present2d](modules/present2d) | experimental | A match drawn in 2D: skeletons with vector parts, the camera, impact profiles; a pure function of the state |
| [gongfu.studio](apps/gongfu-studio) | experimental | Making fighters: the library and the command `gongfu-studio` |
| [gongfu.devtools](tools) | experimental | `gongfu-devtools`: this repository's checks |

In depth: [docs/framework.md](docs/framework.md).

## Status

Experimental (D-199): it ships, and its top goal stands; meng's and gongfu's members are verified and closed in 0.1.0, not extended.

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

Layer 3, beside omui: the core needs only the standard library; drawing and the studio use [mlibs](https://github.com/meng-engine/mlibs), [mrender](https://github.com/meng-engine/mrender) and [hanim](https://github.com/Sunrisepeak/hanim). It depends on neither meng nor omui. Used by the fighting work in the [showcase](https://github.com/meng-engine/showcase); [meng](https://github.com/meng-engine/meng)'s total entry finds its studio.

## Licence

Apache-2.0 (`LICENSE`).
