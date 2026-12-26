# Meng Studio's plugin framework

What a plugin is made and held to with (the design 2026-12-20 §16, §17's `sdk/`): the template `mstudio plugin new` writes is the core's (`mstudio:scaffold`); the suite a plugin passes is here.

| Package | |
|---|---|
| [cts](cts) | `mstudio.plugin.cts`: the plugin suite — manifest, decided operations, commands headless, undo, views' ids, budget, state across a reload, the author's level, the plugin's own cases, a domain's design — which `mstudio plugin check` runs |
