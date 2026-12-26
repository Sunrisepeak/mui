# vector.tools — the vector tools

This is a script plugin of Meng Studio's workbench (view role, the plan's ED9). Its tools draw shapes and pen paths into a domain, edit a shape's anchors and handles, combine shapes (unite, subtract, intersect, exclude) and offset them.

A shape is any node with a designed property of type `path` (meng.agent.design@1): SVG path data the domain draws. Hanim's objects whose `shape` is `{ "path": … }` are such nodes, and so are an interface's `path` components (omui's `d`, of openmui's prop type `path`), written in Live Design through `design.set` into the TypeScript source. The tools read the property with `props`. They compute the new outline with Meng Studio's `vector` service (`mstudio.vector`, over mlibs.geom's path editing and outlines). They write it with the property's own `write`, so the domain records every change and takes it back. A shape is taken out by its kind's `remove`, from `tree` with its kinds. A shape is drawn into hanim's documents as a new object.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `vector-tools` shows a shape
mstudio plugin check modules/plugins/vector                Meng Studio's suite on it
```

## What a tool becomes

| Tool | Computed by | Written by | Its undo |
|---|---|---|---|
| draw a shape or a pen path (`vector.tools.draw`) | `vector.shape`, `vector.pen`, about the shape's own origin | the domain's insert (hanim: `document.insert` of an object, its id new) | the domain's remove |
| move an anchor, turn a handle, insert, remove, corner or smooth (`vector.tools.edit`) | `vector.move`, `vector.handle`, `vector.insert`, `vector.remove`, `vector.kind` | the property's `write` | the same write with the path before |
| combine (`vector.tools.combine`) | `vector.transform` (the second moved into the first's space by their `at`), then `vector.combine`, the curves cut from the originals' | the first's `write`, then the second's kind's `remove` (left with `keep`); a refused remove puts the first back | the second put back, then the first's path before |
| grow or shrink (`vector.tools.offset`) | `vector.offset` | the property's `write` | the same write with the path before |

The view shows the opened shape with omui's `path` component, in the box its anchors and handles lie in. It lists the anchors, one row each, with buttons that make an anchor a corner or smooth, split the segment after it, or take it out. The header's buttons grow or shrink the shape by 4.

## Acceptance

The plugin's cases (`vector.tools.cases.xdef.ts`) run over `fixtures/`: hanim's document of a square and a disc drawn as paths and a ball drawn as a circle. The square's outline is read; the ball has no path. An anchor is put on a segment and taken back. The disc is united into the square and both are taken back. A star is drawn and taken out again. The square is grown and taken back. [vector_tools_test](../../../apps/mstudio/tests/cli/vector_tools_test.cpp) runs the view in the editors, headless.

## In a window

A tool button in a real window — at rest, hovered, pressed, dragged part of the way and focused by the keyboard, as far as each has the state — written by `mstudio-devtools check states --sheets` ([the tool](../../../tools/devtools/README.md)).

![The designer's states, left to right](media/states.webp)

## Limits

- New shapes are drawn into hanim's documents. In another domain, a node is made by its kind's insert (an interface's by `design.insert`), and then its path property is edited.
- An interface's path is edited where a script built it (Live Design); combining two of them keeps the second (`keep`), since the interface takes nodes out through its source (`design.remove`), not by a kind.
- Combining places the second shape by the two nodes' `at` (a vector property). It does not use a domain's rotation or scale.
- An offset is made of lines (mlibs.geom's offset flattens curves within 1/64 of a unit); its curves are not restored.
- The view edits by buttons. Dragging anchors and handles over the drawing waits for a canvas that draws handles on a path (omui.ui.manipulate moves boxes).
