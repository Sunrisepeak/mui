# omui.ui.base

The component library, contract-first: a component's properties, events, actions and semantics are declared, its C++ base is generated, and an action without an implementation does not compile.

```cpp
import omui.ui.base;

omui::register_base_components();   // view documents and immediate mode find them by name
rt.mount("main", omui::column({.padding = 16, .gap = 8}, {
    omui::text_box({.id = "name", .label = "Name", .text = name}),
    omui::button({.id = "save", .text = "Save", .variant = omui::ButtonVariant::primary,
                  .on_activated = [&] { save(); }}),
}));
```

| Group | Among them |
|---|---|
| Actions and input | button, menu, toolbar, command_palette; text_box, select, combobox, slider, date_picker, color_picker, code_editor |
| Structure and data | tabs, split_view, drawer, dialog; data_grid, tree_view, chart, badge, carousel |
| Feedback and window | progress, toast, alert; window_frame, web_view |
| At work here | agent_presence, actor_log, changes_mark, changes_card, changes_view, review_layer |

- Colours, text, corners, spacing and curves come from theme tokens; a control's own metrics scale with the theme's `density`.
- A component draws what it is. How a change of it moves is its slot's, never its own code.
- `register_base_named<"button", …>()` carries only the ones named; an application's build writes that call from its scripts.
- A drag taken away puts the value back as it was at the press.
- `field` edits a typed value with the component suited to its type.
- The gallery test pins every component in its states: the same bytes with GCC and LLVM on Linux, macOS and Windows.

Participants are shown by one wording and one rule of colour, and each kind of act has a motion of its own:

![each kind of act at eight moments](media/participant-acts.webp)

Each component: [docs/component-list.md](../../../docs/component-list.md); the rules they keep: [docs/components.md](../../../docs/components.md).
