// A formula's glyphs and rules into a display list, node by node.
module mrender.text.math;

import std;
import mlibs.geom;
import mlibs.text;
import mlibs.text.math;
import mrender.vector;

namespace mrender::text::math {

void paint(const mlibs::text::math::Layout& formula, mlibs::text::FontRef font, DisplayList& list, mlibs::geom::Point origin, const Paint& paint) {
    const FontRef drawn{font.id};
    const auto& glyphs = formula.glyphs;
    for (std::size_t start = 0; start < glyphs.size();) {
        // A run: the glyphs that follow of the same node and size (a word's letters, a grown glyph's parts).
        std::size_t end = start + 1;
        while (end < glyphs.size() && glyphs[end].node == glyphs[start].node && glyphs[end].size == glyphs[start].size) ++end;
        list.begin_node(glyphs[start].node);
        list.draw_glyphs(drawn, glyphs[start].size, origin, end - start, [&](std::span<Glyph> out) {
            for (std::size_t index = 0; index < out.size(); ++index) {
                const auto& item = glyphs[start + index];
                out[index] = {item.glyph, {item.x, item.y}, item.node, 0, 0, 0};
            }
        }, paint);
        list.end_node();
        start = end;
    }
    for (const auto& rule : formula.rules) {
        list.begin_node(rule.node);
        list.fill_rect({origin.x + rule.x, origin.y + rule.y, rule.width, rule.height}, paint);
        list.end_node();
    }
}

}  // namespace mrender::text::math
