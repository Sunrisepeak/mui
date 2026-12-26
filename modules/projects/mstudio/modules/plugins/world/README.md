# world.panel — a world played from the editor

This is a script plugin of Meng Studio's workbench (view role, the world plan's WO15). It shows a world document of meng's (the built-in domain `meng.world`: meng.runtime's one subject `world`) with Play, Step and Stop, its seats a row each with who sits in it, and the events of its consequences.

The plugin reads the world as an agent does — `world.state` for the seats of the world played, `world.consequences` for what its design leads to — and plays it only through the subject's own requests. The person sits in a seat with the view's Sit and Leave, which are Meng Studio's `studio.sit` and `studio.leave`: the kernel's `sit` and `leave` through the person's own session, so the seat is the person's and never the plugin's.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `world-panel` shows a world
mstudio plugin check modules/plugins/world                 Meng Studio's suite on it
```

## Beside it

- The outline, the properties and the timeline read the same world at the same addresses (`yard/entities/crate`); the timeline's markers are the events of its consequences.
- The 3D designer (`scene.designer`) shows its entities and moves, turns and sizes them through the kernel's `place` (`at`, `turn`, `scale`).
- A playtest is the world played from its document while the document stays designed: sit in a player's seat, act and step, and check `world.consequences` and the world's expectations.

## Acceptance

The plugin's cases (`world.panel.cases.xdef.ts`) run over `fixtures/`, a world with a floor, a crate that falls onto it and a hero with a player's seat: no seats while it is not played and the crate's landing among the events; the world played with its one seat, a step, stopped. [world_editor_test](../../../apps/mstudio/tests/cli/world_editor_test.cpp) runs the editors headless over a world: the 3D designer moves the crate and the person's undo gives the bytes back; the outline, the properties and the timeline read the world; it is played and its seat sat in.
