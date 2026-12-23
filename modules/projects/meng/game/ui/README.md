# meng.ui

A game shown in an interface: the bridge between the game layer and omui, and the only meng package that knows omui (D-162; lint `project-dag`).

The game is the engine's and runs on its own ([meng.runtime](../runtime)); an interface is one way to show it.

## A game's window: `meng.ui.game` (feature `game`)

The component that plays a game holds the same `Runtime` a headless program holds, steps it on the interface's clock and gives each step the person's input — the owner's stepping, the owner's seat. A game says only what is its own:

```cpp
struct Yard {
    using Play = yard::Play;                              // meng.runtime's rules, with `begin(heading)`
    static constexpr std::string_view name = "yard-field";
    static mlibs::input::Bindings bindings();             // keys, mouse, gamepad
    std::expected<std::unique_ptr<Picture>, std::string> picture(const yard::State&, std::string_view heading);
    void after(const yard::State&);                       // its HUD
    // optional: sound(state), static constexpr LookRates look_rates (the mouse as two axes), failed(why)
};

return omui::run(meng::ui::game_app<Yard>(omui::AppSpec{.id = "org.example.yard", .title = "Yard"}, {.record = "session.yard"},
                                          [](omui::Element world) { world.id = "field"; return omui::column({}, {std::move(world), hud()}); }),
                 options);
```

A picture has a `shape` (its label, size, whether the mouse looks about it, whether it is cells) and draws a state on the reference (`draw(state, alpha)`); with `draw(state, frame)`, `texture()` and `leave()` it is drawn on the host's device where there is one, at the node's own pixels; with `keep(state)` it is drawn at every frame the display shows, between the last two steps. Sounds are played through the system's output (`Output`: speakers, silent or none).

What the window played is the game with no window: each step's input is recorded (`record`), and `meng::runtime::replayed<yard::Play>` plays the recording with no omui in the program to the same bits.

## Its parts

A game shown otherwise (more beside it, another clock) takes them by themselves.

- **The pacer:** it wakes at the next step due on the runtime's clock, takes every step due, and asks for frames while it runs. The clock is virtual under the headless host, so a headless second is exactly 120 steps. A stall past its catch-up is not owed afterwards. Its clock's `scale` is slow motion; `alpha` is the fraction between two steps, for drawing.
- **Events:** a key reaches `meng.input` by its code (`code(Key)` for bindings). The pointer arrives within the game's area, 0 to 1 across and down, and a click as a mouse button. Losing focus lets go of everything. What the game does not take (text, an input method's composition) stays the interface's (D-76).

## A world in an interface: `Viewport`

The node of the UI tree where a world is (the plan's §4.3, R3). Layout, hit testing and semantics know where the world is; the node says which subject it shows, and the world's own questions go to that subject, found beside the interface (`subjects`) for as long as the node shows it. The picture is drawn elsewhere — the renderer's mesh pass, a field — and the node names it in its display list (`external_texture`), so the same node shows on a device (a texture) and with no device (pixels).

```cpp
omui::Element e;  e.type = &omui::component_type<meng::ui::Viewport>();  e.id = "world";
// once mounted:
auto* viewport = runtime.component<meng::ui::Viewport>(runtime.find("main/world"));
viewport->show({.label = "the yard", .subject = &world_subject, .pixels = [&] { return picture.view(); }, .width = 320, .height = 180});
viewport->changed();                       // each time the picture is drawn again
viewport->within(local_point);             // a place of the node as a place of the picture, 0 to 1
```

![a headless interface's frame: a title, and under it a floor and a ball drawn by the mesh reference](media/viewport.png)

Drawn by `tests/viewport_test.cpp` with no window and no device: the yard by `mrender.mesh`'s reference, shown in the headless host's frame — at 25 places the frame is the picture to the level; the pixel under the ball is the viewport's node; the semantic tree has the node by its label with the subject's name as its value.

**The pointer kept to the world** (R5). A viewport shown with `look` takes the pointer at a press: the host holds it (SDL's relative mode; the headless host always can), it no longer crosses the interface, and every pointer event goes to the viewport with how far the hand moved. The movement gathers until the game takes it:

```cpp
viewport->show({.label = "the yard", .look = true});
// each step of the game:
const omui::Point looked = viewport->take_look();   // logical pixels since the last time: x right, y down
if (!viewport->holds_pointer()) { /* the person let go: Escape, or the window lost focus */ }
```

It is a capability asked of the host (`omui::Services::lock_pointer`): one that cannot says no and nothing changes. Escape is the person's way out and is not handed to the game.

**From a pixel on to the world.** An agent that asks the interface what drew a pixel (`ui.drew`) is told the node, and — where the node is a viewport — what it shows there: the subject to ask next, the place in its picture, and what the world itself says is at that place (`Shown::describe`, the game's: here the reference's id buffer):

```json
{"node": "main/world", "shows": {"subject": "world", "at": [0.5, 0.5], "there": {"instance": 2, "triangle": 1696}}}
```

**Hosts.** The headless host and the SDL3 host show a viewport's picture: by the CPU from its pixels; on a device the SDL3 host sends the pixels to a texture of its own when the picture's number changes. **Not yet:** a world drawn on the host's own device shown from its texture with no copy; the Web and Android hosts; the Web host's pointer lock (it says it cannot).

