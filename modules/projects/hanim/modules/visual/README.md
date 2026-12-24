# hanim.visual

hanim's bridge to mrender (D-327): every tie of hanim to the renderer is in this package — the visual representation (`hanim.visual`) and a program's frames recorded into mrender's display list with their materials and effects (`hanim.render.vector`, [src/render/vector](src/render/vector); it was the core package's feature `render-vector`). The core knows no renderer.

Hanim's visual representation (L3, D-120), universal motion ([D-93](../../../../../.agents/docs/2026-11-01-openmui-universal-motion-design.md)): what a node drew, as matter a motion moves; and morphs between two drawings of it.

- **Matter** (`Matter::extract`): a range of a display list (a node's) taken apart into pieces — each drawable command, or a group drawn whole (an effect's layer inside it, a nested root's range) — with what it is drawn under (the transform from the range's start, its clips, the plain layers' opacity) and whose it is (its node's keys, given by the caller; its place among the node's pieces of its class). A style's effect layer around everything is kept as the wrapper.
- **Morph**: two matters matched — by node and place, then by meaning (a node whose key changed but whose role and name did not), then glyph by glyph inside matched text runs (their longest common subsequence) — and drawn between them as a pure function of time: matched pieces travel (transform decomposed, rectangles, radii, OKLab colours, paths of the same verbs, glyph positions and sizes), what only one has fades. Before its start, the first drawing; settled, the second's pixels exactly. Curves are tweens or springs (an interrupted morph's velocity carried on); pieces can start together, in document order or by distance from the middle.

It knows display lists, not views: the view runtime ([omui.view](../../../omui/src/view)) gives node markers their keys and decides when a drawing changed and which motion its slot holds.

Prepared path morphs capture their geometry through the public
`hanim::import_path` adapter and shared `mlibs.geom` path validation. The local
path-to-contour parser is removed. This module selects the Hanim object feature
without its player or renderer features; it continues to use the existing core
shape plan for time sampling. Shared data capture does not yet provide the full
configurable UI-to-HObject animation policy or migrate all UI motion to Engine.

The C++ `motion::Options::vertex_path` consumes the public `hanim::PointPath`
operator for matched filled/stroked paths. It works on prepared contour
correspondence and compatible paths (including legacy open paths); no UI-local
trajectory implementation is added. Text, rectangles, layout and their hit
policies are unchanged. This option is not yet exposed through MotionSpec,
script props or the site's interactive gallery.

`Options::turn` turns matched parts (D-360): a matched path's two ends are related
by the similarity that best carries one onto the other (`hanim::Turn`, fitted over
all its contours), and the path moves along that similarity raised to the power t —
every point on an arc about its fixed point, the rest of the difference along
lines; a moving piece's transform turns likewise (`turned`, its linear part through
mlibs.math's polar form). `tests/visual/turn_test.cpp` holds a quarter-turned arrow's
points at their distance from the centre all the way.

The default stays linear. Invalid controls or unrepresentable float geometry
are reported through `path_morphs()` and the existing unsupported-path fallback.
Headless CPU tests check changed middle pixels, endpoint equality, actual-pose
retarget, seek repeatability and warm allocation-free geometry recording.

## SVG drawings as objects (HX3, `hanim.svg`, the feature `svg`)

