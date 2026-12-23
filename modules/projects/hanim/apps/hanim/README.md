# hanim, the command

The `hanim` command (package `sunrisepeak.hanim.studio`): animation as a document an Agent or a person writes, checked, sampled and rendered without a GUI (subject `document`, module `hanim.studio`), the timeline every editor shares checked, read at a moment, edited and an edit taken back (subject `timeline`, module `hanim.timeline.tool`; [the timeline in depth](../../docs/timeline.md)), animation state machines checked, tried at a moment of their trial and edited (subject `machine`, module `hanim.machine.tool`), and two-dimensional rigs checked, posed at a moment of a clip, drawn and edited (subject `rig`, module `hanim.rig.tool`; [rigs in depth](../../docs/rig.md)).

```sh
hanim document.check  --file examples/bounce.animation.xdef.json                   # the plan: duration, tracks, markers — or every problem
hanim document.sample --file examples/bounce.animation.xdef.json --at 0.5 --at 2   # where each object is, its scale, rotation, fill and bounds
hanim document.at     --file examples/bounce.animation.xdef.json --at 1.9 --object star
                                                                   # the steps that govern that moment: JSON pointers, timing, JSON
hanim document.vary   --file examples/bounce.animation.xdef.json --set /program/items/0/bounces --value 0 --value 4 --out /tmp/bounce
                                                                   # each variant a row at the same moments: /tmp/bounce.variants.png
hanim document.format  --part emitters    # a part of the format, with an example of it; without a part, the list
hanim document.example --name bounce      # a whole document to begin from; without a name, the list
hanim document.render --file examples/bounce.animation.xdef.json --out /tmp/bounce --to webp --to apng --to gif --fps 30
                                                                   # /tmp/bounce-000.png …, .strip.png, .webp, .png, .gif, .report.xdef.json
hanim document.render --file src/film.ts#opening --out /tmp/opening --fps 60 --from 12 --until 14
                                                                   # an export of a module, a part of it: its frames 720 … 839, under the numbers they have in it
hanim document.export --file examples/bounce.animation.xdef.json --out /tmp/bounce.json --fps 30
                                                                   # the stage as a Lottie animation; its keyframes and bytes
hanim document.set    --file examples/bounce.animation.xdef.json --pointer /objects/1/fill --value '"#3366ff"'
                                                                   # one value changed where it is, the rest byte for byte
hanim machine.at      --file examples/button.machine.xdef.json --time 0.6
                                                                   # active states, each source's place and weight, the bound properties
hanim rig.at          --file examples/arm.rig.xdef.json --clip wave --time 0.5
                                                                   # each bone in the world, the IK's reach, what the mask cuts
```

