# Closure

Each project's closure checklist (release plan §5.1, gate 3): stable and preview projects pass all ten items, experimental ones the four starred. Every cell is read from the repository by the `closure` command of the repositories' tool (mlibs.devtools); do not edit. ✓ passed, ○ owed, exempt an exception said, — not required.

| Project | Label | 1★ definition and features | 2 API review | 3 errors | 4★ agent surface | 5 ops and tasks | 6★ tests | 7 benchmarks | 8 side by side | 9 independent use | 10★ known limitations |
|---|---|---|---|---|---|---|---|---|---|---|---|
| mlibs | stable | ○ | ✓ | ✓ | ✓ | ○ | ✓ | ✓ | ✓ | ○ | ○ |
| mrender | stable | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ○ | ✓ |
| hanim | stable | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ○ | ✓ |
| omui | stable | ✓ | ✓ | ✓ | ✓ | ✓ | exempt | ✓ | ○ | ○ | ✓ |
| meng | stable | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ○ | ○ | ✓ |
| gongfu | experimental | ✓ | — | — | ✓ | — | ✓ | — | — | — | ✓ |
| meng | experimental | ✓ | — | — | ✓ | — | ✓ | — | — | — | ✓ |

48 passed, 10 owed.

## Owed

- **mlibs**, 1 definition and features: the line under the title is not one sentence (and 1 more)
- **mlibs**, 5 ops and tasks: no operation catalog (*.ops.xdef.ts)
- **mlibs**, 9 independent use: probe features-consumer builds from paths; from published packages once RC3.1 publishes them
- **mlibs**, 10 known limitations: no Known limitations section
- **mrender**, 9 independent use: probe hanim-play-consumer builds from paths; from published packages once RC3.1 publishes them
- **hanim**, 9 independent use: no out-of-tree probe (tools/ci/*/mcpp.toml.in)
- **omui**, 8 side by side: no claim in the ledger dated from 2026-11-15
- **omui**, 9 independent use: probe omui-hanim-consumer builds from paths; from published packages once RC3.1 publishes them
- **meng**, 8 side by side: no claim in the ledger dated from 2026-11-15
- **meng**, 9 independent use: probe hanim-play-consumer builds from paths; from published packages once RC3.1 publishes them
