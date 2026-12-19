# modules

omui's framework packages, a directory each; the directory is the package name's last segments (`omui.host.sdl3.gpu` is `host/sdl3/gpu`). The component library is [components/](../components), the component works [gallery/](../gallery), the tools [tools/](../tools). One row a package with its label: [docs/packages.md](../docs/packages.md).

| Directory | Package |
|---|---|
| [core](core) | `omui.core`: signals, verbs, input events, JSON, diagnostics, tasks |
| [semantic](semantic) | `omui.semantic`: the semantic tree, its snapshots, deltas, queries, actions, waits and checks |
| [view](view) | `omui.view`: the retained view runtime |
| [viewdoc](viewdoc) | `omui.viewdoc`: view documents |
| [expr](expr) | `omui.expr`: expressions for bindings |
| [theme](theme) | `omui.theme`: themes as data |
| [agent](agent) | `omui.agent`: the agent endpoint, its catalogs and their tasks |
| [accessibility](accessibility) | `omui.accessibility` and its bridge |
| [native](native) | `omui.native`: native modules scripts call |
| [abi](abi) | `omui.abi`: the C ABI (`openmui.h`) |
| [lang](lang) | `omui.lang`, `lang.js`, `lang.ts`: the script binding |
| [player](player) | `omui.player` and the designer slot's suite `player/cts` |
| [sdk](sdk) | `omui.sdk`: the umbrella (`import omui;`) |
| [host](host) | `omui.host.*`: headless, SDL3 and its GPU path, Web, terminal, Android |
| [entry](entry) | `omui.entry.player`, `omui.entry.launcher`: the programs |
| [cts](cts) | `omui.cts`: the specification's level S |
| [reflect](reflect) | `omui.reflect`: C++26 reflection (experimental) |