Its operations are four catalogs: the documents' ([`studio.ops.xdef.ts`](studio.ops.xdef.ts), listed in [`src/catalog`](src/catalog); how an Agent authors with it is its tasks, [studio.ops.md](src/catalog/studio.ops.md)), the timelines' ([`timeline.ops.xdef.ts`](timeline.ops.xdef.ts), [timeline.ops.md](src/timeline/catalog/timeline.ops.md)) the machines' ([`machine.ops.xdef.ts`](machine.ops.xdef.ts), [machine.ops.md](src/machine/catalog/machine.ops.md)) and the rigs' ([`rig.ops.xdef.ts`](rig.ops.xdef.ts), [rig.ops.md](src/rig/catalog/rig.ops.md)). The command is the subjects `document`, `timeline`, `machine` and `rig` behind the tool kernel's entries (meng.agent:host): every answer is records, a line each, the data first and the result last; exit 0 done, 1 the document or the work failed (its problems listed, with the ways out), 2 arguments that make no request. `hanim mcp` offers the same operations to an MCP client. Over a directory (`Timelines(directory)`), `timeline` is also a designed subject (meng.agent.design@1): its timelines, their tracks and clips are nodes (`<timeline>/<track>/<clip>`, by index), a clip's `at` and `length` are properties in seconds (to the nearest frame) written by `timeline.edit` (`at_seconds`, `length_seconds`), each timeline's clips are the spans of its time, and its files are its sources; every edit says what it changed and is taken back for whoever made it by `timeline.restore`, the text before put back only while the file is what the edit left (`stale` otherwise). An edit reaches its clip's stretch of time before and after it (the facet `reach`), so two agents each claiming a stretch of one track (`claim` with `span`) edit their own clips side by side. An edit writes the file in the timeline's one form; its undo gives back the bytes it had. Over a directory (`Machines(directory)`), `machine` is a designed subject too: a machine's inputs, states (nested as its chart nests them), transitions, bindings and trial are nodes (`<m>/states/<name>/<child>`, `<m>/transitions/<i>`), their properties typed and written by `machine.set`, the structure by `machine.insert`, `remove` and `move`, every edit read whole before it is written; a machine's time is its trial's, a span each time a state is active. `Rigs(directory)` is the same for rigs (bones, slots, skins and their attachments, constraints, clips and their tracks as nodes; a clip's tracks and keys its time; the pose at a moment its picture); `machine` and `rig` share their files and their four changes (`meng.agent.documents`).

## The document (`<name>.animation.xdef.json`, version 1)

A stage (`size` in pixels, `background`), its `objects` (each an `id`, a `shape` about its origin, a `fill` and/or a `stroke`, where it stands: `at`, `rotation` in degrees, `scale`; `hidden`: drawn only while it moves) and one `program`: a step, or steps composed. The command tells the format a part at a time, each with an example the tests read (`hanim document.format`, then `--part text`):

| Part | What it holds |
|---|---|
| `shapes` | `rect`, `circle`, `ellipse`, `polygon`, `star`, `path` (SVG path data, holes included), `text`, `formula` (LaTeX, its terms matched by structure in a `morph`), `graph` (axes and functions of x) |
| `combine` | One outline from others' at every moment (`unite`, `subtract`, `intersect`, `exclude`): a window cut by a disc that goes on moving, letters knocked out of a card; the result is an object like any other. `sample` tells the objects it is made of (not drawn: `drawn` false), and `at` the steps that move them. A page's player does not play it yet (its size budget) |
| `links` | Said by relation, found at every moment: `at` taken from a node of the world as the camera sees it (with its size) or a coordinate of another object's, a `line` between two, the `trace` of the way one has gone. A page's player does not play them (its size budget) |
| `text` | A line in one weight of a variable font, whole (one outline: it morphs into any shape) or `split` in letters or words, each an object a step takes in turn (`each` seconds apart) |
| `fill` | A colour, or a gradient along a line (`linear`) or out from a centre (`radial`); a morph carries one gradient into the other |
| `composing` | `sequence`, `parallel`, `stagger`, `wait`, `loop` (`alternate`), `marker` |
| `moves` | `move_to`/`by`, `rotate_to`/`by`, `scale_to`/`by`, `fill_to`, `fade_to`, `morph`, `drop`, `arc_to`, `swap`, `reorder`, `turn` |
| `entrances`, `cues` | hanim's recipes by name: `fade_in`, `rise_in`, `pop_in`, `write_in` … and their exits; `pulse`, `shake`, `bounce`, `nudge` …; the idle `bob`, `breathe`, `orbit`, `sway` … |
| `ease` | A curve by name, a `cubic-bezier`, `steps`, or a `spring` that takes as long as it takes to settle |
| `emitters` | Particles at a place or on an object as it moves, from a moment or a marker on: a burst or a rate, a life, a cone, gravity, drag, a size and a colour over the life; a sought moment has the grains a played one has |
| `look` | What the picture is seen through: `"night"` in one word, or `bloom`, a `shutter` (its angle and samples), `exposure`, `vignette`, the `air` (its haze, how far things fade in it). A lamp is any object or world's node with `glow` and `reach`: its colour lights the letters, meshes and points near it, and the air. A glowing sphere is a ball of light of its size: the shadows it casts in a world are soft by it, and a glossy surface there mirrors the ball as it is seen, no brighter |
| `stage` | `view_to` (the plane moved, scaled and turned under the eye), `rewind` (time turned back for everything but what a later step moves) |
| `world` | A 3D stage behind the plane: meshes, light, a camera that follows, glides through keys, is held by a hand and racks its focus |
| `cloud` | Tens of thousands of points of light as one node: a sphere, a box, a torus, a surface that travels, a text, a character; `flow_to` takes each point from one form to the next, `burst` throws them out from a node. Through a shutter each is drawn along its way: a fast one is a line of light however few the looks. A form has an edge and a far side; the camera's `focus` blurs what is nearer and farther |
| `character` | A glTF's figure that walks, looks and reaches |

An object's `opacity` is the whole object's, apart from its fill: `fade_to` sets it, an exit leaves it at 0 and an entrance brings it back, and it holds through moves and morphs. Steps on different things of an object — its place, turn, size, fill, opacity — may overlap; two on the same one are refused, each with the step it meets and until when, all in one answer. `read` checks the whole document and reports every problem at its JSON pointer (`/program/items/2/ease: …`), or a syntax error at its line and column. Objects that do not move stand still behind those that do.

**Examples to take away**: [the documents](examples/README.md) — a loader, a toast, a success check, a like, a badge, an error shake, a card shuffle, a menu, a page transition, confetti, a logo reveal … — each composed from the recipe library, each kept valid and moving by the tests. **Films** are projects of code, cut from documents: [One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot).

An object whose first step is an entrance is not on the stage before that entrance begins; objects are drawn in the document's order (its z order) whatever the program's order.

## As a design's sources

`DocumentSources` (`:sources`, D-160's L0, D-204) is a directory's animation documents as `meng::agent::Sources`, so Live Design's history and a workspace hold them beside another domain's (meng composes them with the interface's view documents).

- An edit is read and opened whole before anything is written.
- Documents may be added and removed.
- Its state is what the documents do: each one sampled at sixteen moments, every object's drawn state hashed.

It keeps the design adapter's contract (meng.agent.sources@1, `tests/sources_test.cpp`).

## As a designed subject

Given a directory, `Documents` is a designed subject (`meng.agent.design@1`, Meng Studio's generic editors and any agent read it without knowing hanim): its documents as a tree (`<doc>`, `<doc>/objects/<id>`, `<doc>/program/<i>/<j>…`), each node's properties typed (colours, vectors in px, durations, eases, references to objects, the step's kind) and each written by `document.set`; `document.insert`, `remove` and `move` change the structure, by a node's address or by a file and a JSON pointer alike; `document.edit` takes several of these as one change of one document: each worked out on the text the ones before it left, the document read, opened and written once, and taken back as one, the last first. An edit is spliced into the text at its pointer (mlibs.ts:source; a document has no null values, so `null` takes a member out: `documents::assign`) and the document read whole before it is written, so a change and its inverse leave the file byte for byte as it was. `time` is a document's steps' spans and markers, `preview` its picture at a moment, `at` the object that drew a pixel (the CPU raster's object ids) and the steps moving it then, `space` each object's box at a moment (the pixels it drew) moved by its `at`, `diff` what differs from another state of the documents (`version`: their texts read in place of the directory's), `assets` the files the documents name beside them (a world node's glTF) with their content's hash and the nodes naming each. Each edit reports what it changed by address and the request that takes it back (the kernel's book of changes: `changes`, a participant's own `undo`). It passes the design service's suite (`tests/design_test.cpp`). A window turns on `write_behind`: an edit's file is written off its thread, in order (`DocumentWrites`), and every reading — an edit's, a check's, the sources and so the history — sees the latest edit at once; `flush` waits for the disk, and so does the documents' end. A file the disk would not keep stays what readers get and is written again before the next edit, which is refused with the reason while it still fails (`DocumentWrites::settle`); a directory is the same however it is named (`proj`, `proj/`). The documents merge as they are made (`DocumentSources::merge`): each document's JSON three ways by mlibs.json (objects and world nodes by id, steps by place), applied as splices to ours' text so its form is kept; a place changed apart is a conflict at its node (`bounce/objects/ground` `fill`) with `document.set` by file and pointer to take theirs. The command line and tests write at once.

## How it runs

`Studio::open` makes the objects in an Engine of its own and the steps a hanim Program, then operates it through `hanim.control` — `animation.prepare`, `animation.play`, `animation.pause`, `animation.seek` — each call admitted by `meng.agent.control` and listed in the answer. Any moment can be asked for in any order and gives the same numbers and the same pixels. Frames are drawn by `hanim.render.vector` into mrender's CPU raster.

A document may have a `world`: a 3D stage behind the plane's objects — `{"camera": {"at", "look", "fov"}, "light": [x, y, z], "nodes": [{"id", "mesh": {"box": [w, h, d]} | {"sphere": r} | {"cylinder": {…}} | {"surface": {"y": "0.3*sin(2x)*cos(2z)", "x", "z", "cells"}} | {"axes": length} | {"gltf": "file.glb"}, "color", "roughness", "metallic", "at", "rotation": [x, y, z, w], "scale"}]}` — with the steps `place_to`, `turn_to`, `turn_through` (keys by squad, the angular velocity continuous at each), `scale3_to`, `color3_to`, `place_through` (one smooth way through places and points) on a `node`, and `camera_to`, `camera_through`, `camera_orbit`, `camera_dolly`, `camera_hand`, `focus_to`. A point is a place or follows a node or a figure's joint (`{"node", "joint", "plus", "turned"}`; a camera's may `lag`): a shot tracks what goes on its own feet, a node's `at` holds it there, and `place_to` or `place_through` to a point let it go from where it was and hand it on, a light thrown from one hand and caught by the other; the camera is a function of the time like all else. It is drawn by mrender's mesh pass as a picture under the plane's display list (mrender.frame composes them); a pixel of it names the node and the channels that placed and coloured it (`Studio::world_at`; `at` gives `<doc>/world/<node>` and the steps moving it); `<doc>/world` and `<doc>/world/<node>` are design nodes (a node's `rotation` typed `rotation`, a quaternion). `Studio::draw_world` draws the same world on a device — the mesh pass's GPU path into a colour and a depth target, nothing read back, held to the reference by `world_device_test` — and `Documents::drawn` gives a document with a world as the plane's display list with that drawing under it (`Drawn::world`), which an editor draws on its window's device, or takes `preview` where it has none.

**A character** (the plan's DS5). A node whose mesh is a skinned glTF may have a `character`: what its figure does, written down. Its pose at a moment is a function of the time and of where the nodes it names are (hanim.skeleton's `Performer`), so a moment is sought as it is played, and the reference and a device draw it alike (`character_test`, `world_device_test`: on an RTX 4080 at most 49 of 64,102 pixels past 6 levels).

| `character` | |
|---|---|
| `plays` | `{ clip, start, speed, loop, fade }`: the file's clips one after another, each gone over to in `fade` seconds |
| `turns` | `{ joint, keys: [{ time, to, ease }] }`: joints turned beyond what plays, in their own space |
| `looks` | `{ name, joint, joints, at, mix, most, facing }`: a joint that looks at a node or a place, the ones above it sharing the turn |
| `reaches` | `{ name, joint, joints, to, mix, pole }`: a joint brought to a node or a place by the joints above it (two: a limb, exact; more: a chain) |

What hangs on a joint in the file (a hat, a sword) goes with it. A clip, a joint or a node that is not there is refused at its pointer, with the nearest name. Its parts are design nodes (`<doc>/world/<node>/joints`, `plays`, `turns`, `looks`, `reaches`) with typed properties. `document.character` reads the pose at a moment: each joint's place and turn in the world, the clips, how far each reach ended. `document.key` keys a joint there, said outright (`to`), more than it is turned (`by`) or as it is to be turned in the world (`world`), one change taken back to the byte. Meng Studio's skeleton designer works on these. Not here: morph targets' weights, root motion (the node is moved by steps), feet that stand on the ground.

Formulas and graphs are nodes of the designed subject too: `<doc>/objects/<id>/<term>` by the term's address in the formula's tree (`0.sup`; its `latex` property written in place in the formula's LaTeX), `<doc>/objects/<id>/axes` and `…/function.<k>` (math_document_test: a term written through `props`, the picture changed and taken back by `undo`; x² → x³ sampled at 60 moments changing only the exponent's pixels).

Tests (`mcpp test -p sunrisepeak.hanim.studio`): the example's whole course sampled (the fall, two bounces lower each time, the landing, the travel, the star's spring overshooting and settling, the morph into the box); frames differing through the course and repeating exactly; every kind of problem reported where it is.

Its own package because its dependencies (JSON, image encoding, the CPU raster) are a tool's, not hanim's.
