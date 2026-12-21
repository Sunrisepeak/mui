# skeleton.designer — the skeleton designer

This is a script plugin of Meng Studio's workbench (view role, the plan's DS5, its two-dimensional part). It shows a rig of hanim's (`hanim.skeleton.rig`, the `rig` subject) as its bones, a row each in tree order. A bone is added at another's tip, turned at setup by 15° either way, or taken out. A bone's weight is painted on a mesh attachment's vertices at the bind pose (`rig.paint`, the setup without its IK).

The plugin reads the rig as an agent does, with `tree` and `props`, and changes it only through the subject's own requests: `rig.insert` of a bone, a property's `write`, `rig.remove`, and `rig.paint`. Each answer's `undo` is the requests that take the change back. The rig answers a weight brush as one write of the mesh's vertices, and its undo restores the file's bytes.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `skeleton-designer` shows a rig
mstudio plugin check modules/plugins/skeleton              Meng Studio's suite on it
```

## What an edit becomes

| In the view | The rig's request | Its undo |
|---|---|---|
| Add child (`skeleton.designer.add`) | `rig.insert` of a bone under the row's, at its tip | `rig.remove` of it |
| Turn ±15° (`skeleton.designer.turn`) | the bone's `rotation` write | the turn before |
| Remove (`skeleton.designer.remove`) | `rig.remove` of the bone; refused while a slot or a bone hangs on it | `rig.insert` where it was |
| a brush (`skeleton.designer.paint`) | `rig.paint`: one write of the mesh's vertices | the vertices before |

## Acceptance

The plugin's cases (`skeleton.designer.cases.xdef.ts`) run over `fixtures/`, a copy of hanim's arm. They read the bones as a tree and the hand's mesh, add a finger and take it back, turn the upper arm and take it back, paint the upper arm's weight on the hand and take it back, and show that a bone still holding a slot is not taken out. Weight painting itself is held by hanim's `rig_tool_test`: the vertex stays where it was in the bind pose, and the undo restores the file's bytes.

## Limits

- The brush is an operation (`skeleton.designer.paint`, which an agent sends or a person types in the console). Strokes painted by hand over the rig's picture need a canvas that draws a mesh's vertices and their weights; omui.ui.manipulate moves boxes. They come with the three-dimensional part (HA8, ED4's viewport).
- Constraints (IK, transforms, paths) and clips are edited in the properties and keys editors. Editing them here, and skeletons in three dimensions, are DS5's later steps.
