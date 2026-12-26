# The runtime

`omui.core` is the main package: signals, input and verbs (`src/core`), the view (`src/view`) and the semantic tree (`src/semantic`).

## Elements and nodes

- `Prop<T>` takes a value, a signal (two-way where the property is bindable) or a computed value. `fmt` and `derive` build reactive text and values.
- `when`, `each` and `dynamic` are regions: rebuilt when what they read changes, reconciled by key.
- A component is a C++ class. `component_type<C>()` derives its function table at compile time: paint, measure, events, actions, semantics. Paint only records what is there; what a component makes or schedules belongs in `laid_out` or its timers, which run whether or not it is painted.
- Primitives: box, column, row, stack, grid, spacer, text, image, scroll view, painter. `register_primitives()` makes them known by name; `register_primitives_named<…>()` only those named, so a program carries no others.
- Models are named, keyed rows that lists show and that scripts and agents push to.
- Immediate mode (`omui::immediate`) takes ids from its id stack and the call site, and builds only when something happened.
- A theme scope gives a subtree a theme and rules of its own; the nearest scope wins, whole.

## The frame

A frame is a pipeline of stages over declared resources: timers, input, regions, animations, layout, bounds, paint, motion, debug. `RuntimeOptions::pipeline` and `plugins` add stages; `frame_pipeline()` changes them between frames.

- Bindings are fine-grained: a signal touches the properties that read it, and a property says whether it asks for layout, paint or semantics.
- What cannot be seen is not drawn. The window and a scroll view draw ahead by what they show on each side; what is left out is still where it is for readers and agents.
- `semantic_revision` moves with any change; `semantic_content_revision` does not when only places moved, so a reader of a scrolling document reads places, not nodes.
- `FrameStats` keeps the time of each stage for the last 240 frames; `inspect(node)` tells what the runtime knows of a node; `set_debug()` draws bounds, repaints and frame times over the frame.

## Participants

Each participant has its own pointer and focus in a window: the person through the system's devices, any other through virtual ones, there from its first input until its session ends or it is idle for 60 s. `InputAttribution` says whose an event is; components are written for one.

| In a control one participant uses | |
|---|---|
| Used while | a press or a drag goes on in it, and for a second after it was typed into |
| Another's input there | refused with `conflict`: who holds it, what they do, when to try again |
| The person's input on what an agent holds | the agent's gesture is cancelled first, its control puts back what it changed, then the person's goes on |
| A window that loses the focus | every gesture held in it is cancelled; each finger's press is its own |

## History, transactions, claims

- An action gives its inverse (`ActResult::undo_by`). The runtime keeps a history for each scope — the window, or a node with `undo_scope` —, whose node offers `undo` and `redo`. An action that cannot be taken back is a barrier.
- `begin_transaction` … `commit_transaction` make one step; `rollback_transaction` takes it all back. `Invocation::dry_run` answers what an action would do and changes nothing.
- A claim holds a node, a property or a subtree for a participant who works there. A person is never held.
- What is being removed takes no action, by pointer, keys or request.

## Motion

- A node's motion slot and the theme's rules say how a change of it moves; hanim evaluates it. What was on screen moves to what is drawn: a place, a shape, a text by glyph, an order.
- `motion` accepts a curve and a path modifier; `glyph_motion` animates any component's text by glyph, grapheme, word or line; `pixel_effect` puts a node's whole drawing into a named effect of mrender.
- Reduced motion shortens and removes travel; with motion off a change shows at once.
- `pause_time`, `set_time_rate`, `step_time`, `seek_time` and `release_time` map the host's clock to the application's. Seeking back plays a finished transition again.

**Changes shown place by place.** A design change followed by a person (`follow_design`) holds each changed node as it was on screen and shows the places in turn, while the application is at its newest all along. Beats are 1.2 to 3.2 s; a place pointed at or pressed is shown at once; changes that keep coming are never more than 3 s late. Two authors' changes in one frame are each shown as their author's. `complete_list` is the newest drawing whole; captures read it.

**A picture held still.** `hold_still` keeps the drawing as it stood while the application goes on, with named nodes live over it. A review draws on it.

## Presentation

The feature `hanim` (`import omui.hanim;`) lets a hanim program move what is drawn without touching the interface's state.

- `Binding` takes the selected nodes' local offsets — translation, rotation, scale, shear — and image effects as separate leases, and publishes a sampled frame to them. Overlapping writers are refused with `occupied`.
- `Playback` owns an engine and a transport for one selection: play, pause, reverse, rate, seek, stop. Its `update` runs as a stage after layout and before bounds.
- Input, caret and overlays follow the committed presentation. A publication is not a rendered result: `PresentationState::error` says what failed in paint.
- Finite 2D transforms and effects that keep hit geometry are supported; a selection across portals, geometry and materials are refused.

## Films

The feature `film` (`import omui.film;`) draws a cut of hanim's timeline on a window without a screen. `CutFrames` brings the window to each moment in turn and hands out what the cut's camera sees, a picture a frame.

## The semantic tree

- **Snapshots**: the whole tree or a subtree, to a depth, only what can be operated, paged. **Changes** since the last call cost the difference, not the tree. **Queries** by id, role, name, state, value and place.
- **Transactions, actions, conditions**: a step that cannot be taken back, or that asks the person, is not in a transaction; a wait answers when a match appears or goes, or the interface settles.
- **HTML**: `static_html` writes the tree as headings, links, lists, tables and code, each element naming its node. With a look, each element also says how the frame drew it, so a page reads and looks the same before its program runs.
- **Sessions**: `Recorder` writes frames with their input and actions with their actor; `Player` replays them on a fresh runtime and reports any disagreement.

## Posting from elsewhere

`UiQueue::post` takes work from any thread. What may outlive a window — a notification, a file chooser — keeps a `Poster`, which posts while the queue is there and to nothing after.
