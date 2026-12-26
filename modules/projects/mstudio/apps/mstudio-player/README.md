# mstudio.player — the development player

`mstudio-player` is omui's player program (`omui.entry.player`'s main, as `omui-player`) with Meng Studio's designer linked (D-294): `mstudio-player --manifest DIR --dev` runs a TypeScript application in development mode as its own designer (D-149) — the `design.*` verbs, the history, previews and variants, the timeline, the show. `--design-film DIR` and `--design-verb VERB` ask the designer headless.

omui does not depend on it. The package offers itself in its manifest (`[package.metadata.omui.contributes] dev-player = "mstudio-player"`), and `omui dev` finds it in the project's dependency graph at run time (D-313): with it, `omui dev` builds and starts it in its own package's directory, the application given by its absolute directory; without it, `omui dev` runs the application's own player in development mode (hot reload and the agent endpoint) and says how to add Meng Studio.

The designer it links keeps omui's designer slot contract ([omui.player.cts](../../../omui/modules/player/cts)), run by [mstudio.designer](../../modules/designer)'s tests.
