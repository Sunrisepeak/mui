# omui.ui.base

The Core components (spec §11), contract-first (component-binding §2):

| Component | Contract | Behaviour |
|---|---|---|
| `button` | `button` | four variants; an `icon` before its text or alone (the theme's, by name; then it is named by `label`); hover and press feedback (motion tokens); the verb it invokes classifies `activate` (S-1) |
| `toggle` | `toggle` (role `switch`) | the thumb springs; two-way `checked` |
| `checkbox` | `checkbox` | the mark draws itself in; indeterminate (`mixed`) |
| `radio` | `radio` | one value per group: the group is a signal its radios share |
| `slider` | `slider` | drag with capture, keys (arrows, Home, End), actions with `min`/`max`; `changed` while moving, `committed` at the end |
| `text_box` | `text_box` | the editing model of openmui.text: graphemes, words, undo; selection by pointer and keys; clipboard; input methods; blinking caret; masked passwords; actions in grapheme offsets |
| `progress` | `progress` | determinate with a gliding fill, indeterminate (`busy`) with a sweep on the runtime's clock |
| `tabs`, `tab` | `tabs`, `tab` | `selected` is the tab's id; the indicator springs; arrows walk the strip, skipping disabled tabs |
| `select` | `select` (role `combo_box`) | a composite: it builds its popup (an overlay as wide as the field) and its options; keys, pointer and `set_value` (checked against the options) |
| `menu`, `menu_item` | `menu`, `menu_item` | an overlay below the element before it; the first item takes focus; arrows, Enter, Escape, a press outside; focus returns to the trigger |
| `dialog` | `dialog` | modal: scrim, focus kept inside and given back, Escape or the scrim dismisses (`closed` says how) |
| `list`, `list_view` | `list` | virtualised (S-7): the rows in view are nodes, the rest are stated by the semantic tree and materialised when acted on; a scroll builds only the rows that come into view and keeps the others' nodes (what a row shows besides its data it binds; a signal its builder reads rebuilds them all); measured heights; roving focus; none, single or multiple selection |
| `tooltip` | `tooltip` | describes the element before it; shown after `delay` on hover or focus, on the runtime's timers |

Beside them, the package's own components (their contracts in `contract/`,
made into code when the package builds — `build.mcpp`, omui.build.contracts):

