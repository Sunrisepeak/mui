# part.designer — the part designer

A script plugin of Meng Studio's workbench (view role) over the subject `part` ([mstudio.part](../../part)): a part's plate in omui.ui.viewport, drawn exactly at every distance, its faces named under the pointer and chosen by a click; the chosen face's name, radius or length, and each dimension that holds it, changed there and on screen the next frame; the parameters; and the sketch of the chosen face's step drawn flat, its points dragged through the solver. Every edit is the subject's own request (`part.set`, `part.constrain`, `part.edit`), solved before it is written; the person's undo gives the file back its bytes.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `part-designer` shows a part
mstudio plugin check modules/plugins/part                  Meng Studio's suite on it
```

![A plate in the designer: its parameters, the part, a sketch whose points are dragged](media/designer.webp)

## What an edit becomes

| In the view | Written by | Its undo |
|---|---|---|
| a click on a face (`part.designer.pick`) | the plugin keeps which face is chosen; the part is not written | the face chosen before |
| a dimension's field (`part.designer.dimension`) | `part.set` of the parameter it names, else `part.constrain` of its value | the part as it was |
| a parameter's field (`part.designer.parameter`) | `part.set` | the part as it was |
| a point dragged on the flat sketch (`part.designer.drag`) | `part.edit` of each point moved, one entry of the history | the part as it was |

## Acceptance

The plugin's cases (`part.designer.cases.xdef.ts`) run over `fixtures/`, a plate 120 by 80 with four holes, 6 thick. [part_designer_test](../../../apps/mstudio/tests/cli/part_designer_test.cpp) runs the view in the editors headless: a hole clicked in the viewport is named with its radius, the radius changed where it is shown and drawn anew, a point dragged on the sketch, each taken back byte for byte; and `mstudio plugin check` passes.

## Limits

- New outlines are drawn by the subject's requests (`part.draw`), not yet by hand in the view.
- One sketch is drawn flat at a time, and its points alone are dragged; circles are sized by their dimension's field.
- The Web page does not carry it: the page does not open parts yet.
