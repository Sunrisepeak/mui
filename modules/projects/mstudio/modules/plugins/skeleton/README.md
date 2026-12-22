# skeleton.designer — the skeleton designer

This is a script plugin of Meng Studio's workbench (view role, the plan's DS5, its two-dimensional part). It shows a rig of hanim's (`hanim.skeleton.rig`, the `rig` subject): its bones in tree order, a mesh with what each vertex has of the chosen bone, its constraints, its clips and the chosen one's tracks.

![The hand's weights of the upper arm while a stroke is drawn along its edge](media/weights.png)

The plugin reads the rig as an agent does, with `tree`, `props` and `rig.weights`, and changes it only through the subject's own requests. Each answer's `undo` is the request that takes the change back. It keeps which bone, mesh and clip the view works on (`skeleton.designer.choose`).

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `skeleton-designer` shows a rig
mstudio plugin check modules/plugins/skeleton              Meng Studio's suite on it
```

## What an edit becomes

| In the view | The rig's request | Its undo |
|---|---|---|
| Add child (`skeleton.designer.add`) | `rig.insert` of a bone under the chosen one, at its tip | `rig.remove` of it |
| Turn ±15° (`skeleton.designer.turn`) | the bone's `rotation` write | the turn before |
| Remove (`skeleton.designer.remove`) | `rig.remove` of the bone; refused while a slot or a bone hangs on it | `rig.insert` where it was |
| a stroke over the mesh (`skeleton.designer.brushed`; `skeleton.designer.paint` by the world's places) | `rig.paint`: one write of the mesh's vertices | the vertices before |
| Reach (`skeleton.designer.reach`) | `rig.edit`: a target bone at the tip under the root, and an IK of the bone and the one above it | both taken out |
| a constraint's mix, Other elbow, Remove (`mix`, `bend`, `release`) | `rig.edit` of every mix it has; `rig.set` of `bend`; `rig.remove` | the values before; the constraint put back |
| Add clip (`skeleton.designer.clip`) | `rig.insert` of a clip | `rig.remove` of it |
| Key ±15° (`skeleton.designer.key`) | `rig.key` of the bone's turn at the area's moment, more than the clip has there | the key before, or the key or the track taken out |
| Unkey (`skeleton.designer.unkey`) | `rig.edit`: the bone's keys at that moment out, a track with its last | the keys put back |

A stroke counts each vertex once, by how near the stroke's line comes to it (omui.ui.manipulate's `point_brush`, hanim.skeleton's `flat::painted`), so the same stroke gives the same weights however often the pointer was heard. A new target is put where the bone's tip is, so making a bone reach moves nothing until the target does.

## Acceptance

The plugin's cases (`skeleton.designer.cases.xdef.ts`) run over `fixtures/`, a copy of hanim's arm with a spare bone. They read the bones, the mesh and its weights; add, turn and remove a bone; paint by a place and by a stroke; make a bone reach, change a mix and an elbow and take a constraint out; add a clip, key a bone twice at one moment and unkey it; each taken back. A bone that still holds a slot is not taken out. `skeleton_designer_test` draws a stroke with the pointer in the workbench's window. The painting, the weights read and the keys are held by hanim's `rig_tool_test`, each undone to the file's bytes.

## Limits

- The clip's keys are shown as times. A dope sheet over them needs the rig's tracks as the design protocol's `keys` properties, which hold a number a key; a rig's are pairs but for a turn.
- A path's points and a transform constraint's offsets are edited in the properties editor.
- Skeletons in three dimensions are DS5's last step.
