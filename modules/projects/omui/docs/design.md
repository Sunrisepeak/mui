# The design of omui

## 1. The problem

An interface is read by more than eyes. A person sees pixels, a screen reader reads names and roles, an agent needs addresses and effects, a test needs both and the time between. Frameworks answer each reader with a system of its own, derived from the others or written beside them, and the systems drift: a button that looks disabled is pressed by a script; a test passes on a name no one sees.

omui has one source for all of them: a **semantic tree** that the interface is, not one that describes it.

## 2. The model

```
 application state ──► elements ──► retained nodes ──► semantic tree ──► pixels (mrender)
   signals, models     C++ · TS ·      identity,          role, name,      terminal cells
                       documents       state, history     value, actions   HTML and Markdown
                                            ▲                              assistive technology
                                            │                              agents (openas)
                            input · verbs · acts · time                    tests
```

- **An element** says what is there. It is made by a C++ builder, an immediate-mode call, a TypeScript view or a view document; all make the same elements.
- **A node** is what stays: its identity, its state, its place, its history. Elements are reconciled into nodes by key.
- **The semantic tree** is the nodes as readers know them: a stable address, a role, a name, a value, states, and actions with their effects.
- **An act** is the only way anything changes from outside: a person's press, a screen reader's request and an agent's call are the same act, decided by the same rules and kept in the same history.

## 3. The contracts

| Contract | What it promises | Where it lives |
|---|---|---|
| Specification | Roles, effects, errors, the tree, the C ABI and the script API | [openmui](https://github.com/openlifa/openmui) |
| Component | Properties, events, actions and semantics declared once; C++, script and agent bindings generated from it | `*.contract.xdef.ts`, `omui-gen` |
| Identity | A node's address is its path of ids; it does not depend on what is displayed | `src/view` |
| Display list | What a frame draws, with a marker for each node; no component calls a device | mrender's `vector` |
| Frame | A pipeline of named stages with declared resources, replaceable between frames | `src/view`, [view.md](view.md) |
| Time | One injected clock; a transition is a function of it, so any moment can be sought | hanim, `src/view` |
| Authority | Every request is decided by effect, actor and session before it runs | openas through [magent](https://github.com/meng-engine/magent) |
| Slot | What only some programs need (a GPU, accessibility, effects, the endpoint) is installed at a named slot, and its absence is said | mlibs `compose` |

## 4. Decisions

**Components do not animate.** A component draws what it is now. How a change of it moves is decided by the node's motion slot and the theme's rules, and evaluated by hanim. A change of state, of order, of text or of the whole interface moves by one mechanism, can be interrupted, and is reduced in one place. *Not taken:* transitions written in components, where each has to answer interruption, reduced motion and seeking again.

**The CPU renderer is the reference.** The same display list gives the same bytes on every platform; the GPU is a second path of one contract. A headless run therefore shows what a window shows, and a window may begin without a device. *Not taken:* a window drawn only by a device, where a test and a machine without one see something else.

**Undo is part of an action.** An action's implementation gives its inverse, so history, transactions and dry runs hold for every component and for agents and people alike. An action that cannot be taken back says so and asks first. *Not taken:* snapshots of the application's state, which know nothing of what lies outside it.

**A participant has devices of its own.** Each participant has its own pointer, focus and capture in a window; a control in use refuses another. Several agents and a person work in one interface, and components are written as for one. *Not taken:* agents driving the person's pointer.

**The interface is drawn by the framework everywhere.** The window's frame, menus and notices may be the system's or drawn; what is inside a window is always drawn. *Not taken:* native controls for each platform, whose semantics and looks differ.

**Interfaces may be data.** View documents, themes and behaviours are TypeScript that evaluates to checked JSON; every error has a pointer, a line and, where known, a correction. Scripts never enter the path of a frame.

**A program carries what it declares.** The primitives, components and services it does not use are not linked; what is left out is reported as unsupported, not as a failure.

## 5. What it stands on, and what stands on it

omui is layer 3: it depends on mlibs, mpal, magent, mrender and hanim, and never on a game layer. Pixels are mrender's, motion is hanim's, decisions are magent's. [meng](https://github.com/meng-engine/meng) uses it for interfaces, [oweb](https://github.com/meng-engine/oweb) for sites, [Meng Studio](https://github.com/meng-engine/mstudio) for its workbench.

## 6. Bounds

- What a document may do is limited to declared properties, signals and verbs; anything else is code.
- Scripts are evaluated outside the frame; a view that needs work for each frame is a C++ component.
- Geometry inside a node is single precision; a canvas keeps its camera and places in double.
- What is unverified on a platform is marked so in [status.md](status.md).
