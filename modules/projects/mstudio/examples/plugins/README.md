# Example plugins

Plugins to begin from, one of each kind a plugin can be (the design 2026-12-20 §9): each a directory of its own with its
manifest, its catalog, its code and its cases, each passing `mstudio plugin check`.

| Plugin | Role, tier | |
|---|---|---|
| [contrast](contrast) | service, script | Whether an ink reads on a paper (WCAG 2.2), and the nearest ink of the same hue that does (OKLCH): what a person, an agent or another plugin asks |
| [palette](palette) | domain, script | A project's named colours as a design the outline and the properties edit, kept with the project; every colour on every other, through `contrast` |
| [align](align) | view, script; for whoever arranges (the role `author`) | The selected nodes lined up and spread out, in any domain that says where it draws them: each gesture one change, one undo |
| [audit](audit) | view, script; for whoever reviews (the role `reviewer`) | What is likely wrong in an animation document — a shape that hardly shows, one of which nothing is drawn — each finding pressed to select its node |
| [tables](../tables) | domain, service | A project's CSV tables, in a program of its own |

The workbench's own designers ([modules/plugins](../../modules/plugins)) are script plugins of the same form, with more to
them. A built-in plugin is C++ linked into a program: [mstudio.vector](../../modules/vector) is a service of that tier,
[mstudio.project](../../modules/project) how a program names it.

```sh
mstudio plugin check examples/plugins/palette
mstudio open --plugins examples/plugins
```
