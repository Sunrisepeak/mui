# mlibs.input

The one input model: what devices say, for every host, interface and game (D-419).

| What | |
|---|---|
| Events | pointer, wheel, key, text, composition (`PreeditEvent`), gamepad; each carries its device's number (0: the system's own pointer and keyboard) |
| Keys | `Key`, `Modifier`, chords written as text (`"Mod+S"`, `"Right|Up"`); `Mod` is what `set_primary_modifier` says (the interface's platform: omui sets it) |
| Gamepads | `GamepadReader`: dead zones, triggers as buttons, nothing repeated, a device that goes releases; its events go into any list that takes them |
| Bindings | `Bindings`: a key, a gamepad's button or axis, a mouse button or the pointer to a button or an axis of actions |

```cpp
import mlibs.input;

mlibs::input::Bindings b;
b.key(mlibs::input::Key::space, mlibs::input::Button{0});
const auto save = mlibs::input::parse_chord("Mod+S");
```

Users: `omui.core` (its `InputEvent` is these and the interface's own: focus, resize, close, files), `meng.input` (samples actions frame by frame). Where an event lands (hit testing, focus) is the interface's; this library knows no interface. The standard library and `mlibs.geom` (places).
