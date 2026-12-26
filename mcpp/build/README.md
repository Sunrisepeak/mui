# omui.build

omui's build plugins, one package: a `build.mcpp` imports the module its package needs.

```toml
[build-dependencies]
omui.build = { path = "…/mcpp/build", host-module = true }
```

| Module | What it gives |
|---|---|
| [`omui.build.contracts`](src/contracts) | Contracts to C++ partitions, script stubs and schemas |
| [`omui.build.embed`](src/embed) | Data files carried in the program |
| [`omui.build.closure`](src/closure) | The registry of the components an application's scripts name |
| [`omui.build.toy`](src/toy) | The `dist-toy` pack format: a Bilibili Toy package, or a static page |
| [`omui.build.plan`](src/plan) | What the plugins share, for a plugin of one's own |

Each edge names the generator and every file it reads, so a change regenerates what depends on it and nothing else. When to use which: [mcpp](../README.md).
