# hanim.document

An animation as a document: `<name>.animation.xdef.json` names its objects (shapes, their fill, stroke and place) and its program (steps composed in sequences, parallels, staggers, waits and loops). This package reads it, makes it in an engine and records any moment of it.

```cpp
import hanim.document;

auto document = hanim::document::read(text, {});              // or every problem, each at its JSON pointer
auto player   = hanim::document::Player::open(std::move(*document));
player->record(seconds(0.5), list);                          // the stage at 0.5 s, a display list
```

- **Read whole or refused whole.** Every problem is reported at once with where it is: a JSON pointer, or the line and column where the syntax breaks. `vary` reads the same text with one value changed, for alternatives side by side.
- **One reading, two hosts.** The studio ([apps/hanim](../../apps/hanim)) writes and renders documents with it; a page's player plays them with it. What a document means is not written twice.
- **Outlines made of others, live.** `{"combine": {"how": "subtract", "of": ["card", "lens"], "keep": false}}` is an object whose outline is its `of` objects' outlines united, subtracted (each later one from the first), intersected or exclusive-or'd, at every moment from where and how those are then. The result keeps their curves (`mlibs.geom`'s regions), has its own paint and steps, clips and draws on like any path, morphs into a shape and a shape into it. Its origin is where the first of `of` stands; `of` takes a split text and another combination; a ring is refused with its path. `Stage::frame` gives a track's frame with the outline in it, which the recorder, `sample` and the Lottie export all read.
- **Said by relation.** `"at": {"node": "spark", "size": 1}` stands an object where a node of the world is seen through the camera, as near as it is; `"at": [520, {"y": "dot"}]` takes a coordinate, its own steps moving the rest. `{"line": ["dot", "pen"]}` is a stroke between two objects, nodes or places; `{"trace": {"of": "pen", "from": "start"}}` the way an object has gone since, curves within 0.02 units of it, found a thirtieth of a second at a time and kept. Of a node of the world, it is the way in the world (kept there within 5·10⁻⁴ of its units) seen by the camera as it is at each moment: a ribbon in the stroke's colour, as wide as each place is near (`width` where it is as far as what the camera first looks at). `glow` on a line or a trace is its own light, which blooms. Each is found from the others at the moment asked for (`Stage::frame`, the path `combine` takes), so a moment sought is the moment played; a ring is refused with its path, and so is a step that would move what is taken, with the step that moves what it is taken from. A morph starts from, or arrives at, the outline as the step begins or ends.
- **A world is a host's.** `world` and every step that moves in it (`place_to` … `color3_to`, `turn_through`, `place_through`, the camera's steps, `flow_to`, `burst`) are read by one reader a host with a 3D scene gives (`Extensions::reads_world = world_reader`): nodes, meshes, clouds, characters, lights, the camera, and points that follow a node (`WorldPoint`: what a camera looks at, where a node is held or goes). A host without it refuses a document with a world at `/world` and each such step at its place, so a page's player carries none of that reading.
- **A picture in the picture.** `{"picture": {"file": "boards/a.webp", "size": [w, h]}}` or `{"picture": {"animation": {…}, "size": [w, h]}}` (with `radius`, `start`, `speed`, `loop`) is a box about the object's origin filled with a file's picture or another animation's, centred, what sticks out cut off; it is placed, turned, scaled, faded and clipped like any object, and not filled or morphed. At the object's moment t it shows its own `start` + `speed` × t (`speed` 0 holds one), held at its ends unless it loops (`picture_moment`): seeking and going back give the same pixels. The inner document is read by the same reader, a problem in it named through the outer one (`/objects/0/shape/picture/animation/program`); pictures of animations go 4 deep, 32 pictures at most in all. A file is beside the document (no `..`, no absolute path). A host that draws pictures says so (`Extensions::pictures`) and gives each one's image (`Recorder::show`, `picture_paint`); a page's player refuses them by name.
- **A host's extensions.** Formulas, graphs, a 3D world with its camera and characters and combined outlines need a text engine, a mesh pass, a skeleton and the geometry that combines. A host that has them gives them (`Extensions`; the studio gives all of them: `.links = document::links()`, which also finds what is said by relation); in one that does not, a document that asks for them is refused at its place, saying what to do instead.
- **More than its objects.** `Stage` holds what is of the whole picture at a moment: the view (`view_to`), the emitters' grains, a gradient on its way to another, and time turned back (`rewind`: the time an object is seen at is a function of the time asked for, so a sought moment is the played one).
- **Any moment, in any order.** `Player` holds a document made in an engine of its own and records any moment into a display list, a node an object, so a pixel says who drew it. `Cast` (which track draws each object, and from when) and `Recorder` are its parts, for a host that drives the engine itself.

## Agent surface

A part of hanim ([the core](../../README.md)): its operations are the subject `document` of the command ([apps/hanim](../../apps/hanim)), which reads through this package.

## Combining: what it costs and where it stops

- A page's player does not give `links()`, so it refuses a `combine`, a `line`, a `trace` and a taken `at`: with the combining the web player is 3,095,678 B shipped (`wasm-size`, 2026-12-23), over its budgets of 2,995,000 B and 2,631,000 B of code (`apps/player/size.budget.xdef.json`); 90 KB of it is the combining of the regions, the rest the finder here. The player turns it on by giving the extension, once it has the room.
- A frame in which nothing a combination is made of has changed combines nothing and allocates nothing of its own (`tests/combine_cost_test.cpp`). Where something has, it is combined once: two outlines of 200 curves cost 0.27 ms a frame at the median and 0.32 ms at p99, drawing included, on the development machine (release, 2026-12-23, loaded).
- The curves are the operands' own, cut where they cross, to a double's figures: the outline is the same however near it is seen, so a zoom combines nothing again.
- An operand's outline counts while it is on the stage, however faint: its paint and opacity are not looked at (an exit that only fades leaves its hole; one that shrinks it to nothing takes it away).
- A morph from a combination starts from its outline at the step's start and one into it arrives at its outline at the step's end; the operands' moves during the morph do not bend it.
- A combination's drop squashes about the foot of its outline at that moment. A graph's lines, particles and the world's nodes have no outline.

## Limits

- The document's version is 1; another is refused.
- An object's shapes are the plane's; the world's nodes are the extension's, moved by the steps that name a `node`.
