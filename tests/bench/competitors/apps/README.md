# showcase.bench.competitors.apps

omui's side of the whole-application comparisons: a hello, a counter, a live board and a 10,000-row list, the same as written in Slint, Flutter and NSH, measured from outside their processes.

```sh
showcase-devtools bench apps --build-only
showcase-devtools bench apps --no-build --rounds 10 --xvfb PATH
```

| Path | What |
|---|---|
| `src/` | omui's apps; the world is the package's feature (`full`, `app`, `lean`, `minimal`) |
| `slint/`, `flutter/`, `nsh/` | their apps, pinned |
| [apps.bench.xdef.json](apps.bench.xdef.json) | the sides and their pins |

Method, results and what is not measured are in [the document](../../../../showcase/docs/benchmarks/apps.md). The harness needs each side's toolchain and an X server; it is for Linux.
