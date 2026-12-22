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
- **Outlines made of others, live.** `{"combine": {"how": "subtract", "of": ["card", "lens"], "keep": false}}` is an object whose outline is its `of` objects' outlines united, subtracted (each later one from the first), intersected or exclusive-or'd, at every moment from where and how those are then. The result keeps their curves (`mlibs.geom.outline`), has its own paint and steps, clips and draws on like any path, morphs into a shape and a shape into it. Its origin is where the first of `of` stands; `of` takes a split text and another combination; a ring is refused with its path. `Stage::frame` gives a track's frame with the outline in it, which the recorder, `sample` and the Lottie export all read.
- **A host's extensions.** Formulas, graphs, a 3D world with its characters and combined outlines need a text engine, a mesh pass, a skeleton and the geometry that combines. A host that has them gives them (`Extensions`; the studio gives all four: `.combine = document::outlines()`); in one that does not, a document that asks for them is refused at its place, saying what to do instead.
- **More than its objects.** `Stage` holds what is of the whole picture at a moment: the view (`view_to`), the emitters' grains, a gradient on its way to another, and time turned back (`rewind`: the time an object is seen at is a function of the time asked for, so a sought moment is the played one).
- **Any moment, in any order.** `Player` holds a document made in an engine of its own and records any moment into a display list, a node an object, so a pixel says who drew it. `Cast` (which track draws each object, and from when) and `Recorder` are its parts, for a host that drives the engine itself.

## Agent surface

A part of hanim ([the core](../../README.md)): its operations are the subject `document` of the command ([apps/hanim](../../apps/hanim)), which reads through this package.

## Combining: what it costs and where it stops

- A page's player does not give `outlines()`, so it refuses a `combine`: with it the web player grew by 164,653 B (2,944,353 → 3,109,006 B shipped, `wasm-size`, 2026-12-23), over its budgets of 2,995,000 B and 2,631,000 B of code (`apps/player/size.budget.xdef.json`), most of it Clipper2 (58 KB), the finder here (33 KB) and `restore_curves` (22 KB). The player turns it on by giving the extension, once it has the room.
- A frame in which nothing a combination is made of has changed combines nothing and allocates nothing of its own (`tests/combine_cost_test.cpp`). Where something has, it is combined once: two outlines of 200 curves cost 0.27 ms a frame at the median and 0.32 ms at p99, drawing included, on the development machine (release, 2026-12-23, loaded).
- The curves are the operands' own, cut where they cross. Where two outlines nearly touch, what is nearer than a twentieth of a pixel of the picture is one (`pixels`, the view's zoom and the object's scale set it, in steps of two).
- An operand's outline counts while it is on the stage, however faint: its paint and opacity are not looked at (an exit that only fades leaves its hole; one that shrinks it to nothing takes it away).
- A morph from a combination starts from its outline at the step's start and one into it arrives at its outline at the step's end; the operands' moves during the morph do not bend it.
- A combination's drop squashes about the foot of its outline at that moment. A graph's lines, particles and the world's nodes have no outline.

## Limits

- The document's version is 1; another is refused.
- An object's shapes are the plane's; the world's nodes are the extension's, moved by the steps that name a `node`.
