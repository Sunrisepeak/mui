# hanim.visual

hanim's bridge to mrender (D-327): every tie of hanim to the renderer is in this package — the visual representation (`hanim.visual`) and a program's frames recorded into mrender's display list with their materials and effects (`hanim.render.vector`, [src/render/vector](src/render/vector); it was the core package's feature `render-vector`). The core knows no renderer.

Hanim's visual representation (L3, D-120), universal motion ([D-93](../../../../../.agents/docs/2026-11-01-openmui-universal-motion-design.md)): what a node drew, as matter a motion moves; and morphs between two drawings of it.

- **Matter** (`Matter::extract`): a range of a display list (a node's) taken apart into pieces — each drawable command, or a group drawn whole (an effect's layer inside it, a nested root's range) — with what it is drawn under (the transform from the range's start, its clips, the plain layers' opacity) and whose it is (its node's keys, given by the caller; its place among the node's pieces of its class). A style's effect layer around everything is kept as the wrapper.
- **Morph**: two matters matched — by node and place, then by meaning (a node whose key changed but whose role and name did not), then glyph by glyph inside matched text runs (their longest common subsequence) — and drawn between them as a pure function of time: matched pieces travel (transform decomposed, rectangles, radii, OKLab colours, paths of the same verbs, glyph positions and sizes), what only one has fades. Before its start, the first drawing; settled, the second's pixels exactly. Curves are tweens or springs (an interrupted morph's velocity carried on); pieces can start together, in document order or by distance from the middle.

It knows display lists, not views: the view runtime ([omui.view](../../../omui/view)) gives node markers their keys and decides when a drawing changed and which motion its slot holds.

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
text with no setter, an image, dashes, clips, masks, filters, markers, patterns, a stroke by a gradient, a radial
gradient off its centre or stretched, a gradient mixed in linear RGB, an opacity over overlapping things, a nested
viewport's clip that cuts. `svg::draw` records the object as it stands through hanim.render.vector.

`tests/visual/svg_test.cpp` holds it to resvg's static suite: of 608 files (35 directories), 504 are taken with nothing
refused, and each is drawn at the size of resvg's own picture and compared pixel by pixel — every one within one
pixel in a thousand more than 64 of 255 apart, 243 of them the very same pixels; four differ by design (the reader
keeps to CSS where resvg does not, or sizes a drawing without a size another way) and are listed. A refused case is
checked by its line and its way out; a set text by its glyphs' parts and pixels.

## Drawn paths, repeats, masks and letter ranges (HA5, `hanim.visual:ink`)

hanim.core's trim, repeater and range selector, recorded into the display list: `stroke_trimmed` (a path drawing itself on), `repeated` (a drawing under each copy's transform and, where it is not opaque, a layer), `masked` (content through a track matte — mrender's MR5: the matte's alpha or luminance, or their opposites; either side animates by what it draws), `style_glyph_range` (the letters of a `DrawGlyphs` run styled by a range's weights: `mixed(rest, target, weight)`). Every one is a function of its numbers, so any time is the same drawing. `tests/visual/ink_test.cpp` samples each over its whole course on the CPU renderer — a path's ink up to its progress at nine times with an interruption (turned back at 0.6), a count growing from one copy to four with each copy's opacity, a matte circle growing then closing in (centre, corner and edge pixels in alpha, inverted and luminance modes), a range sweeping ten letters and turning back — and holds the pictures' pixels, not two endpoints.
