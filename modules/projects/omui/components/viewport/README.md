# omui.ui.viewport

A 3D scene seen from an orbiting camera, with a grid under it, the chosen object outlined and handles on it that move, turn or scale it; every gesture one action of the person's (`scene_viewport`). The picture is [mrender.mesh](../../../mrender/mesh)'s reference pass of a scene of objects; what lies over it is [mrender.overlay](../../../mrender/overlay); the pointer's ray is put on an axis or a plane by `mlibs.geom`'s `on_axis` and `on_plane`.

```cpp
import omui.ui.viewport;

Value yard = Value{}.set("objects", Value::List{Value{}.set("id", "crate").set("mesh", "box").set("position", Value(Value::List{Value(0.0), Value(0.5), Value(0.0)})),
                                                 Value{}.set("id", "ball").set("mesh", "sphere").set("colour", Value(Value::List{Value(0.2), Value(0.45), Value(0.85)}))});
Element view = scene_viewport({.id = "scene", .scene = yard, .tool = "translate"});
view.on("edited", [](const Value& v) { save(v.get("scene")); });     // a gesture's end, a key, an agent
view.on("picked", [](const Value& v) { show(v.get("item")); });      // a click on a pixel: the object that drew it
```

- **The scene.** `viewport::Scene` is objects (`id`, `name`, `mesh` — `box`, `sphere`, `cylinder`, `plane`, each 1 across, or the owner's number —, `colour` or the owner's `material`, `position`, `rotation` as a quaternion, `scale`, `locked`, `hidden`) and lights (`sun`, `point`). `viewport::read` and `write` turn a `Value` into a scene and back, a problem coming with its place (`objects[2].position: three numbers`). An object is addressed `object.<id>`; its instance in mrender's scene is a number made of the id, the same in every run. `SceneViewport::use(source)` gives the owner's meshes, materials, textures and lighting beyond the four unit meshes.
- **What it shows.** The mesh pass's picture, drawn once and again only when something it shows changes (the scene, the camera, the size; a choice, a hover and a tool are the overlay's alone); over it the grid, the chosen object's silhouette (and its box, dimmer behind a surface) and its handles, the hovered one lighter and the one in hand yellow. The handles are one size on the screen at any distance. Translate: three arrows, three planes, a centre that moves in the view. Rotate: three rings. Scale: three cubes and a centre, along the object's own axes.
- **A person works it.**
  - A press on an object chooses it and tells `picked`; on the background it chooses nothing, and a drag orbits (Shift, or the right or middle button: pans; the wheel dollies).
  - A press on a handle and a drag takes it: the object follows the hand (the picture is drawn from a copy while the hand is down — the scene's value is written once, at the end), snapped (a distance to `snap`, a turn to `snap_angle`, a factor to `snap_scale`; Ctrl, Cmd on Apple platforms, held: free). At the end it is one `perform` of `set_transform`: one entry of the window's history, and undone it puts back the very numbers (the turn is a quaternion, so a turn taken back is the same bits).
  - Where the view lies along the axis, or in the plane, of the handle taken, the ray has no answer (`mlibs.geom`'s `DragRefusal::parallel`): the object stays where the last answer put it, never a place thrown across the world, never a NaN.
  - W, E and R choose the tool; Tab goes from object to object; the arrows and Page Up/Down nudge by `snap` (Shift fourfold); F frames; Escape lets go.
- **An agent works it** through the same actions (`set_transform`, `move_object`, `rotate_object`, `scale_object`, `add_object`, `remove_object`, `drag_handle`, `set_scene`, `select`, `nudge`, `orbit`, `zoom_by`, `pan`, `set_camera`, `frame_selected`) on the node, or on an item: every object (`<id>/object.<id>`) and, for the chosen one, each of its handles (`<id>/handle.x` …) with `drag` — by a distance, degrees or a factor. `drag_handle` is the edit the pointer makes, exact (not snapped), in one action.
- **Events.** `changing` while a handle is in hand (one a frame at most), `edited` once for each edit, by whoever made it, with the scene as it now is, and `picked` for a click on a pixel (the object's address, empty for the background).
- **No document, no history, no animation.** It holds the scene its `scene` property gives it and writes the edited one back; the history is the window's (S-12). It draws state only.

**Why a package of its own (D-99).** The dependency it isolates: the 3D scene, the mesh pass and the overlays (`mrender.scene`, `mrender.mesh`, `mrender.overlay`) and `mlibs.geom`'s handle projection, which a 3D editor needs and no application of the base components does.

## Agent surface

The part of the viewport an agent reaches (the package is `agent = { part = "omui.agent" }`: the application's interface is its subject).

- **Subject and addresses.** The node `<id>` (role `canvas`) and its items: `<id>/object.<id>` (role `group`) and, with an object chosen, `<id>/handle.x|y|z|xy|yz|zx|free` (role `button`). `selected` holds an object's address.
- **Observation.** The node's value is the scene as data (`viewport::write`); its description counts the objects and says the choice, the tool and the camera, or names a `scene` that did not read with the place. An object's item says where it is and stands where it is drawn; a handle's says what `drag` takes. `frame.at` on a pixel of the picture answers the object that drew it — its id, instance, triangle and depth — or the handle drawn over it.
- **Operations and effects.** All `reversible`, each with its inverse in the window's history: the edits of an object by `set_transform` of what it was (the very place, turn and size), the scene's by `set_scene` of the scene before, the camera's by `set_camera` of the camera before, a choice by `select`.
- **Causes.** A gesture is one `perform` of the person's, an agent's request is the agent's action: the journal tells which; `edited` carries what was made (`move_object`, `rotate_object`, `scale_object`, `add_object`, …) and where.
- **Preview and time.** `describe` and a dry run of an action state what it would make; nothing here depends on time.
- **Budgets and tiers.** On a host with a device the scene is drawn there (`mrender.mesh.gpu`; the grid by `mrender.overlay.gpu`) and shown where it was drawn (`Services::add_device_picture`): nothing copied, nothing read back but the depth and who drew each pixel (two 4-byte pictures: the overlay's hiding, and a click). The reference draws it where there is no device and for what the device does not do (shadows by rays, a picture of the surroundings); `reference()` draws the same scene by it and the host's test holds the device's picture to it (640 × 400 on lavapipe and on the RTX 4080: mean difference 0.002 and 0.003 levels, 6 pixels further than 6 levels from the reference and none further than a level but those, the depth within 1e-4 everywhere, the object each pixel names the same but for 6). The overlay is about six hundred commands (the outline only inside its object's window, the handles). **Frame floor (D-187), `host/sdl3/gpu/tests/viewport_pacing_test.cpp` on the real display (RTX 4080, screen 2, 120 Hz; 40 objects, orbited every frame, 960 × 540):** paced, 234 frames shown at 120.7 frames a second, the interval's p50 8.35 ms and p99 9.87 ms; free (no vsync), a frame's own work 4.18 ms at p50 and 5.98 ms at p99 (a second run 4.21 and 6.03) — of which the grid's exact compositing (a copy of the picture and a pass that writes each level as the reference works it out, where the device's own blend was a level off in one pixel of five) is about 2.5 ms, a frame's work was 1.70 and 2.44 with the device's blend. Before the device: 66.2 ms at p50 and 76.5 ms at p99, 14.8 frames a second. The interval's p99 is above D-187's 8.3 ms (a refresh is 8.33 ms; a few of the frames come late by a fraction of one) — red 198 stays open for that. At rest the picture is not drawn again, so a still scene costs the overlay's list.
- **What it cannot do.** One object chosen at a time (no box selection yet); no scene graph of parents and children (an object's place is the world's); on a device a click names the object that drew the pixel but not the triangle (`frame.at` says the triangle only where the reference drew).

```sh
mcpp test -p omui.ui.viewport
```
