# mlibs' labels, platforms and limits

The labels are each package's `maturity` in its manifest; [packages.md](packages.md) has one row a package. Quality and API stability are two axes.

## Labels, with their evidence

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| Data: JSON with pointers, xdef snapshots, TypeScript evaluated to data | stable; the `xdef` tool is preview | `mlibs.json`, `mlibs.xdef`, `mlibs.ts`, `mlibs.xdef.tool` | [json_test](../../base/json/tests/json_test.cpp), [xdef_test](../../base/xdef/tests/xdef_test.cpp) |
| Mathematics, geometry, memory, small tools, stepping, input | stable | `mlibs.math`, `mlibs.geom`, `mlibs.memory`, `mlibs.utils`, `mlibs.simulation`, `mlibs.pipeline`, `mlibs.input` | [math_test](../../base/math/tests/math_test.cpp), [simulation_test](../../base/simulation/tests/simulation_test.cpp), [input_test](../../base/input/tests/input_test.cpp) |
| The device interface and shaders | stable | `mlibs.rhi`, `mlibs.shader` | [rhi_test](../../gfx/rhi/tests/rhi_test.cpp), [the device suite](../../gfx/rhi/cts) |
| Text, layout, Markdown, locales | stable | `mlibs.text`, `mlibs.layout`, `mlibs.markdown`, `mlibs.i18n` | [text_test](../../content/text/tests/text_test.cpp), [layout_test](../../content/layout/tests/layout_test.cpp), [conformance_test](../../content/markdown/tests/conformance_test.cpp) |
| Composition; delivery as a host sends it; projects | preview | `mlibs.compose`, `mlibs.delivery`, `mlibs.project` | [compose](../../base/compose), [delivery](../../base/delivery), [project](../../base/project) |
| The generic solver core | preview | `mlibs.dynamics` | [dynamics](../../base/dynamics) |

## Platforms

Linux x64, macOS arm64, Windows x64 and the Web are first-class; Linux arm64 and Android are second. A package that needs a platform's API says so in its manifest (`platforms`). The verification state of a capability on a platform is one of real hardware, software, unverified or unsupported.

## Known limitations

Each names the level it is solved at (foundation, part, specialised, application).

- **Test helpers outside mtest** (foundation): `mlibs.testing` keeps three helpers (kept output directories among them) until mtest has their equivalents, then goes.
- **Workspaces as projects** (foundation): `mlibs.project` is preview; its model may change in 0.1.x.
- **Parts drawn flat** (part): `mlibs.shape` has one thickness and no solids, fillets or assemblies.
- **A host's name for `Link`** (foundation): `mlibs.http`'s client WebSocket takes an address as numbers on a system.
- **Keys on the Web** (foundation): there is no keyring there; keeping a key in the origin's storage is not done.
- **Formats of a face** (part): `mlibs.text.subset` cuts TrueType only, empties glyphs without renumbering and writes no WOFF2.
- **One tempo a sound** (part): `mlibs.signal` finds no bar or downbeat.

### Closure exceptions

- **5**: mlibs is libraries without operations of their own: the projects' catalogs are served by magent's kernel (`meng.agent`), and mlibs' programs (`xdef`, `ops-gen`, `schema-gen`, `mlibs-devtools`, `omui-shader`) are commands without a catalog.
