# mlibs

Domain-free libraries, pure abstract interfaces and the general toolchain under every engine of the system.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| Mathematics with the same bits on every platform: fdlibm and splitmix64, no fused multiply-add or fast-math, bits pinned over a sweep | stable | [math_test](../base/math/tests/math_test.cpp) |
| TypeScript with no tool: types blanked to JavaScript with lines and columns kept, declared data evaluated to the same JSON every time | stable | [data_test](../base/ts/tests/data_test.cpp), [strip_test](../base/ts/tests/strip_test.cpp) |
| Markdown: CommonMark 652 of 652 and md4c's other suites 156 of 156, byte for byte against md4c; 807 of 808 written back parse to the same HTML | stable | [conformance_test](../content/markdown/tests/conformance_test.cpp) |
| A conformance suite whose "unsupported" is never a pass: cases with stable ids and levels, declared against a subject | stable | [cts_test](../base/cts/tests/cts_test.cpp) |

## Start

Depend on a package (`mlibs.math = { git = "https://github.com/meng-engine/mlibs", rev = "…" }`, the commit the train names) and import it:

<!-- code: ../base/math/tests/math_test.cpp#readme -->
```cpp
math::SplitMix64 rng{1234567};
const auto first = rng.next();                       // 6457827717110365317, Vigna's reference stream
const auto keyed = math::mix64(1234567);             // the same number from the key alone
const double unit = math::unit53(first);             // [0, 1), never 1
const double wave = math::det::sin(0.5);             // the same bits on every platform
```

## Layout

| Directory | Holds |
|---|---|
| [base](../base), [gfx](../gfx), [content](../content) (in `modules/`) | Foundations (data, mathematics, geometry, stepping, networking); the device interface and shaders; text, layout, Markdown, locales |
| [tools/devtools](../../tools/devtools), [tests/features](../../tests/features) | `mlibs-devtools`, the repositories' common tool; a feature selecting one of two module partitions |
| [docs](docs) | [Design](docs/design.md), [packages](docs/packages.md), [status](docs/status.md) |

## Agent surface

mlibs has no subject of its own; the agent kernel is [magent](https://github.com/meng-engine/magent)'s (`meng.agent`). `mlibs-devtools` is a command line: its exit code says whether a rule is broken (`lint`) or a failure is new (`ci`, whose `--json` is structured).

## Status

Stable except the preview packages (`compose`, `crypto`, `delivery`, `dynamics`, `http`, `lottie`, `project`, `schema`, `signal`, `statechart`, `svg`, the `xdef` tool) and the experimental `shape`. Platforms and evidence: [docs/status.md](docs/status.md).

### Known limitations

- **Test helpers outside mtest** (foundation): `mlibs.testing` keeps three helpers until mtest has their equivalents.
- **Workspaces as projects** (foundation): `mlibs.project` is preview; its model may change in 0.1.x.

## In the system

Layer 0: depends on nothing of the system, only on the standard library and published third-party libraries; every repository depends on it. [mpal](https://github.com/meng-engine/mpal) is beside it, the system is [meng](https://github.com/meng-engine/meng). Apache-2.0 (`LICENSE`).
