# The smallest terminal application, side by side

The same counter (a count and two buttons, Tab and Enter, the mouse where the library has one) in ratatui, FTXUI and Ink, built at pinned versions as each ecosystem builds a release, stripped, and weighed beside omui's [terminal tiers](../../../tests/size/terminal): the first without an agent endpoint, the second ([terminal-agent](../../../tests/size/terminal-agent)) with it. Verdicts are lines of the lead ledger (`terminal.size.counter.*`).

| Side | What |
|---|---|
| `ratatui/` | ratatui 0.30.2 on crossterm 0.29.0; two bordered paragraphs and their hit test |
| `ftxui/` | FTXUI v7.0.3, two buttons in a horizontal container, full screen |
| `ink/` | Ink 8.0.0 with React 19.3.1 on Node 26.7.0; no mouse |

The sides are in [competitors/terminal](../../../tests/bench/competitors/terminal). The harness that builds all three is not written: the figures were taken by hand.

## How it is measured

- **omui:** `check size --native -p omui.size.terminal --budget tests/size/terminal/size.budget.xdef.json`, the workspace's `small` profile (`-Oz`, NDEBUG), then `strip --strip-all`. Both tiers take the system's C++ runtime.
- **ratatui:** `cargo build --release --locked` (link-time optimisation, one code unit), stripped.
- **FTXUI:** CMake release with the system's GCC 13.3 and shared libstdc++, stripped.
- **Ink:** `npm ci --omit=dev`, and an esbuild bundle of three files.

*Program* is the application's own files; *at run time* adds every file a Linux system does not have. libc, libm, libgcc_s, libstdc++ and fonts are not counted; Node's binary (147,887,312 B) is counted for Ink. Every side was run on a pseudo-terminal and driven before it was weighed.

## Results

Linux x64, GCC 16.1 for omui. The first tier's bound is 1,000,000 B, the second's 2,000,000 B.

| side | program B | at run time B |
|---|---:|---:|
| omui, first tier (`-fno-exceptions -fno-rtti`, unwind tables kept) | 972,824 | 972,824 |
| omui, second tier (`-fno-rtti`, agent endpoint) | 1,975,432 | 1,975,432 |
| FTXUI 7.0.3 | 334,208 | 334,208 |
| ratatui 0.30.2 | 622,424 | 622,424 |
| Ink 8.0.0 | 679,267 | 148,566,579 |

Both tiers are within their bounds (loaded 962,456 and 1,964,801 B). Against FTXUI the first tier is 2.9 times the bytes: behind. Against Ink with its Node it is far smaller. No other side has the second tier's endpoint, which costs about 1 MB over the first.

## Where the first tier's bytes are

Loaded bytes by concern, each symbol with its unwind entry, a standard template charged to the first of our types it is instantiated with:

| concern | B |
|---|---:|
| view, core, components | 347,648 |
| the standard library (`std::format` and its tables, containers) | 124,923 |
| layout, pipeline, motion | 98,929 |
| text (one Unicode trie of 24,000 B, `mlibs.text`, SheenBidi) | 96,763 |
| terminal host and cells | 55,610 |
| semantic tree | 40,220 |
| agent without an endpoint (authority checks) | 21,637 |
| other libraries | 66,044 |
| what no symbol holds (literals, exception tables, unwind index, dynamic linking) | the rest |

## What brought it under

An application of this tier neither throws nor catches: exceptions and RTTI are off (`[profile.small]`), and `meng.agent`'s command host is behind its feature `host`, so `mcpplibs.cmdline` is not built. `TF_DISABLE_EXCEPTION_HANDLING` tells taskflow. The second tier keeps exceptions: it reads JSON with `nlohmann.json`, which aborts where it would throw. An application made by `omui new --template app-terminal` builds the first tier with the same flags.

Also cut: only the primitives a program names are registered; the view's pixel parts (effects, morphs, the image reader) and the agent's captures are read at slots a terminal program does not install; the Unicode tables are one trie.

Ruled out: one package without exceptions (GCC refuses to import `std` across the dialects); link-time optimisation (this GCC has none); identical-code folding with gold or lld (both end larger); taking `std::format` off the path (97 linked functions in about 15 packages call it). The linker keeps about 11 KB of unreferred string literals; `ld.lld` would drop them, and mcpp's GCC project has none.
