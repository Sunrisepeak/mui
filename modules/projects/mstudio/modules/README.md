# Meng Studio's modules

Each is a package of its own for a stated reason (the design 2026-12-20 §17); the core is the repository's root (`mstudio`, without omui).

| Package | |
|---|---|
| [designer](designer) | `mstudio.designer`: Live Design's designer — the `design.*` verbs in omui's designer slot, an interface's view documents as a design's sources, the show and the film; it links omui's player, which the core does not |
| [workspace](workspace) | `mstudio.workspace`: one design over several domains' sources (an interface's views beside hanim's documents) under one history; it takes hanim.studio and the designer, which the core does not |
| [assets](assets) | `mstudio.assets`: a project's assets — `asset@1` descriptions, the content-addressed store, image and font importers; it reads and writes images, which the core does not |
| [vector](vector) | `mstudio.vector`: the vector operations, the subject `vector` — shapes, pen paths, anchors, combinations and offsets as SVG path data; it takes Clipper2 (mlibs.geom's `outline`), which the core does not |
| [part](part) | `mstudio.part` (experimental): parts designed in Meng Studio — the `part@1` document (a constrained sketch, combined regions, a thickness) and the subject over it; it takes mlibs.shape, which the core does not |
| [plugins](plugins) | the workbench's own script plugins (no packages): [animation](plugins/animation), the timeline designer; [machine](plugins/machine), the state machine designer; [vector](plugins/vector), the vector tools |
| [plugin](plugin) | `mstudio.plugin.cts` (in [plugin/cts](plugin/cts)): the plugin suite `mstudio plugin check` runs; it reads views with omui's view documents, which the core does not take |
| [project](project) | `mstudio.project`: a project opened as a workbench — its built-in domains, each by feature, its plugins, its layout — the one way both the command and the page open one; it takes hanim's, meng's and the canvas' domains, which the editors do not |
| [editors](editors) | `mstudio.editors`: the generic editors over the design service (the outline, the preview) and the workbench's window; it draws with omui, which the core does not use |
