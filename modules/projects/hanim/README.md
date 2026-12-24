# hanim

A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.

![A triangle morphing into a circle through its material, sampled as a pure function of time](media/triangle-circle-material.webp)

[One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot), a short film of a minute: type standing in water, points in space, someone who walks and throws, a camera that follows — twelve documents written as code.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **The same bits everywhere**: any time sought gives one answer on GCC, LLVM and Wasm | stable | [golden_test](tests/core/golden_test.cpp) |
| **One engine for UI, video and games**: seekable programs and interruptible channels share one arbitration | stable | [drive_test](tests/engine/drive_test.cpp) |
| **Morphs across representations**: properties, contours, display lists and glyphs, as a function of time; matched parts turn along arcs about the centre their two ends' similarity leaves fixed | stable | [path_morph_test](modules/visual/tests/path_morph_test.cpp), [turn_test](modules/visual/tests/visual/turn_test.cpp) |
| **Agent-native**: an agent plans, plays, seeks and reviews any frame without a GUI | preview | [stage_test](apps/hanim/tests/stage_test.cpp) |
| **Forty-one recipes**, each sampled through its course; the entrances, exits and cues by name for what draws itself too (`Recipe::named("write_in")`: a pose at a moment) | stable | [docs/recipes.md](docs/recipes.md), [cue_test](tests/core/cue_test.cpp) |
| **State machines that are functions of their inputs' timeline**: states play what hanim plays, handed over by nested crossfades; any instant sought again to the same bits, an interrupted fade continuous in value and rate; properties bound to its inputs, both ways | preview | [machine_test](tests/machine/machine_test.cpp), [docs/machine.md](docs/machine.md) |
| **Motion blur by sampling the exposure**: a shutter (angle, phase, softness, samples) gives the instants of a frame and their weights; each is drawn exactly and added by `mrender.effect`'s accumulation — right where things turn or change shape, where a velocity buffer is not; the same bits for the same frame, in any order; the samples fall to one (no blur) when a frame cannot pay for more | preview | [shutter_test](tests/core/shutter_test.cpp), [shutter_blur_test](apps/hanim/tests/shutter_blur_test.cpp) |
| **Particles that are only seen, at any moment**: an emitter (a seed, a cone, a speed, a rate or a burst, a life, gravity and drag, a size and a colour over the life) gives the particles alive at a time from that time alone — a scrub, a seek or a frame at 120 fps between a world's 60 steps costs one sample, in any order the same bits; what carries matter is the simulation's (meng.particles) | preview | [emitter_test](tests/core/emitter_test.cpp) |
| **Marker tracks, and steps on the beat**: a timeline's markers have a kind (cue, beat, onset, word, chapter) and a strength; `track` and `after`/`before`/`nearest` find them in time, `align` snaps steps to them, makes them follow the markers one for one or holds them for the next; `on_beats` pulses an object on each beat of a track, skipping a beat that falls inside the last cue | preview | [markers_test](tests/timeline/markers_test.cpp), [beats_test](tests/program/beats_test.cpp) |
| **A first cut from what was done**: the record of a session of work becomes a timeline — long waits pressed, each thing held long enough to see and read, the camera on the change — with the way from film time to record time and back; the same record, the same bytes | preview | [direct_test](tests/timeline/direct_test.cpp) |
| **A film's speed chosen after**: a cut as the work was made, as the window showed it, or every shot as long as the next, and a speed curve inside a clip — the source's time its exact integral, kept through cuts, trims and stretches; every frame drawn from the record | preview | [tracks_test](tests/timeline/tracks_test.cpp), [direct_test](tests/timeline/direct_test.cpp) |
| **Played in a page as the studio renders it**: an npm package plays documents, Lottie files and state machines on a canvas, each moment the native picture to the pixel; an agent on the page has the same operations | preview | [player_test](apps/player/tests/player_test.cpp), [package_test](apps/player/tests/native/package_test.cpp) |
| **Lit by what is in it**: an object that glows lights the type, shapes, meshes, points and air near it; clouds have faces, a near and a far, and a lens's focus; a frame says what lit a pixel | preview | [light_test](apps/hanim/tests/light_test.cpp) |
| **A pointer that goes as a hand does**: `Travel` is the way of least jerk, bowed, its time by Fitts's law; taken over on its way it keeps its place and speed, and its end may move; `trail` is what of the way stays to be seen, asked of the same way a moment earlier, nothing kept | preview | [travel_test](tests/core/travel_test.cpp) |
| **Shapes that keep their corners**: a morph pairs the two outlines' features by the least work, so a corner goes to a corner; what goes leaves first, what comes arrives last | stable | [shape_pair_test](tests/core/shape_pair_test.cpp) |
| **Shapes made of others, live**: one outline united with others, cut by them, what they share or what only one of them has, at every moment of their moves — on the curves themselves, so it is the same at any zoom, and an object like any other: painted, stroked, morphed | preview | [document_test](modules/document/tests/document_test.cpp), [example](apps/hanim/examples/live-shapes.animation.xdef.json) |
| **Lottie and SVG in and out**: a file becomes objects that can be edited and animated, a document becomes a Lottie file; what is not supported is refused with its place in the file | preview | [lottie_test](modules/visual/tests/visual/lottie_test.cpp), [svg_test](modules/visual/tests/visual/svg_test.cpp) |
| **Figures in the plane**: bones, weighted meshes, reaches and springs, posed at any time; edited by the same operations a person's drag makes | preview | [rig_tool_test](apps/hanim/tests/rig_tool_test.cpp), [docs/rig.md](docs/rig.md) |
| **Formulas that change term by term**: a formula's parts are objects; between two formulas only what differs moves, aligned by structure | experimental | [formula_test](modules/math/tests/formula_test.cpp) |
| **3D on the same timeline**: node transforms, materials and morph weights as channels; a moment draws the same bytes however it is reached, and a pixel names the part that put it there | experimental | [scene_test](modules/scene/tests/scene_test.cpp) |

