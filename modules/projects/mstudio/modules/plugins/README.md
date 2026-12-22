# Meng Studio's plugins

Plugins of the workbench written in the plugin framework (the design 2026-12-20 §17): each a directory of its own holding `<name>.plugin.xdef.ts`, found by `mstudio open --plugins modules/plugins` and checked by `mstudio plugin check`. They are no packages: a script plugin is its manifest, its catalog, its code and its views; one that requires a domain (`requires: ["hanim.documents@^0.1"]`) carries `fixtures/`, the project its examples and cases are asked in.

| Plugin | |
|---|---|
| [animation](animation) | `animation.timeline`: the animation designer — a timeline's clips, each start and length dragged or typed, what plays at the area's moment; every clip's keys on a dope sheet, the chosen clip's curves and properties; written live by an agent through the plugin's design |
| [formula](formula) | `formula.designer`: the formula designer — a formula as its LaTeX source and its tree of terms, each editing the other (a term's LaTeX written in place), the picture following; a derivation laid out as steps the program morphs between by structure |
| [machine](machine) | `machine.designer`: the state machine designer — the states and transitions of an animation state machine or of a canvas's behaviour as a graph; a machine's active states at the area's moment, its inputs tried live into the trial; each edit one request of the subject's own (`machine`, `behavior`) |
| [scene](scene) | `scene.designer`: the 3D designer — a world in omui.ui.viewport (hanim's documents, meng's worlds), its nodes moved, turned and sized by their handles (the kernel's `place`), new boxes, spheres and cylinders added by the world's own kind, a node painted, the camera aimed at it |
| [skeleton](skeleton) | `skeleton.designer`: the skeleton designer — a rig's bones as a tree, one added at another's tip, turned, made to reach a target, taken out; its weights painted by strokes over the mesh; constraints mixed and removed; clips added and bones keyed at the area's moment; each the rig's own request |
| [vector](vector) | `vector.tools`: the vector tools — shapes and pen paths drawn into a domain, a shape's anchors and handles edited, shapes combined and offset; outlines computed by the `vector` service, each change written through the shape's property of type `path` and taken back by the domain |
| [world](world) | `world.panel`: a world of meng's played from the editor — Play, Step, Stop; its seats with who sits in each, the person sitting through `studio.sit`; the events of its consequences |
