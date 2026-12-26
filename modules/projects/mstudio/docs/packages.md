# Meng Studio's packages

The core is in `src/`, the packages in `modules/`, the programs in `apps/`, this repository's tools in `tools/`.

| Package | Label | What it is |
|---|---|---|
| `mstudio` (the root's [src](../src)) | preview | The core, without omui: plugins' manifests (`plugin@1`), the workbench's layout (`workbench@1`) and a plugin's cases (`cases@1`), declared with `mstudio/define`; a new plugin's template; the plugin host, the workbench and its catalog as the design's slices arrive ([in depth](workbench.md)) |
| [mstudio.plugin.cts](../modules/plugin/cts) | preview | The plugin suite: manifest, decided operations, commands headless, undo byte for byte, views' explicit ids, budget, state across a reload, the author's level, the plugin's cases, a domain's design; `mstudio plugin check` runs it |
| [mstudio.assets](../modules/assets) | preview | A project's assets: `asset@1` descriptions, a content-addressed store beside the history, image and font importers that replay to the same bytes, the asset browser |
| [mstudio.vector](../modules/vector) | preview | The vector operations: the subject `vector` makes shapes and pen paths, reads and edits anchors and handles, and combines, offsets and transforms paths, as SVG path data over mlibs.geom; the vector tools (the plugin `vector.tools`) write what it answers through a domain's property of type `path` |
| [mstudio.part](../modules/part) | experimental | Parts designed in Meng Studio: the `part@1` document (a constrained sketch, combined regions, a thickness) and the subject `part` over it — drawn, dimensioned, measured in closed form, written as STL, SVG and DXF — with the part designer (the plugin `part.designer`); not in the Web page yet |
| [mstudio.editors](../modules/editors) | preview | The window and the editors any design is seen and changed with: outline, preview, properties, keys, curves, timeline, history ([design](workbench.md#the-editors-and-the-window-mstudioeditors)) |
| [mstudio.project](../modules/project) | preview | A project opened as a workbench: its domains, each by feature, the designers carried with the program, its plugins, its layout as the person left it; what the command and the page both open |
| [mstudio.designer](../modules/designer) | preview | The designer: `design.*` and its catalog, the history, previews and variants, the timeline, the show; it fills omui's designer slot and passes its suite |
| [mstudio.workspace](../modules/workspace) | experimental | Live Design across domains: an interface's and an animation's documents in one workspace under one history |
| [mstudio.cli](../apps/mstudio) | preview | The command `mstudio`: `new`, `check`, `render`, `open`, `work list`, `work cut`, `work still`, `work film`, `plugin new`, `plugin check`, `plugin dev`, `plugin index`, `plugin list`, `pack`, `install`, `design sync`, `design film`, `agent`, `mcp` |
| [mstudio.page](../apps/mstudio-page) | experimental | The workbench in a browser, over a project the page's own store keeps |
| [mstudio.player](../apps/mstudio-player) | preview | The development player: omui's player with the designer linked (`mstudio-player --manifest DIR --dev`) |
| [mstudio.devhost](../apps/mstudio-devhost) | stable | The development host for C++ applications (`mstudio-devhost --project DIR`) |
| [examples/plugins](../examples/plugins) | preview | Four script plugins to begin from, one of each role: `contrast`, `palette`, `align`, `audit`; not packages, directories a workbench opens |
| [mstudio.example.tables](../examples/tables) | preview | A project's CSV tables as a designed subject in a program of its own: the service plugin to begin from |
| [mstudio.example.live_design](../examples/live-design) | stable | A subscription settings page designed live by an agent ([examples](../examples/README.md)) |