## Start

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # import hanim;
```

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | The core, `sunrisepeak.hanim`: `core/` always; `object` to `engine` by default; `timeline`, `machine` (`machine-kernel`: the machines alone, what `hanim.skeleton` runs on; `machine`: with the documents), `agent` by feature ([docs/engine.md](docs/engine.md)) |
| [modules](modules) | [visual](modules/visual), the bridge to mrender; [scene](modules/scene), the bridge to its 3D scenes; [document](modules/document), an animation as a document; [math](modules/math), mathematical pictures; [rhi](modules/rhi), device kernels; [skeleton](modules/skeleton), skeletal animation |
| [apps](apps) | [hanim](apps/hanim), the command: animation documents and timelines, checked, edited and rendered headless; [player](apps/player), the page's player, an npm package |
| [tools](tools) | `hanim-devtools`, this repository's checks |

## Agent surface

The engine is the subject `animation` (feature `agent`): observe, play, seek and steer any playback; a sought playback is that position's pose. Catalog [hanim.ops.xdef.ts](hanim.ops.xdef.ts); the whole table: [docs/agent.md](docs/agent.md).

## Status

Stable: the core, the engine, the timeline, the morphs, the recipes. Preview: skeletons, GPU batches, the command, state machines (`machine`, over the preview `mlibs.statechart`) ([docs/status.md](docs/status.md)).

### Known limitations

- **Lottie's effects** (part): bulge and transform effects are refused by name, and chained mattes are drawn as the specification says, where players differ.
- **3D breadth** (part): no cloth on a character, no captured faces; a page's player draws no 3D scene.
- **Runtimes** (specialised): C++ and WebAssembly; none for iOS, Flutter or a third party's engine.

## In the system

Layer 2, the one owner of general animation, on [mlibs](https://github.com/meng-engine/mlibs) and [mrender](https://github.com/meng-engine/mrender); used by omui, meng, gongfu and Meng Studio. Apache-2.0.
