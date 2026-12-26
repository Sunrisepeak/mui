# modules

omui's packages above its root package `omui.core` ([src/](../src): the runtime, the view and the semantic tree), a directory each; the directory is the package name's last segments (`omui.host.sdl3.gpu` is `host/sdl3/gpu`). The programs are in [apps/](../apps). One row a package with its label: [docs/packages.md](../docs/packages.md).

| Directory | Package |
|---|---|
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
| [components](components) | `omui.components.*`: the base components, Markdown, the canvas, and what editors are made of (curve, graph, manipulate, timeline, viewport) |
| [host](host) | `omui.host.*`: headless, SDL3 and its GPU path, Web, terminal, Android |
| [cts](cts) | `omui.cts`: the specification's level S |
| [reflect](reflect) | `omui.reflect`: C++26 reflection (experimental) |
