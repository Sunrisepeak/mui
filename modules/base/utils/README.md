# mlibs.utils

Small domain-agnostic tools that are not libraries of their own yet, one directory each under `src/`. Each keeps its module name, so a tool that grows into its own library moves out with no `import` changed, only the dependency key (`mlibs.utils` → its own).

| Tool | Module | |
|---|---|---|
| [hash](src/hash/README.md) | `mlibs.hash` | FNV-1a (64 and 32 bit): determinism hashes, content hashes, cache keys, generated ids; SHA-256 where another tool states a digest — the one implementation (lint `hash`) |
| [base64](src/base64/README.md) | `mlibs.base64` | RFC 4648 base64: pictures in JSON and SVG, read back by the command line — the one implementation |
| [version](src/version/README.md) | `mlibs.version` | Versions compared (`0.1.10` after `0.1.9`, a pre-release before its release) — the one implementation, for the launcher and the release tool |
| [names](src/names/README.md) | `mlibs.names` | The nearest name for a typo ("did you mean `x`?") — the one implementation, for every reader of names a person or an agent wrote |
| [size](src/size/size.cppm) | `mlibs.size` | Where a program's bytes go: a WebAssembly program's or an ELF program's sections, its code by owner (a C++ module, a namespace, a C library by its prefix) and its largest functions — for `check size` (mlibs.devtools) and omui-gen's page split |
| [ascii](src/ascii/README.md) | `mlibs.ascii` | ASCII text without a locale: spaces, digits, letters and their lower case, equal without case, trimmed, hex digits — the one implementation |
| [quote](src/quote/README.md) | `mlibs.quote` | A text written as a JSON string or into HTML/XML — the one implementation (lint `owner`) |
| [utf8](src/utf8/README.md) | `mlibs.utf8` | A code point written as UTF-8 — the one implementation (lint `owner`); decoding and Unicode's properties are `mlibs.unicode`'s |
| [apart](src/apart/README.md) | `mlibs.apart` | Data a program carries apart: the mark a generator writes before a region the program never reads itself (a shader's text), which the packer finds, takes out and writes beside the program — the one mark |
| [message](src/message/README.md) | `mlibs.message` | A message's words and values (`{}` each) without a locale: what libraries a Web page links say their errors with, where `std::format` would bring `std::locale` (≈ 368 KB of a page) |
| [log](src/log/README.md) | `mlibs.log` | Categories, filters, sinks, record history and invariants |
| [trace](src/trace/README.md) | `mlibs.trace` | Spans, counters and marks; Chrome trace JSON; per-span statistics; near-free while off |
| [stats](src/stats/README.md) | `mlibs.stats` | Quantiles by the nearest rank, a run's summary, frames as a display showed them (the lows, the refreshes missed) and their gate — the one implementation |
| [error](src/error/error.cppm) | `mlibs.error` | One shape for every engine's errors: a domain's code, a message, where it concerns, the errors beneath it, and the way out each code says |
| [time](src/time/time.cppm) | `mlibs.time` | Time types and exact conversions: continuous seconds, exact flicks, frame rates as ratios |
| [testing](src/testing/README.md) | `mlibs.testing` | What test programs share beyond mtest: a scratch directory kept after the run, the target's constants, work on a thread's stack, pinned hashes |

Depends on: the standard library alone; it is the bottom of the base layer, so any package may use it.

**Every tool is built**, without a feature per tool. The tools are small and need nothing but the standard library, while a feature per tool would give this package a different feature set for each selection of members: mcpp then compiles it again, and everything that imports it, whenever a command selects other members than the last one did (measured: `build --workspace`, then `test`, then `build` again recompiled the whole graph each time). `mlibs.testing` is for test programs only: lint `testing` allows `import mlibs.testing` under `tests/` alone, so no artifact carries it.

**Admission**: domain-agnostic, small, no third-party dependency to isolate, not published on its own. **Leaving**: a cohesive API of its own that others use (the graduation criteria of [the design](../../mlibs/docs/design.md)), or a third-party dependency of its own.
