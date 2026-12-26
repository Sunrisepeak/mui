# omui.ui.window

The framework's own window frame (D-75).

```cpp
import omui.ui.window;

omui::window_frame({.title = "Notes"}, {content…});                                  // buttons where the system puts them
omui::window_frame({.title = "Notes", .controls = "start", .look = "traffic"}, {…});  // at the start, as circles
omui::window_frame({.title = "Notes"}, my_bar(), {content…});                         // the application's own title bar
```

| | |
|---|---|
| `window_frame` | shadow, rounded edge, title bar and buttons in a framework-drawn window; only its content in a native one. Its title bar moves the window and its edges resize it, through the system (`window_area_at`), so snapping still works; a double click maximizes or restores, a right click asks for the system's window menu (`window.menu`). Maximized, tiled, fullscreen: no shadow, no corners; a restore button when maximized; inactive: muted. Actions `minimize`, `toggle_maximize`, `close`. |
| `caption_button` | minimize, maximize, restore, close — a glyph button (`standard`) or a coloured circle (`traffic`); named in the person's language (en, zh-Hans, zh-Hant). |

`controls` and `look` are `system` unless said: at the start as circles where the host says the system puts them there (macOS), else at the end as glyph buttons.

## An application's own bar

With `bar`, the first child of the frame is the title bar: it spans from edge to edge at the title bar's height, rounded as the frame's top corners, and the buttons are drawn over it. Its empty parts move the window (a double click and a right click as above); what can be operated in it is operated. The title stays the window's accessible name. In a native window it is the first row of the content, and there are no buttons.

The buttons' room is the window's to say and the bar's to keep clear: `omui::window().room_start()` and `room_end()` in C++, followed as they change; a view document takes `omui::window().bar_room` (`{"start", "end"}`, logical pixels) as a `"provided": true` signal of type `map` its host gives. What keeps the room does not shrink (`shrink: 0`), so a narrow window takes it from the rest of the bar.

```cpp
omui::Element my_bar() {
    return omui::row({.align = "center"}, {omui::box({.width = omui::derive([] { return omui::window().room_start(); }), .shrink = 0.0f}), …,
                                           omui::box({.width = omui::derive([] { return omui::window().room_end(); }), .shrink = 0.0f})});
}
```

Every button and action is a `window.*` verb (`omui.view:window`), so a click, a shortcut and an agent do the same thing. Contracts: [contract/](../../contract). Tests: [tests/base/window_test.cpp](../../tests/base/window_test.cpp), with both looks' pixels pinned on every platform.

## The host program's tools in the bar

`omui::window().set_tools(build)` puts the host program's own elements in the bar: a development player's, not the application's. The frame builds them at the end of the title bar, before the window's buttons (at the very end where the buttons are at the start), in the bar's height and on its surface, above the application's bar, and counts their width into `room_end()`, so an application's bar, a view document's and a plain title keep clear of them. They are a toolbar named "Window tools" (`main/tools` where the frame is at `main`, `window/tools` around an application). A window with no bar at all (the system's frame and no `AppSpec::bar`) has no place for them: a host that needs one asks for the interface's frame (`AppSpec::window = "framework"`). An empty function takes them away.
