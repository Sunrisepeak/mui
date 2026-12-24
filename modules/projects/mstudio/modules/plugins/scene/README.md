# scene.designer — the 3D designer

This is a script plugin of Meng Studio's workbench (view role, the plan's DS4). It shows a world, which is what a designed subject places in three dimensions (meng.agent.design@1's facet `world`; hanim's documents: a document's `world`; meng's worlds: a world document, `level`), in omui.ui.viewport. The subject is the one whose tree holds the area's node, unless a request names it. A node's handles move, turn and size it. The plugin adds boxes, spheres and cylinders, paints a node and aims the camera at a node.

The plugin reads the world as an agent does, through `space` with `dimensions: 3`, and writes it only through the domain's catalog. It writes a viewport's edit through the kernel's `place`, which sends the requests the node's placement names (its `at`, `rotation` and `scale` for hanim; `at`, `turn` and `scale` for a world's entity) in one transaction. It adds a node through the world's own kind's insert, read from `tree` with its kinds, and then sets the node's mesh. It writes a material or the camera's aim through the property's own `write`. Each answer's `undo` holds the requests that take the change back.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `scene-designer` shows a world
mstudio plugin check modules/plugins/scene                 Meng Studio's suite on it
```

The world fills the window. A press on a node chooses it in its subject (`scene.designer.choose`), so its properties show at the right; over the world are what the handles do, the forms to add, and the chosen node's colour, roughness and the camera aimed at it.

## What an edit becomes

| In the view | Written by | Its undo |
|---|---|---|
| a handle's drag, a key, an agent's viewport action (`scene.designer.edited`) | the kernel's `place`: the placement's properties, one transaction | the properties as they were |
| Box, Sphere, Cylinder (`scene.designer.add`) | the world's kind's insert, then the new node's `mesh` and `at` | the node's kind's remove |
| the chosen node's swatches and roughness (`scene.designer.paint`) | the node's `color`, `roughness`, `metallic` | the values before |
| Look at (`scene.designer.look`) | the world's `look` | the aim before |

## Acceptance

The plugin's cases (`scene.designer.cases.xdef.ts`) run over `fixtures/`, a hanim document whose world holds a floor, a crate and a ball. Each case runs and is then taken back: the world is read as a scene and as rows, the crate is moved by a viewport's edit, a sphere is added, the ball is painted, and the camera is aimed at the crate. [scene_designer_test](../../../apps/mstudio/tests/cli/scene_designer_test.cpp) runs the view in the editors headless. It moves the crate through the viewport and paints the ball with a swatch, and the person's undo gives the file back its bytes each time.

## In a window

The 3D viewport in a real window — at rest, hovered, pressed, dragged part of the way and focused by the keyboard — written by `mstudio-devtools check states --sheets` ([the tool](../../../tools/devtools/README.md)).

![The designer's states, left to right](media/states.webp)

## Limits

- A node is added as a unit box, sphere or cylinder. A glTF file, a surface and the axes are added in the source, and are then moved, turned and sized here.
- A node is taken out through its kind's `remove` in the outline, not here.
- A glTF file's node is drawn as a box of its size: the viewport is given each node's form, not the file's meshes. The document's picture on the canvas shows it as it is.
