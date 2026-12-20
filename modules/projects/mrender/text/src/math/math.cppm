// mrender.text.math — a laid-out formula drawn (feature `math`; design 2026-12-20 §25.2, D-352): its glyphs and its
// rules into a display list, each inside its node (begin_node with the formula's node id), so a frame that keeps
// object ids answers which term drew a pixel.
//
//     auto placed = *mlibs::text::math::layout(formula, *fonts.shaper_face(face), units_per_em, {.size = 40});
//     mrender::text::math::paint(placed, fonts.font(face, 400), list, {20, 60}, Paint::solid(ink));
//     // after a CpuFrame render with object_ids: formula.by_id(frame.at(x, y).object) is the term under (x, y)
//
// Only glyphs and rectangles: the renderer draws them as it draws any text (GlyphCache) and any fill.
export module mrender.text.math;

import std;
import mlibs.geom;
import mlibs.text;
export import mlibs.text.math;
import mrender.vector;

export namespace mrender::text::math {

// The formula with its origin (the start of its baseline) at `origin`: one DrawGlyphs for each run of glyphs of one
// node at one size, one fill for each rule, each in its node; the glyphs carry their node in `cluster`.
void paint(const mlibs::text::math::Layout& formula, mlibs::text::FontRef font, DisplayList& list, mlibs::geom::Point origin, const Paint& paint);

}  // namespace mrender::text::math
