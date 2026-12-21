# mlibs.layout

A layout engine (module `mlibs.layout`): flexbox, grid, z-stacks and absolute positioning in a CSS subset with border-box sizing — wrap, grow/shrink with the §9.7 freeze loop and the automatic minimum size, stretch and baseline alignment, justify and align-content, reversal; grid placement (explicit, negative and spanning lines, row/column auto-flow) and track sizing (fixed, %, fr, auto, min/max-content, minmax); aspect ratio, min/max sizes, scroll containers.

The engine keeps its own nodes and caches every node's sizes per constraint, so a change dirties only the node and its ancestors. A node keeps eight sizes inline and, when it is measured more ways (a scroll's content: its min-content, max-content and offered widths), up to 32. A layout that asks the same of it again finds each one, and a change beside it does not lay it out again for each way (`tests/spread_test.cpp`: a text changed beside an outline of 400 rows lays out 16 nodes; with eight kept, about 16 thousand). A leaf measures alike within an intrinsic measurement and outside it, so it keeps one entry for both. A size measured with no bound on an axis answers a request offering at least that much room there (more room than the content takes changes nothing), and a leaf's measurement answers its placement at the size it measured to (a node with children places them, measured or not: a paragraph's links lie over its words); a size its parent decided makes the room offered beside it irrelevant; and an item stretched across a line of definite size is not measured across. So the first layout of that workbench lays out 2,838 times for its 1,625 nodes, 1.75 a node (it was 16,725, 10.3 a node): a measurement and a placement each, the rows' auto-width buttons also their intrinsic width — the same frames, byte for byte.

Size containment (openmui V-6, `Style::contain`: `size` or `inline_size`, CSS's `contain: size` and `inline-size`): a contained node is sized as if it had no children — its own sizes, their bounds, its aspect ratio, padding and border, and what its parent gives it (grow, shrink, stretch) — along both axes, or the row axis only; its children are laid out within the size it ends with, and nothing inside changes its size. A measurement of a node contained both ways is that size, its inside not visited: a panel of fifty lines that grows to fill a row has its text measured 100 times contained and 290 times not, the frames the same (`tests/layout_test.cpp`); the workbench's outline contained, a neighbour's text growing measures none of its rows (`tests/spread_test.cpp`). Frames are unrounded logical pixels (the renderer snaps edges with `geom::snap`); compiled without floating-point contraction, the same tree gives the same frames on every platform — the tests pin a hash of 300 nodes' frames that GCC, LLVM and the Windows target reproduce.

```cpp
layout::Engine e;
auto root = e.create({.direction = layout::Direction::column, .row_gap = 8});
auto title = e.create();
e.set_measure(title, measure_text, &paragraph);   // content size of a leaf
e.append(root, title);
e.compute(root, {1280, 720});
Rect f = e.frame(title);
```