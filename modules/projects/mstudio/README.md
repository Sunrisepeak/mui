# Meng Studio

People and agents design one project together, an application, an animation, a film or a world, and the work itself plays back and becomes a film.

![The window on the film One Dot: its shots on the canvas, the properties of what is chosen, and three agents at work, each marked where they are](media/window.webp)

1. **Code is everything. Everything is code.** An interface, a film and its sound, the studio's own status bar: each is source in the project. What a hand drags is written into the same code.
2. **Live design, all in one.** What runs is the canvas: a change is on screen in the next frame, its state kept. The making plays back as a film.
3. **Agents do it. You review it.** Agents write the code, each under its own name. You see it happen, mark what should be otherwise, decide, and take back what you like.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| The application is its own designer: an agent sends TypeScript or operations, and the edit is on screen the frame after its answer | preview | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| A project is code and data in one layout, whatever it is of, made by one command | preview | [project_test](apps/mstudio/tests/cli/project_test.cpp), [One Dot](examples/one-dot) |
| People and several agents at once: each act seen as it is done, decided, and taken back by its author | preview | [workbench_test](tests/workbench_test.cpp), [acceptance_test](apps/mstudio/tests/cli/acceptance_test.cpp) |
| The work becomes a film, played again from its record in any size, theme and language | preview | [work-films](docs/work-films.md) |
| Every editor is a plugin, built in, a script or a program of its own, held to its effects and budget | preview | [plugins](modules/plugins/README.md), [service_test](tests/service_test.cpp) |

## Start

```sh
mstudio new hello                 # a project whose film renders as it is
mstudio open --dir hello          # its window: for you, and for every agent that joins
mstudio render --dir hello        # hello/out/film.webm: the same bytes from the same code
mstudio agent call hello '{"op":"subjects"}' --actor agent:ada    # an agent joins under its own name
```

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | The core, without an interface: plugins, layout, the workbench and its history |
| [modules](modules) | Editors, designer, projects, assets, vector, parts, script plugins ([each](docs/packages.md)) |
| [apps](apps) | The command `mstudio`, the page, the development player and host |
| [docs](docs) | [The design](docs/design.md), the workbench in depth, the command |
| [examples](examples), [tools](tools) | Projects to begin from; this repository's checks |

## Agent surface

One protocol serves a person's window, an agent's session and a command line: each request is decided and kept, and an edit answers its `undo`. Subjects: `workbench`, `project`, `design`, each domain's own, and `mstudio`, the command ([operations](apps/mstudio/mstudio.ops.xdef.ts)). `mstudio mcp` offers them as tools.

## Status

Preview; the page and parts are experimental ([docs/status.md](docs/status.md)). Layer 5: it depends on [magent](https://github.com/meng-engine/magent), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui) and [meng](https://github.com/meng-engine/meng). Apache-2.0.
