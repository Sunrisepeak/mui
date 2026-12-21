# mlibs.lottie

Lottie animations as data: the model of the Lottie Animation Community's specification (1.0.1, the ratified subset, with its JSON Schema), read and written with every member the model does not know kept, each problem at its JSON pointer. The format alone: hanim maps the model to its objects (its `lottie` feature), and the asset importer, the site and the benchmarks read it too.

```cpp
import mlibs.lottie;
namespace lottie = mlibs::lottie;

auto animation = lottie::read(text, "loader.json");   // std::expected<Animation, std::vector<json::Problem>>
if (!animation) return animation.error().front().text();
// loader.json:12:31: /layers/0/shapes/0/c/k: a colour has three or four components, from 0 to 1 ([1, 0.5, 0])

for (const auto& layer : animation->layers)
    if (const auto* shapes = std::get_if<lottie::ShapeLayer>(&layer.kind)) …;   // layer.at == "/layers/0"

const std::string again = lottie::write(*animation, {.pretty = true});   // read(again) == *animation
```

## The model

- **The specification's objects, typed.** The composition (`Animation`: frame rate, in and out points, size, assets, markers, slots, layers); the five layer types (precomposition, solid, image, null, shape) with the visual layer's transform, auto-orient, matte and masks; the eleven shapes (group, path, rectangle, ellipse, polystar, fill, stroke, gradient fill and stroke, transform, trim path); properties as a value, keyframes (time, value, hold, easing handles, a position's spatial tangents) or the slot that gives them; split positions. Each struct's fields name the Lottie key they hold.
- **What the model does not know is kept.** A member with no field (`ddd`, `meta`, `mn`, `ix`, a text layer's `t`, an effect) is in its object's `extra` as its JSON text, in the order read, and `write` puts it back. A layer or shape of a type the model does not know (`ty` 5, `"rp"`) is `UnknownLayer` or `UnknownShape`, with all that is its own in `extra`. An enumeration holds any value of its type, so a constant the specification does not name is kept too.
- **Beyond the specification.** The features players share (lottie-web and ThorVG as the reference) that the specification has not ratified are read into the same model, written back, and named by `beyond_specification(animation)` with each use's pointer: text layers (their documents typed and keyframed: text, font, size, colours, justification, tracking, line height, box; the options, path and animators kept), fonts, effects (their values typed by kind: slider, angle, colour, point …), blend modes, 3D, a layer as a matte (`td`), the mask modes beyond the four, repeaters, merge paths, offset paths, pucker and bloat, rounded corners, zig-zag, twist, expressions (read, never evaluated), glyphs (`chars`, kept), and layers and shapes of a type the model does not know.
- **Slots.** `read_slot<T>(slot)` reads a slot's property as the type of the properties that name it, so a player gives each its value.
- **Places.** Every object holds the JSON pointer it was read at (`at`): a mapping that cannot take an object says where it is.
- **Reading.** Through `mlibs.json`: a member of the specification with the wrong shape is a problem at its pointer, line and column, saying what it holds and what to write; malformed JSON is one problem at its place. Reading is as lenient as players are where the specification is stricter than the files in use (a scalar written as `[100]`, a property without `a`, an older file's last keyframe without `s`); validation against the schema says what is outside it.
- **Validation.** `validate(text)` holds a file to the specification's JSON Schema (1.0.1 as published, carried in the program as `lottie_schema` by `build.mcpp`), through `mlibs.json`'s checker: each problem at its pointer, line and column. Reading is more lenient than the schema, so a file that reads may still have problems: what a player keeping to the specification may refuse.
- **Writing.** The model's members in the specification's order, then the kept ones; numbers in their shortest form that reads back as the same double; compact, or pretty with two spaces a level. `read(write(a)) == a`, and writing what was read again gives the same text.

## Agent surface

An animation is data: its JSON, the model read from it (each object with its pointer) and the problems at their pointers, each with what to write. The library has no catalog of its own; a domain that imports Lottie (hanim's `lottie` feature, the asset importer) serves reading, the problems and the model's objects through its catalog, so an agent reads a file, is told what is wrong where, and edits the same objects a person's editor does.

## State

Preview. Done: the model of the specification 1.0.1, reading, writing with the round trip and kept members, the features beyond the specification typed and named, validation against the specification's schema. The corpus (`tests/corpus`, its README: the specification's 24 example and test files, its 2 invalid ones, 51 of Skia's Skottie test animations) is read, written, read back to the same model and written again to the same text; the specification's files are valid against its schema as read and as written, its invalid ones are not, and what three of them use beyond it is named. Next: hanim's mapping (its `lottie` feature) is the first user; larger files from players' corpora as the mapping meets them.

## Users

hanim's `lottie` feature (the mapping to its objects, import and export), the asset importer, the comparison benchmarks' Lottie files.

Run `mcpp test -p mlibs.lottie`.
