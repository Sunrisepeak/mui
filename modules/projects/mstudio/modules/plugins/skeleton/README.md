# skeleton.designer

Skeletons designed with one view and the same operations, whether a rig in the plane or a character in space.

![A character in space: its joints as a tree and in the viewport, what it looks at and reaches for, the file's clips](media/figure.webp)

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `skeleton-designer` shows a rig
mstudio plugin check modules/plugins/skeleton              Meng Studio's suite on it
```

| | A rig in the plane | A character in space |
|---|---|---|
| Its data | hanim's rig, the subject `rig` | A skinned glTF in a document's world, the subject `document` |
| Bones | Added, turned, removed | Its file's; posed by the viewport's handles |
| Skin | Weights painted by strokes; a stroke counts each vertex once | Seen in the preview and the 3D editor |
| Constraints | Reach, other elbow, mix | Look, reach, mix |
| Clips | Keys of a bone's turn | Which plays when; a joint's keys |

It reads as an agent does and changes only by the subject's requests; each answer's `undo` takes the change back.

![The designer's states, left to right](media/states.webp)

Limits: clip keys are shown as times, without a dope sheet; a path's points and a transform constraint's offsets are edited in the properties. What each edit becomes: [docs/designers.md](../../../docs/designers.md#the-skeleton-designer).
