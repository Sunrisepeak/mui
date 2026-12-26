// A formula's glyphs and rules into a display list, node by node.
module mrender.text.math;

import std;
import mlibs.geom;
import mlibs.text;
import mlibs.text.math;
import mrender.vector;

namespace mrender::text::math {

namespace {

// An item's colour (RGBA, 0: the formula's own paint).
Paint paint_of(std::uint32_t color, const Paint& formula) {
    if (color == 0) return formula;
    return Paint::solid(mlibs::geom::Color::rgba8(static_cast<std::uint8_t>(color >> 24), static_cast<std::uint8_t>(color >> 16 & 0xff),
                                                  static_cast<std::uint8_t>(color >> 8 & 0xff), static_cast<std::uint8_t>(color & 0xff)));
}

void rule(const mlibs::text::math::RuleItem& item, DisplayList& list, mlibs::geom::Point origin, const Paint& formula) {
    list.begin_node(item.node);
    if (item.shape == 2) {  // a line (\cancel's diagonals, \phase's slant), `height` thick
        Path line;
        line.move_to({origin.x + item.x, origin.y + item.y}).line_to({origin.x + item.x + item.width, origin.y + item.y + item.run});
        list.stroke_path(line, {.width = item.height}, paint_of(item.color, formula));
    } else {
        list.fill_rect({origin.x + item.x, origin.y + item.y, item.width, item.height}, paint_of(item.color, formula));
    }
    list.end_node();
}

}  // namespace

void paint(const mlibs::text::math::Layout& formula, mlibs::text::FontRef font, DisplayList& list, mlibs::geom::Point origin, const Paint& paint) {
    const FontRef drawn{font.id};
    // Backgrounds first (\colorbox), under everything.
    for (const auto& item : formula.rules)
        if (item.shape == 1) rule(item, list, origin, paint);
    const auto& glyphs = formula.glyphs;
    for (std::size_t start = 0; start < glyphs.size();) {
        const auto& first = glyphs[start];
        if (first.mirrored != 0) {  // \reflectbox: drawn about its origin, mirrored left to right
            list.begin_node(first.node);
            list.push_transform(mlibs::geom::Affine::translate(origin.x + first.x, origin.y + first.y) * mlibs::geom::Affine::scale(-1, 1));
            list.draw_glyphs(drawn, first.size, {0, 0}, 1, [&](std::span<Glyph> out) { out[0] = {first.glyph, {0, 0}, first.node, 0, 0, 0}; },
                             paint_of(first.color, paint));
            list.pop_transform();
            list.end_node();
            ++start;
            continue;
        }
        // A run: the glyphs that follow of the same node, size and colour (a word's letters, a grown glyph's parts).
        std::size_t end = start + 1;
        while (end < glyphs.size() && glyphs[end].node == first.node && glyphs[end].size == first.size && glyphs[end].color == first.color &&
               glyphs[end].mirrored == 0)
            ++end;
        list.begin_node(first.node);
        list.draw_glyphs(drawn, first.size, origin, end - start, [&](std::span<Glyph> out) {
            for (std::size_t index = 0; index < out.size(); ++index) {
                const auto& item = glyphs[start + index];
                out[index] = {item.glyph, {item.x, item.y}, item.node, 0, 0, 0};
            }
        }, paint_of(first.color, paint));
        list.end_node();
        start = end;
    }
    for (const auto& item : formula.rules)
        if (item.shape != 1) rule(item, list, origin, paint);
}

}  // namespace mrender::text::math
