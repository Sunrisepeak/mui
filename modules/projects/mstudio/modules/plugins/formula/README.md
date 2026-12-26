# formula.designer — the formula designer

This is a script plugin of Meng Studio's workbench (view role, the plan's DS3). It shows a formula, an object of a designed subject whose shape is a `formula` (hanim's documents), two ways at once: as its LaTeX source and as its tree of terms in reading order, each term with its own LaTeX. Writing a term replaces that term in the source and nothing else; writing the source replaces the whole and the terms follow. The picture changes with either. A derivation is laid out as steps.

The plugin reads the formula as an agent does, through `tree` and `props` (a formula object's property `latex`, and each term's own `latex` and `kind`), and writes it only through the domain's catalog: a term's or the object's `latex` by the property's own `write`. A derivation is the domain's inserts: an object a step (a copy of the formula with the step's LaTeX, hidden until its turn, at the formula's place) and, in the program, a hold and a morph from each step into the next. hanim morphs two formulas by structure (hanim.math's `match`): a term at both ends morphs and moves, one at one end fades where it stands. Each answer's `undo` holds the requests that take the change back.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `formula-designer` shows a formula
mstudio plugin check modules/plugins/formula               Meng Studio's suite on it
```

## What an edit becomes

| In the view | Written by | Its undo |
|---|---|---|
| a term's box, submitted (`formula.designer.term`) | the term's `latex`: the source with the term's bytes replaced | the source before |
| the source's box, submitted (`formula.designer.source`) | the object's `latex` | the source before |
| a derivation (`formula.designer.derive`) | one `document.edit`: the objects inserted, then one sequence (a hold, a morph a step) in the program — one check, one write | one `document.edit`: the sequence, then the objects, removed |

## Acceptance

The plugin's cases (`formula.designer.cases.xdef.ts`) run over `fixtures/`, a hanim document with the equation 2x + 3 = 7 and a 2 × 2 matrix. Each case runs and is then taken back: the formulas and the equation's terms are read; one term is written in place and the source shows it; the whole source is written and the terms follow; one cell of the matrix is written; a derivation of two steps is laid out. [formula_designer_test](../../../apps/mstudio/tests/cli/formula_designer_test.cpp) runs the view in the editors headless: a term written changes the source at that term alone and the picture's hash, the person's undo gives the file back its bytes and its picture; a derivation is laid out and taken back whole.

## In a window

The source's box in a real window — at rest, hovered, pressed, dragged part of the way and focused by the keyboard, as far as each has the state — written by `mstudio-devtools check states --sheets` ([the tool](../../../tools/devtools/README.md)).

![The designer's states, left to right](media/states.webp)

## Limits

- Each step of a derivation stands at the formula's place. hanim.math's `derive` aligns steps at their first relation in C++; a document's morph does not align yet, so the `=` moves when the left side's width changes.
- A term is previewed in the formula's picture, not alone.
