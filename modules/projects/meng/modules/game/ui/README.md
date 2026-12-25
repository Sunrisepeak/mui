# meng.ui

The bridge between the game layer and omui, and the only meng package that knows omui. The game is the engine's and runs on its own ([meng.runtime](../runtime)); an interface is one way to show it. Detail: [game](../../../docs/game.md).

```cpp
return omui::run(meng::ui::game_app<Yard>(omui::AppSpec{.id = "org.example.yard", .title = "Yard"}, {.record = "session.yard"},
                                          [](omui::Element world) { world.id = "field"; return omui::column({}, {std::move(world), hud()}); }),
                 options);
```

| It offers | |
|---|---|
| `meng.ui.game` (feature `game`) | A component that steps the game on the interface's clock and gives it the person's input; what was played is recorded and replayed with no window |
| `Viewport` | The node where a world is: layout, hit testing and semantics, the subject it shows, the pointer held for looking |
| The pacer | Due steps on the clock, `scale` for slow motion, `alpha` for drawing between steps |

A game says only its picture, bindings and HUD. An agent asking `ui.drew` at a pixel is told the node and what the world has there.

![A headless interface frame with a floor and a ball drawn by the mesh reference](media/viewport.png)

## Edges

A picture is pixels, or a texture on a device the host has. Not yet: drawing on the host's own device with no copy, the Web and Android hosts, pointer lock on the Web. A host that cannot lock the pointer says so.

`tests/viewport_test.cpp` draws a world in the headless host's frame with no window or device.