`svg::to_object(document, options)` maps mlibs.svg's rendering tree to one of hanim's objects: a part a container (the
root, a group, a nested viewport, a `<use>` and what it draws, under `<use id>/<element>`), a part a shape (its
outline's contours, its fill and stroke with their rule, caps, joins and miter limit), a part a glyph of a text the
caller sets (`Options::set_text`; hanim.studio sets text with mlibs.text). Each part's id is its element's, so a person
or an agent names what to move, fade, draw on or morph as the file names it. A linear gradient becomes a material on
its part in the part's own space; an opacity is laid on the one thing it covers. What a part cannot hold is a
refusal with the element's line and column and what to write instead, the element left out or drawn without it: a
text with no setter, an image, clip paths, masks, filters, markers, patterns, a radial gradient with a focal radius or
stretched, a gradient mixed in linear RGB, an opacity over overlapping things, a stroke a nested viewport cuts. What SVG
strokes and one part's stroke cannot is a part under the shape's: its dashes, the caps of a length of none, a closed
line there and back; a fill a nested viewport cuts is cut exactly (mlibs.geom's outlines combined). `svg::draw` records the object as it stands through hanim.render.vector.

`tests/visual/svg_test.cpp` holds it to resvg's static suite: of 608 files (35 directories), 564 are taken with nothing
refused, and each is drawn at the size of resvg's own picture and compared pixel by pixel — every one within one
pixel in a thousand more than 64 of 255 apart (dashes along curves within two: resvg's run ahead of the arc length),
over 200 of them the very same pixels; the 44 refused are counted by their reasons (15 texts, which need a setter with
fonts, then clip paths, opacity over overlapping things, patterns); five differ by design (the reader
keeps to CSS where resvg does not, moves a focal point outside its circle onto it as SVG 1.1 asks, or sizes a
drawing without a size another way) and are listed. A refused case is checked by its line and its way out; a set text
by its glyphs' parts and pixels.

## Lottie animations (HX1, `hanim.lottie`, the feature `lottie`)

`lottie::import(model, options)` maps mlibs.lottie's model once to hanim's values: each animated property a course of
keys on hanim's eases (a keyframe's handles are a cubic-bézier `Ease`, `h` a hold, several handles one ease a
dimension), a position's spatial tangents a curve its keys travel along by arc length, a trim hanim.core's
`trim_contours` (each shape, or all as one), a repeater hanim.core's `repeat`. `Scene::draw` records the composition
at any time into a display list: layers with their parents, in and out points, start times, a precomposition's stretch
and time remap (clipped to its size), masks (adds, subtracts, intersects as mattes), track mattes chained as they
are given and a layer another takes as its matte drawn only as that matte, blend modes, shapes with their groups'
transforms and opacities, fills and strokes with their rules, caps, joins and dashes, linear and radial
gradients with their alpha stops (a radial one's highlight its focal point, MR7), slots given their values (mlibs.lottie's `read_slot`), a text layer's documents set
by the caller (`Options::set_text`). Each property is a pure function of the frame, so any frame in any order is the
same list. What it does not draw is a refusal at its JSON pointer with what to write instead: expressions, effects,
3D layers, images, merge, offset, pucker, zig-zag and twist modifiers, a mask's expansion.

Beside ThorVG (`omui-bench-lottie --corpus`, its frames drawn by `py/lottie_corpus.py`): mlibs.lottie's corpus of 75
files (the specification's 24 and 51 of Skottie's), five moments each, a frame counted alike when at most 1 % of its
pixels are more than 64 of 255 apart (2026-12-23). Of the 43 files nothing is refused of, 202 of 215 frames are alike
with ThorVG 1.0.4 and 210 with it or Skottie (`js/skottie.mjs`); the other five are a matte drawn through its own
matte, which the three draw three ways. Of all 74 files ThorVG loads, 347 of 370 frames are alike with it — the 31 with
an effect hanim refuses among them, where that says little: the two players are alike in 270. `tests/visual/lottie_test.cpp` holds the keys to the pixel: linear, eased, held and along a path, the
specification's files at four frames each in two orders, every refusal at a pointer its file has, a set text.

Writing (HX2): `lottie::bake(sample, options)` writes a drawing over time as a Lottie animation through mlibs.lottie's
writer — sampled at every frame, a shape layer a part (parented as the parts are), its transform, opacity, outline,
fill and stroke keyed only where they change (and either side of a change), so the animation is the drawing at every
frame and a line between; an outline whose points change in number is held between frames; the keyframes and the
bytes it took are returned. `hanim document.export` bakes a document with it: the bounce example (1.2 KB) at 30
frames a second is 51 KB, its frames hanim's own pixels when played back by hanim.lottie (studio_test) and by ThorVG
1.0.4 (0 % of pixels apart at five moments).

## Drawn paths, repeats, masks and letter ranges (HA5, `hanim.visual:ink`)

hanim.core's trim, repeater and range selector, recorded into the display list: `stroke_trimmed` (a path drawing itself on), `repeated` (a drawing under each copy's transform and, where it is not opaque, a layer), `masked` (content through a track matte — mrender's MR5: the matte's alpha or luminance, or their opposites; either side animates by what it draws), `style_glyph_range` (the letters of a `DrawGlyphs` run styled by a range's weights: `mixed(rest, target, weight)`). Every one is a function of its numbers, so any time is the same drawing. `tests/visual/ink_test.cpp` samples each over its whole course on the CPU renderer — a path's ink up to its progress at nine times with an interruption (turned back at 0.6), a count growing from one copy to four with each copy's opacity, a matte circle growing then closing in (centre, corner and edge pixels in alpha, inverted and luminance modes), a range sweeping ten letters and turning back — and holds the pictures' pixels, not two endpoints.