| Component | Role | Behaviour |
|---|---|---|
| `badge` | `status` | a label, a count (`99+` past `max`) or a dot, in a tone (neutral, accent, success, warning, danger) |
| `avatar` | `image` | a stored picture (`image:<n>`), else initials on the name's own colour (the same name, the same hue); a status dot said as its description; `participant`, the colour a participant's marks have (their number) |
| `skeleton` | `progress` | the shape of what is coming (lines, a block, a circle), `busy`; its bones are its effect shapes (a style's shimmer) |
| `card` | `group`, or `button` when `interactive` | a title, a subtitle and its content on a raised, outlined or filled surface; activated whole by pointer, keys or agents |
| `accordion` | `region` | its header always shown, its content while `expanded`; only the header opens it; `expand`, `collapse` taken back by each other |
| `toast` | `status` | over a corner of the window (toasts at one corner stack), gone after `duration` or dismissed; one action at most |
| `popover` | `dialog` | beside the element before it, not modal; Escape, a press outside it and its button, or `dismiss` closes it |
| `breadcrumb` | `navigation` | each place a link of its own in the semantic tree (`<id>/<index>`); going up leaves the places below |
| `pagination` | `navigation` | previous, the first, the pages around the current one, the last, gaps (…), next; each page a link (`<id>/<page>`); stepped, set, taken back |
| `number_input` | `spin_button` | typed (Enter or leaving keeps it, Escape drops it) or stepped (−, +, arrows), kept within `min`–`max` on `step`; undo restores it exactly |
| `actor_log` | `log` | who else acts here (agent connect §3.2): the person's agent link (waiting with its code, linked, lost) and its actors' actions from the runtime's journal, newest last, each a node (`<id>/<entry>`); the last its history holds taken back from here (Undo, or the item's `undo`, as whoever asks); a record hovered or focused points out the node it acted on — an outline over the frame, not a cursor; ending the link is the application's control, the person's own (S-10); its words in another language through `phrases` |
| `agent_presence` | `status` | who else is at work here, seen (site plan §9.5; several at once, each its colour — D-160, D-419): over the page and taking no pointer, each participant's marks where the kernel's book and claims say (`paint_mark`: its pointer — a figure at a point, corners round a whole thing —, the ring where it types, frames round what it has selected or holds), the steps before as a dotted trail, and a card when its request waits for the person, the person has taken over, or it says what it is about to do, with nothing on it that answers (S-10); what they do is shown as they do it (`shown`: full, pointer, marks, off; below). The model under it, `agent_presence_states(services, actors)`, is what every skin draws (`skin = "none"`: another draws it) and what the tree says. A window's host mounts one at `agent_presence_slot` (`omui.presence`). At an address of any subject (a document's object, a step, an asset) `presence_marks(marks)` is the element whatever shows it puts beside it — a dot a participant's mark in its ink (`agent_ink`), filled where it holds the place, a ring where it only has it selected, the first one's words (`mark_said`: "helper holds fill · a warmer roof") — its label saying every mark (the design 2026-12-20, O2) |
| `segmented` | `radio_group` | one of a few choices side by side, the chosen one raised; each a radio of its own (`<id>/<value>`); pressed, arrowed, chosen by an agent, taken back |
| `chip` | `button`, or `toggle_button` when `selectable` | a compact label pressed; a filter turned on and off (taken back by pressing again); a tag removed by its × (`<id>/remove`) |
| `range_slider` | `group` | two thumbs on one track, the low never past the high; each a slider of its own (`<id>/low`, `<id>/high`); dragged (taken back whole), stepped (Tab between them), set |
| `alert` | `status` | a message in the page that needs attention: its tone said, a title, one action at most, dismissible when it may be (then hidden to every reader) |
| `stepper` | `navigation` | the steps of a sequence: done (checked), current, ahead; a done one gone back to (`<id>/<index>`), ahead only when `free`; taken back |
| `timeline` | `slider` | a course of steps on a shape of its own (G8, D-253): a `line`, a `ring` (from the top, clockwise; the site draws it on its mark) or SVG path data in a 1×1 box (or in its own `view_box`, laid as a `path` lays it), the steps at equal lengths along it (a ring's last before its first again); pressed or dragged, the shape's nearest point takes the nearest step; keys and an agent move it as a slider's value, each move taken back; its words the step's caption. Its parts (track, played, each `mark` by its number, `playhead`; `line: false` leaves the track and the part played to the shape's owner, as the site's O draws them) are moved by the style (`default.value`); off a line each step's playhead is its own part, so it fades out and in rather than cutting across the shape (a part carried along its shape needs a course the motion follows: not yet). `over` a node, its course lies on that node's box where it is drawn and only a press near the course is its: a replay's course on the site's O, from a layer over the page |
| `path` | `image` | a vector shape from SVG path data (G5): the site's mark, an icon, a drawing, scaled from its `view_box` into its own box with the ratio kept and centred (unsized: the box's ratio at 24 high), stroked and filled in the theme's colours (a token or `#rrggbb`), its stroke drawn from its start up to `trim`; data that is not a path draws nothing. Its one part (`shape`) is moved by the style; one shape becoming another is the style's, not the component's (D-93) |
| `date_picker` | `combo_box` | an ISO date chosen from a month's calendar (arrows a day or a week, PageUp/PageDown a month, Enter chooses); any date an item of the picker an agent chooses without opening it (`<id>/2026-11-05`), within `min`–`max`; the month's days and its arrows items while open |
| `time_picker` | `group` | a time of day, its hours and minutes spin buttons of their own (`<id>/hours`, `<id>/minutes`; `<id>/period` in 12-hour), stepped (Up, Down; Left, Right between them) or typed, kept on `step` minutes |
| `color_picker` | `combo_box` | a colour (#rrggbb) from a saturation–brightness field, a hue strip and the application's swatches — items of its own while open (`<id>/field`, `<id>/hue`, `<id>/swatch_<n>`); a grey keeps its hue; a drag taken back whole |
| `split_view` | `group` | two panes (its children) sharing their room as `ratio` says; its handle a splitter of its own (`<id>/handle`, a percentage) dragged (taken back whole; `changed` as it moves, `committed` once let go), stepped by the arrows, set by an agent, kept `min` from either edge; the room between the panes the theme's `split` |
| `drawer` | `dialog` | a sheet along the window's left or right edge, as tall as the window (a placement of its own: `left`, `right`), over the page — modal by default, its first control focused; Escape, a press outside, its × or an agent closes it |
| `tree_view` | `tree` | a model's rows, or a list of them (`rows`), as a hierarchy (each row's `parent` field); each a tree item of its own (`<id>/<key>`) with an `icon`, a `note` at its end and `dots` where it says them, opened, closed and chosen — Right opens or goes in, Left closes or goes up; one or several chosen (`multiple`: Ctrl, Shift); a row inside closed ones chosen by an agent opens them; one that only says how many `children` it has is asked for them as it opens (`toggled`); closed ones' rows not stated; drawn as they come into view; a row that says `drag` is dragged by the mouse or a pen with the other chosen rows that drag: after a few points of travel a line shows before or after which row they would go, or an outline the row they would go into (`into`; unsaid, one with children; `beside: false` takes nothing beside it), a closed row rested on opens, the rows scroll near the edges, Escape lets go; let go it says `dropped {key, onto, where}` and moves nothing itself; `drop` says the same for an agent |
| `data_grid` | `grid` | a model's rows in columns (its `fields`; pixels or shares); sorted by a header pressed (ascending, descending, none; numbers by value, text regardless of case); rows chosen one or several (Ctrl, Space); each row (`<id>/<key>`, its fields its value) and header (`<id>/col_<field>`) an item; drawn as they come into view |
| `combobox` | `combo_box` | one value typed or chosen: its text box filters the options to those whose labels hold what is typed (regardless of case), the arrows move among them, Enter or a press chooses, Escape closes; each option an item (`<id>/<value>`); a value typed that is no option stands only when `free` |
| `tag_input` | `group` | tags gathered by typing (Enter or a comma keeps one) or choosing a suggestion that holds what is typed; each a chip (`<id>/tag_<n>`) removed by its ×; `add`, `remove` by name, each taken back exactly (its place kept) |
| `code_editor` | `group` | code edited in its field (`<id>/text`, a text box in its code mode): coloured by what each stretch is (the language's words, strings, numbers, comments — C++, TypeScript, Python, Lua, JSON, TOML), its lines numbered, Tab indenting (Escape, then Tab, leaves), Enter keeping the indent; set whole with `set_value`, taken back |
| `kbd` | `text` | a key or a chord drawn as the keys themselves, each a cap (`Ctrl` `Shift` `P`), chords pressed in turn spaced apart (`G G`); `Mod` is the system's command key (⌘ or Ctrl, from the host's primary modifier); read as the keys' names ("Control+Shift+P") |
| `separator` | `separator` | a line across as wide as it is given, or down; a word in its middle (`or`) when it has one |
| `link` | `link` | text that goes somewhere: an address the system opens (http, https, mailto — external: an agent answers "yes", a person's click or Enter is their answer) or the application's verb (its effect); underlined in the accent |
| `description_list` | `list` | terms beside what they mean (baselines aligned) or each above its own; each pair an item of its own (`<id>/<index>`: its name the term, its value the description) |
| `spinner` | `progress` | something happening, how long unknown: an arc turning on the runtime's clock, `busy`; still when motion is reduced |
| `rating` | `slider` | how much out of a few stars (whole or half steps); the pointer shows what a press would set, pressing its value clears it; keys step it; read-only only shows |
| `otp_input` | `text_box` | a one-time code, a box a character: typed one by one, pasted whole (what a box cannot hold dropped), Backspace, arrows; `completed` when full |
| `form_field` | `group` | a control with its label above (`*` when required), its help under it and an error in the help's place; the group's description is the help or the error, `required` and `invalid` said |
| `search_box` | `search_box` | a magnifier, a bare text box (its words), a × button of its own while there are words (`<id>/clear`); Enter searches (`submitted`), Escape clears |
| `toggle_group` | `toolbar` | a few options each on or off on its own, each a toggle button of its own (`<id>/<value>`); pressed, Space, turned by an agent; kept in the options' order |
| `file_drop` | `button` | files given to the application: dragged from the system over it (lit while they are), let go (what it `accept`s; the rest said), or chosen — a press or Enter asks the application for the chooser (`requested`); an agent gives files with `drop` |
| `web_view` | `document` | a web page drawn by the system's own web view (D-141: an external surface), which the host places over the node and moves with its layout; the tree says the address (bound, following the page), the title and whether it loads; `navigate`, `back`, `forward`, `reload`, `open_external` reach outside (an agent answers; a person's press is the answer); where the host has no web view, a card that opens the system's browser |
| `context_menu` | `menu` | the choices for the element before it (its items menu_items): asked for each platform's way (a right button — released on Windows —, Control and a click on macOS, a touch held) it opens at the pointer, the Menu key or Shift+F10 at the element, `show {x, y}` anywhere; kept inside the window (flipped); a choice, Escape or a press outside closes it, focus given back |
| `hover_card` | `dialog` | more about the element before it (anything inside): shown after `delay` of pointing or focus, kept while the pointer is on the card, gone `linger` after it leaves both; not modal |
| `command_palette` | `dialog` | the application's commands (its verbs that take no arguments, or those it is given) found by their words, over the window's middle; arrows choose, Enter runs (as the person's choice: their answer to what reaches outside), Escape closes; each command an option of its own an agent runs |
| `command_keys` | `group` | the feature `palette`: a box whose chords, where nothing in it took them, run the commands a `keymap@1` binds them to; one that wants arguments is told (`asked`) |
| `catalog_palette` | `dialog` | the feature `palette` ([`omui.ui.palette`](src/palette)): any catalog's operations as commands found by words, each run with its arguments (asked for one by one at the field, or given as data by an agent), with the keys of a `keymap@1` shown and its conflicts reported |
| `sidebar` | `navigation` | the places down an application's side, each a link of its own (`<id>/<value>`), the current one marked; pressed, arrowed (each a step taken back), chosen by an agent; collapsed to a rail of first letters |
| `toolbar` | `toolbar` | a row (or column) of controls; the arrows move the focus between them, Home and End to the ends |
| `chart` | `figure` | numbers over labelled steps as lines, bars or areas, a scale in round numbers (1, 2, 2.5, 5 × 10ⁿ), a legend for more than one series; pointing shows a step's values; each point an item of its own (`<id>/<series>/<step>`: its name the series and the step, its value the number), its description says what it shows |
| `carousel` | `region` | one of several slides at a time (each as wide as it, the rest clipped); its arrows, dots (`<id>/<index>`), the arrow keys and a swipe move between them, each a step taken back; how the move looks is its slot's |

Participants' marks (D-419): One struct, one wording and one hue rule for every mark: `participant_marks(presence, claims, self, now, place)` turns everyone else's pointers, selections, focuses and holdings (the kernel's books) into `ParticipantMark`s where a drawer's `place` shows each address, and `paint_mark` draws one by the theme's part (`Theme::mark`: `pointer`, `selection`, `claim`, `focus`, `label`; an override for one participant, `pointer:agent:ada`, or a role, `pointer@reviewer`): an arrow with the name clear of its tip, a dot once it has rested `stay` seconds, a solid frame for a selection, a dashed one for a claim, a ring where another types, each in the participant's colour. A figure is data (path or picture, its box, the hot spot, an edge), so the pointing-finger figure (`pointer.hand`) or a brand's is a theme's line; an application that wants its own drawing reads the same model.

![the default pointer figures, light and dark, at 1x and 2x](media/participant-marks.webp)

Participants' acts (D-433 … D-437): `agent_presence` shows each act of the kernel's book (`meng.agent:acts`: a request is one act, whatever the subject) with a motion of its own. The pointer goes there as a hand does, a line behind it (`hanim::Travel`, `hanim::trail`); at the place its hand presses, draws a frame out or carries it, and pieces are drawn, each playing one of hanim's recipes; an act taken back is played backwards. What each kind of act looks like is the theme's table (`Theme::acts`, `Theme::travel`; data a theme, a plugin, a project or a person changes: `put_acts`). `ActsShown` is the function under it — acts, table, moment → what is seen — and a film of the work asks the same one. Shown in full or not at all, the drawing under the layer, the tree and every answer are the same at every frame (`tests/base/acts_layer_test.cpp`); the more acts wait the faster they are shown, so that what is seen stays about a second behind what is done at the most.

![each kind of act at eight moments](media/participant-acts.webp)

They draw what they are now: how a change of them moves is their slots'
(universal motion), never their own code. Their gallery (`tests/kit_test.cpp`)
is pinned like the Core's.

Each class derives from the CRTP base `omui-gen cpp` makes from its contract
(`src/generated`, committed and checked by the generator's tests); a
contract action without an implementation does not compile. Components use
the runtime's public API only. Every colour, text style, corner, spacing and
curve comes from theme tokens; a control's own metrics (a button's 36 px
height, a slider's thumb) are the component's, scaled by the theme's
`density` (a compact theme's 0.8 makes a button 29 px high).

```cpp
import omui.ui.base;

omui::register_base_components();   // view documents and immediate mode find them by name
rt.mount("main", omui::column({.padding = 16, .gap = 8}, {
    omui::text_box({.id = "name", .label = "Name", .text = name}),
    omui::button({.id = "save", .text = "Save", .variant = omui::ButtonVariant::primary,
                  .on_activated = [&] { save(); }}),
}));
```

`field` (`:fields`) edits a typed value with the component suited to its type: a number input for numbers, integers
and durations (with unit and bounds), a toggle, a colour picker, a select for choices and eases, a combobox for
references, one number input per component of a vector or rotation, and text for lists and JSON. The value enters and
leaves as JSON, as a design service's `props` gives it and a property's `write` request takes it, so every domain's
properties share one set of widgets (design 2026-12-20 §7, O1). A change is reported once committed.

The components are one type list, `omui::BaseComponents`. `register_base_components()` registers all of it, and every
primitive. `register_base_named<"button", "segmented", "column", …>()` registers only the ones named, of the base
components and of omui.view's primitives (`register_primitives_named`), chosen at compile time, so the others are not
referred to and a program that registers this way does not carry them. An application's build writes that call from
its scripts' imports (`omui.build`'s `closure()`, B7b).

The gallery test pins the pixels of every component in its states: the same
bytes with GCC and LLVM, on Linux, macOS and Windows.

A drag that changed a value and is taken away (`cancel`: a scroll taking a touch, the person taking over what an agent drags, D-419) puts the value back as it was at the press, tells `changed` of it where the drag had, and records nothing in the history — one rule for every component (`parts::end_drag`).

## What a design changed

`omui.ui.base:changes` (D-469) is a model of a design's steps since its files were last written (`DesignChanges`: who, in what words, which file and line, lines in and out, the runs of lines) and three elements over it, so that none of it lies over the design. Whoever keeps the steps sets the signal (`omui dev`'s designer, Meng Studio); `DesignSteps` keeps them: each change of a source recorded with its lines, named by its commit, taken back alone, dropped when its file is written.

| Element | Shows |
|---|---|
| `changes_mark` | for a bar: the `changes` icon and `+n −m`, a button; nothing at all where nothing changed |
| `changes_card` | at most twelve steps, newest first: whose, the words, `file:line`, their lines |
| `changes_view` | the steps beside the chosen step's lines, each with its number, a sign and a colour; it follows the newest until a step is chosen; by participant; take back and show where, where the host gives them; panes one above the other below 560 wide |

Their words are in English and Simplified and Traditional Chinese.
