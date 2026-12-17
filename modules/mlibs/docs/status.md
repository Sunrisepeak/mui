# mlibs' labels and platforms

The labels are each package's `maturity` in its manifest; [packages.md](packages.md) has one row a package. Quality and API stability are two axes (D-189).

## Labels, with their evidence

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| The agent kernel: endpoints, sessions, subjects, history; openas policy | stable | `mlibs.agent`, `mlibs.control` | [session_test](../../base/agent/tests/session_test.cpp), [the contract's suite](../../base/agent/cts) |
| Data: JSON with pointers, xdef snapshots, TypeScript evaluated to data | stable; the xdef command-line tool is preview | `mlibs.json`, `mlibs.xdef`, `mlibs.ts`, `mlibs.xdef.tool` | [json_test](../../base/json/tests/json_test.cpp), [xdef_test](../../base/xdef/tests/xdef_test.cpp) |
| Mathematics, geometry, memory, hashing, logs and traces, stepping | stable | `mlibs.math`, `mlibs.geom`, `mlibs.memory`, `mlibs.utils`, `mlibs.simulation`, `mlibs.pipeline` | [math_test](../../base/math/tests/math_test.cpp), [simulation_test](../../base/simulation/tests/simulation_test.cpp) |
| The generic solver core | preview | `mlibs.dynamics` | [modules/base/dynamics](../../base/dynamics) |
| The device interface and shaders | stable | `mlibs.rhi`, `mlibs.shader` | [rhi_test](../../gfx/rhi/tests/rhi_test.cpp), [the device suite](../../gfx/rhi/cts) |
| Text, layout, Markdown, locales | stable | `mlibs.text`, `mlibs.layout`, `mlibs.markdown`, `mlibs.i18n` | [text_test](../../content/text/tests/text_test.cpp), [layout_test](../../content/layout/tests/layout_test.cpp), [conformance_test](../../content/markdown/tests/conformance_test.cpp) |
| What a program is made of; delivery as a host sends it | preview | `mlibs.compose`, `mlibs.delivery` | [compose](../../base/compose), [delivery](../../base/delivery) |
| Workspaces as projects | preview | `mlibs.project` | [the project model](../../base/project) |

## Platforms

Linux x64, macOS arm64, Windows x64 and the Web are first-class; Linux arm64 and Android are second. Each capability's verification state on each platform is the system's table, `docs/release.platforms.xdef.json` in [mui](https://github.com/Sunrisepeak/mui). A package that needs a platform's API says so in its manifest (`platforms`).

## Known limitations

Each names the level it is solved at (D-179: foundation, part, specialised, application).

- **Test helpers outside mtest** (foundation): `mlibs.testing` keeps three helpers (kept output directories among them) until mtest has their equivalents, then goes.
- **Workspaces as projects** (foundation): `mlibs.project` is preview; its model may change in 0.1.x.
