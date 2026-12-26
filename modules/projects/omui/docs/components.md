# Components, the canvas and editing

## The component library

`omui.ui.base` is contract-first: a component's properties, events, actions and semantics are declared in `*.contract.xdef.ts`, its C++ base is generated, and an action without an implementation does not compile. Components use the runtime's public interface only. Colours, text, corners, spacing and curves come from theme tokens; a control's own metrics scale with the theme's `density`.

| Group | Components |
|---|---|
| Actions | button, segmented, toggle_group, chip, toolbar, menu, context_menu, command_palette, link |
| Input | text_box, number_input, search_box, tag_input, combobox, select, slider, range_slider, checkbox, radio, toggle, rating, otp_input, date_picker, time_picker, color_picker, file_drop, code_editor, form_field |
| Structure | tabs, accordion, card, split_view, drawer, sidebar, breadcrumb, pagination, stepper, separator, dialog, popover, hover_card |
| Data | data_grid, tree_view, chart, description_list, badge, avatar, timeline, carousel |
| Feedback | progress, spinner, skeleton, toast, alert |
| Window | window_frame, title bar and controls; web_view as an external surface |
| At work here | agent_presence, actor_log, changes_mark, changes_view, review_layer |

Rules every component keeps:

- It draws what it is; how a change moves is its slot's.
- A composite's parts are nodes: a slider's thumbs, a date's day, an option — each with an address, a role and actions.
- A drag taken away puts the value back as it was at the press and records nothing.
- `register_base_components()` knows all by name; `register_base_named<…>()` carries only those named, and an application's build writes that call from its scripts.
- The gallery's pixels are pinned for every component and state.

## Participants shown

`participant_marks` turns everyone else's pointer, selection, focus and claims into marks, by one wording and one rule of colour. `agent_presence` shows each act of the kernel's book with a motion of its own: the pointer goes there as a hand does, and at the place what was done is seen — set, inserted, removed, moved, taken back. An act with several targets is marked at the ones that have a place of their own.

A review (`review_layer`) holds the picture and takes marks on it: an element, a region, ink, words, pictures. It is handed over as one round.

## The canvas

`omui.ui.canvas` shows a scene of nodes in world space through a camera.

- **The scene** stores nodes by column, so a frame reads only what it needs. The camera and places are double precision; drawing is relative to the camera.
- **Tiers**: a kind says how a node looks from each size on screen — a box, its own drawing, a texture or list of its content, a live component.
- **Behaviours** say what the canvas does beyond panning and zooming: `select`, `drag`, `resize`, `snap`, `connect`, `grid`, `minimap`, `delete`. A press goes to them from the highest priority until one takes it.
- **Declarative behaviours** (`*.behavior.xdef.ts`) are statecharts: states, transitions with conditions, operations. They are checked when loaded, run by C++, and loaded again in place with their state kept. The built-in ones are written this way.
- Each node on screen is an item of the tree; the rest is a query away.

## Editing on a surface

`omui.ui.manipulate` puts handles over what another draws: move, resize, rotate, a marquee, guides. It tells a drag's course and its end, and restores on cancel. `omui.ui.timeline` shows tracks of clips and keys over time. Both hold no document: their owner answers.
