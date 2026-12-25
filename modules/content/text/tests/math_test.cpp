// Formulas without a font file: the parser's tree and its addresses, and the layout over a made-up face whose MATH
// table is a few numbers here (a glyph is its code point; the variants and assemblies are glyphs past U+F0000).
// The layout with Latin Modern Math and its side-by-side numbers are the HarfBuzz provider's (../harfbuzz/tests).
import std;
import mlibs.text;
import mlibs.text.math;
import mcpplibs.mtest;
import mlibs.testing;

using namespace mcpplibs::mtest;
namespace text = mlibs::text;
namespace math = mlibs::text::math;

namespace {

constexpr std::uint32_t paren_large = 0xF0001, paren_huge = 0xF0002;
constexpr std::uint32_t root_large = 0xF0010, root_bottom = 0xF0012, root_extender = 0xF0013, root_top = 0xF0014;
constexpr std::uint32_t sum_display = 0xF0020;

// Latin Modern Math's constants, in the table's order (they are only numbers here).
constexpr std::array<std::int32_t, 56> constants{70,  50,  1300, 1300, 154, 250, 450, 664, 247, 344, 200, 363, 289, 108,
                                                 250, 160, 344,  56,   200, 111, 167, 600, 444, 677, 345, 686, 120, 280,
                                                 111, 600, 200,  167,  394, 677, 345, 686, 40,  120, 40,  40,  120, 350,
                                                 96,  120, 40,   40,   120, 40,  40,  50,  148, 40,  40,  278, -556, 60};

class FakeMath : public text::ShaperMath {
public:
    std::int32_t constant(text::MathConstant which) const override { return constants[static_cast<std::size_t>(which)]; }
    std::int32_t italic_correction(std::uint32_t glyph) const override { return glyph == 0x1D453 ? 90 : 0; }  // 𝑓
    std::optional<std::int32_t> top_accent_attachment(std::uint32_t glyph) const override {
        if (glyph == 0x1D44E) return 300;  // 𝑎: right of its middle
        return std::nullopt;
    }
    bool extended_shape(std::uint32_t) const override { return false; }
    std::int32_t kern(std::uint32_t, text::MathCorner, std::int32_t) const override { return 0; }
    std::vector<text::GlyphVariant> variants(std::uint32_t glyph, bool vertical) const override {
        if (!vertical) return {};
        if (glyph == U'(') return {{U'(', 1000}, {paren_large, 1500}, {paren_huge, 2400}};
        if (glyph == U'√') return {{U'√', 1000}, {root_large, 1500}};
        if (glyph == U'∑') return {{U'∑', 1000}, {sum_display, 1400}};
        return {};
    }
    std::optional<text::GlyphAssembly> assembly(std::uint32_t glyph, bool vertical) const override {
        if (!vertical || glyph != U'√') return std::nullopt;
        return text::GlyphAssembly{0, {{root_bottom, 0, 200, 600, false}, {root_extender, 200, 200, 400, true}, {root_top, 200, 0, 600, false}}};
    }
    std::int32_t min_connector_overlap() const override { return 20; }
};

class FakeFace : public text::ShaperFace {
public:
    explicit FakeFace(bool with_math = true) : with_math_(with_math) {}
    const text::ShaperMath* math() const override { return with_math_ ? &math_ : nullptr; }
    std::uint32_t glyph(char32_t code) const override { return code == U'☃' ? 0 : static_cast<std::uint32_t>(code); }
    text::GlyphBox box(std::uint32_t glyph) const override {
        switch (glyph) {
            case U'(': case U')': return {300, 0, 300, -250, 750};
            case paren_large: return {350, 0, 350, -600, 900};
            case paren_huge: return {400, 0, 400, -1050, 1350};
            case U'√': return {600, 0, 600, -200, 800};
            case root_large: return {650, 0, 650, -700, 800};
            case root_bottom: case root_extender: case root_top: return {700, 0, 700, 0, glyph == root_extender ? 400 : 600};
            case U'∑': return {800, 0, 800, -250, 750};
            case sum_display: return {1100, 0, 1100, -400, 1000};
            case U'+': case U'=': return {700, 0, 700, -50, 550};
            case 0x302: return {300, 0, 300, 500, 700};  // a hat over an x-height letter
            default: return {500, 0, 500, 0, 700};       // a letter or digit on the baseline
        }
    }
    bool covers(char32_t) const override { return true; }
    std::span<const std::uint8_t> bytes() const override { return {}; }
    std::size_t held() const override { return 0; }

private:
    bool     with_math_;
    FakeMath math_;
};

// Equal to a thousandth of a pixel: the layout's sums in floats.
bool near(float actual, float expected) { return std::abs(actual - expected) < 1e-3f; }

math::Formula read(std::string_view latex) {
    auto formula = math::parse(latex);
    expect(formula.has_value()) << latex << (formula ? "" : ": " + formula.error().what);
    return std::move(formula).value_or(math::Formula{});
}

math::Layout set(const math::Formula& formula, math::Style style = math::Style::display) {
    static const FakeFace face;
    auto placed = math::layout(formula, face, 1000, {.size = 100, .style = style});
    expect(placed.has_value()) << formula.source << (placed ? "" : ": " + placed.error().what);
    return std::move(placed).value_or(math::Layout{});
}

const math::NodeBox& box_of(const math::Formula& formula, const math::Layout& placed, std::string_view address) {
    static const math::NodeBox none;
    const math::Node* node = formula.find(address);
    expect(node != nullptr && placed.nodes.size() == formula.nodes.size()) << "no node " << address;
    return node && placed.nodes.size() == formula.nodes.size() ? placed.nodes[static_cast<std::size_t>(node - formula.nodes.data())] : none;
}

std::vector<const math::GlyphItem*> glyphs_of(const math::Formula& formula, const math::Layout& placed, std::string_view address) {
    std::vector<const math::GlyphItem*> out;
    if (!formula.find(address)) return out;
    for (const auto& glyph : placed.glyphs)
        if (glyph.node == formula.find(address)->id) out.push_back(&glyph);
    return out;
}

template <typename Item>
std::vector<std::uint8_t> bytes_of(const std::vector<Item>& items) {
    std::vector<std::uint8_t> out(items.size() * sizeof(Item));
    if (!items.empty()) std::memcpy(out.data(), items.data(), out.size());
    return out;
}


// Two trees the same node for node in everything but the bytes each was read from: "" or the first difference.
std::string difference(const math::Formula& one, const math::Formula& other) {
    if (one.nodes.size() != other.nodes.size() || one.root != other.root)
        return std::format("{} nodes against {}", one.nodes.size(), other.nodes.size());
    for (std::size_t at = 0; at < one.nodes.size(); ++at) {
        const math::Node &left = one.nodes[at], &right = other.nodes[at];
        const auto same_table = [](const math::Table& a_table, const math::Table& b_table) {
            return a_table.align == b_table.align && a_table.gaps == b_table.gaps && a_table.verticals == b_table.verticals &&
                   a_table.horizontals == b_table.horizontals && a_table.leading == b_table.leading && a_table.stretch == b_table.stretch &&
                   a_table.cells == b_table.cells && a_table.pairs == b_table.pairs && a_table.tagged == b_table.tagged &&
                   a_table.centred == b_table.centred && a_table.baseline == b_table.baseline && a_table.skip == b_table.skip;
        };
        const bool same = left.kind == right.kind && left.atom == right.atom && left.text == right.text && left.children == right.children &&
                          left.parent == right.parent && left.address == right.address && left.id == right.id && left.limits == right.limits &&
                          left.grows == right.grows && left.upright == right.upright && left.in_text == right.in_text && left.space == right.space &&
                          left.columns == right.columns && left.style == right.style && same_table(left.table, right.table) &&
                          left.height == right.height && left.raise == right.raise && left.thickness == right.thickness && left.scale == right.scale &&
                          left.color == right.color && left.border == right.border && left.notation == right.notation && left.classed == right.classed &&
                          left.link == right.link && left.attributes == right.attributes;
        if (!same) return std::format("node {} (`{}`, kind {})", at, left.address, static_cast<int>(left.kind));
    }
    return {};
}
}  // namespace

UTest cases{"text.math", [] {

    "the tree: nodes by role with addresses, the same address and id for the same structure whatever the text"_test = [] {
        const auto square = read("x^2"), cube = read("x^3");
        const math::Node* exponent = square.find("0.sup");
        expect(exponent != nullptr && exponent->kind == math::Kind::atom && exponent->text == U"2");
        expect(square.find("0")->kind == math::Kind::scripts && square.find("0.base")->text == U"𝑥") << "letters in math italic";
        expect(eq(exponent->id, cube.find("0.sup")->id) && cube.find("0.sup")->text == U"3");
        expect(square.find("0.sub") == nullptr) << "no subscript, no node";
        const auto braced = read("x^{2}");
        expect(eq(braced.nodes.size(), square.nodes.size()) && braced.find("0.sup") != nullptr && eq(braced.find("0.sup")->id, exponent->id))
            << "a group of one is that one";
        const auto fraction = read(R"(\frac{a+b}{\sqrt[3]{x}})");
        expect(fraction.find("0.num.1")->text == U"+" && fraction.find("0.num.1")->atom == math::AtomClass::bin);
        expect(fraction.find("0.den")->kind == math::Kind::radical && fraction.find("0.den.index")->text == U"3");
        expect(fraction.by_id(fraction.find("0.den.body")->id) == fraction.find("0.den.body"));
        const auto source = fraction.find("0.den");
        expect(eq(fraction.source.substr(source->source_begin, source->source_end - source->source_begin), std::string(R"(\sqrt[3]{x})")));
        const auto matrix = read(R"(\begin{pmatrix} a & b \\ c & d \end{pmatrix})");
        expect(matrix.find("0")->kind == math::Kind::fenced && matrix.find("0.body")->kind == math::Kind::matrix);
        expect(matrix.find("0.body.cell.1.0") != nullptr && matrix.find("0.body.cell.1.0")->kind == math::Kind::row);
    };

    "a refusal names the byte and the way out"_test = [] {
        const auto unknown = math::parse(R"(a + \foo b)");
        expect(!unknown && eq(unknown.error().at, std::size_t{4}) && unknown.error().what.contains("foo") && !unknown.error().way.empty());
        const auto open = math::parse(R"(\frac{a}{b)");
        expect(!open && !open.error().way.empty()) << (open ? "" : open.error().what);
        const auto missing = math::parse(R"(\frac{a})");
        expect(!missing && !missing.error().way.empty());
        const auto unmatched = math::parse("a}");
        expect(!unmatched && eq(unmatched.error().at, std::size_t{1}));
    };

    "the same formula and face lay out to the same bytes"_test = [] {
        const auto formula = read(R"(\sum_{i=1}^{n} \frac{\hat{a}_i^2}{\sqrt{1+x}} = \left( \begin{bmatrix} 1 & 0 \\ 0 & 1 \end{bmatrix} \right))");
        const auto first = set(formula), second = set(read(formula.source));
        expect(bytes_of(first.glyphs) == bytes_of(second.glyphs) && bytes_of(first.rules) == bytes_of(second.rules) &&
               bytes_of(first.nodes) == bytes_of(second.nodes));
        expect(first.width > 0 && first.ascent > 0 && first.descent > 0);
        expect(eq(first.nodes.size(), formula.nodes.size()));
        for (std::size_t at = 0; at < formula.nodes.size(); ++at) expect(eq(first.nodes[at].node, formula.nodes[at].id)) << formula.nodes[at].address;
    };

    "a superscript: smaller by the table's percentage, raised by SuperscriptShiftUp, after the base's italic correction"_test = [] {
        const auto formula = read("f^2");
        const auto placed = set(formula);
        const auto exponent = glyphs_of(formula, placed, "0.sup");
        expect(eq(exponent.size(), std::size_t{1}) && eq(exponent[0]->size, 70.0f)) << "70 %";
        // max(SuperscriptShiftUp 363, the 2's depth 0 + SuperscriptBottomMin 108): 36.3 px; a single letter drops nothing.
        expect(eq(exponent[0]->y, -36.3f)) << exponent[0]->y;
        expect(eq(exponent[0]->x, 50.0f + 9.0f)) << "after 𝑓's advance and its italic correction";
        const auto cramped = set(read(R"(\sqrt{f^2})"));
        const auto low = std::ranges::find_if(cramped.glyphs, [](const auto& glyph) { return glyph.glyph == U'2'; });
        expect(eq(low->y, -28.9f)) << "under a root the style is cramped: SuperscriptShiftUpCramped 289";
    };

    "both scripts keep SubSuperscriptGapMin between them"_test = [] {
        const auto formula = read("x_i^2");
        const auto placed = set(formula);
        const auto& above = box_of(formula, placed, "0.sup");
        const auto& below = box_of(formula, placed, "0.sub");
        const float gap = (below.y - below.ascent) - (above.y + above.descent);
        expect(gap >= 16.0f - 0.001f) << gap;
        expect(eq(above.x, below.x)) << "the same left edge without italic correction";
    };

    "a fraction: its bar on the axis, the numerator above, the denominator below, both centred"_test = [] {
        const auto formula = read(R"(\frac{a}{b+c})");
        const auto placed = set(formula);
        expect(eq(placed.rules.size(), std::size_t{1}));
        const auto& bar = placed.rules[0];
        expect(eq(bar.height, 4.0f) && eq(bar.y + bar.height / 2, -25.0f)) << "FractionRuleThickness 40 centred on AxisHeight 250";
        const auto& top = box_of(formula, placed, "0.num");
        const auto& bottom = box_of(formula, placed, "0.den");
        expect(top.y <= -67.7f && top.y + top.descent <= bar.y - 11.9f) << "display shift 677, gap 120 (at 70 %)";
        expect(bottom.y >= 68.6f && bottom.y - bottom.ascent >= bar.y + bar.height + 11.9f);
        expect(eq(top.x + top.width / 2, bar.x + bar.width / 2) && eq(bottom.x + bottom.width / 2, bar.x + bar.width / 2));
        expect(eq(bar.width, bottom.width) && eq(placed.width, bar.width + 2 * 12.0f)) << "null delimiters each side";
        const auto inline_fraction = set(formula, math::Style::text);
        expect(inline_fraction.ascent < placed.ascent) << "text style shifts less";
    };

    "a radical grows by its variants, then by its assembly, its rule over the body"_test = [] {
        const auto small = set(read(R"(\sqrt{x})"));
        expect(std::ranges::any_of(small.glyphs, [](const auto& glyph) { return glyph.glyph == U'√'; })) << "x 70 + gap 14.8 + rule 4 < the sign's 100";
        const auto middle = set(read(R"(\sqrt{\tfrac{a}{b}})"));
        expect(std::ranges::any_of(middle.glyphs, [](const auto& glyph) { return glyph.glyph == root_large; })) << "a text-style fraction: the 150 variant";
        const auto formula = read(R"(\sqrt{\frac{\frac{a}{b}}{\frac{c}{d}}})");
        const auto tall = set(formula);
        const auto parts = std::ranges::count_if(tall.glyphs, [](const auto& glyph) { return glyph.glyph >= root_bottom && glyph.glyph <= root_top; });
        expect(parts >= 4) << "an assembly with its extender repeated: " << parts;
        const auto& rule = *std::ranges::find(tall.rules, formula.find("0")->id, &math::RuleItem::node);
        const auto& body = box_of(formula, tall, "0.body");
        expect(eq(rule.x, body.x) && eq(rule.width, body.width));
        expect(rule.y + rule.height <= body.y - body.ascent - 5.0f + 0.001f) << "RadicalDisplayStyleVerticalGap 148 > 50 at least";
        const auto top_part = std::ranges::find_if(tall.glyphs, [](const auto& glyph) { return glyph.glyph == root_top; });
        expect(near(top_part->y - 60.0f, rule.y)) << top_part->y << "the sign's top at the rule's top";
    };

    "\\left( \\right) take the variant that covers the body around the axis"_test = [] {
        const auto plain = set(read("(x)"));
        expect(plain.glyphs.front().glyph == U'(');
        const auto grown = set(read(R"(\left( \frac{a}{b} \right))"));
        expect(grown.glyphs.front().glyph == paren_huge) << grown.glyphs.front().glyph;
        const auto& open = grown.glyphs.front();
        // The 2400 variant reaches from 135 above its baseline to 105 below; its middle goes on the axis, 25 up.
        expect(near(((open.y - 135.0f) + (open.y + 105.0f)) / 2, -25.0f)) << open.y;
        expect(grown.glyphs.back().glyph == U')') << "no variant for `)` in this face: it stays as it is";
    };

    "a big operator: its display variant in display style, limits above and below; scripts at its side inline"_test = [] {
        const auto formula = read(R"(\sum_{i=1}^{n} i)");
        const auto shown = set(formula);
        const auto sign = glyphs_of(formula, shown, "0");
        expect(eq(sign.size(), std::size_t{1}) && sign[0]->glyph == sum_display) << "DisplayOperatorMinHeight 1300 → the 1400 variant";
        const auto& upper = box_of(formula, shown, "0.sup");
        const auto& lower = box_of(formula, shown, "0.sub");
        const auto& whole = box_of(formula, shown, "0");
        expect(upper.y < sign[0]->y - 100.0f && lower.y > sign[0]->y + 40.0f);
        expect(eq(upper.x + upper.width / 2, whole.x + whole.width / 2) && eq(lower.x + lower.width / 2, whole.x + whole.width / 2));
        const auto inline_sum = set(formula, math::Style::text);
        const auto small_sign = glyphs_of(formula, inline_sum, "0");
        expect(small_sign[0]->glyph == U'∑');
        expect(box_of(formula, inline_sum, "0.sup").x >= small_sign[0]->x + 80.0f) << "scripts to the right";
    };

    "an accent centred on its base's attachment point, raised above AccentBaseHeight"_test = [] {
        const auto formula = read(R"(\hat{a} \hat{b})");
        const auto placed = set(formula);
        const auto hat = glyphs_of(formula, placed, "0");
        expect(eq(hat.size(), std::size_t{1}) && hat[0]->glyph == 0x302);
        if (hat.size() != 1) return;
        expect(eq(hat[0]->x + 15.0f, 30.0f)) << "at 𝑎's 300, not its middle 250";
        const auto hat_b = glyphs_of(formula, placed, "1");
        const auto base_b = glyphs_of(formula, placed, "1.base");
        expect(eq(hat_b.size(), std::size_t{1}) && eq(base_b.size(), std::size_t{1}));
        if (hat_b.size() != 1 || base_b.size() != 1) return;
        expect(eq(hat_b[0]->x + 15.0f, base_b[0]->x + 25.0f)) << "no attachment point: the middle";
        expect(eq(hat_b[0]->y, -(70.0f - 45.0f))) << "the base 700 above AccentBaseHeight 450";
    };

    "spaces between atoms by their classes, none in scripts for a binary operator"_test = [] {
        const auto formula = read("a+b=c");
        const auto placed = set(formula);
        const auto& a = box_of(formula, placed, "0");
        const auto& plus = box_of(formula, placed, "1");
        const auto& equals = box_of(formula, placed, "3");
        const auto& b = box_of(formula, placed, "2");
        expect(near(plus.x - (a.x + a.width), 400.0f / 18)) << "medium space, 4 mu";
        expect(near(equals.x - (b.x + b.width), 500.0f / 18)) << "thick space, 5 mu";
        const auto unary = read("-a");
        expect(eq(set(unary).nodes[2].x, 50.0f)) << "a leading minus is ordinary: no space";
        const auto script = read("x^{a+b}");
        const auto low = set(script);
        expect(eq(box_of(script, low, "0.sup.1").x - (box_of(script, low, "0.sup.0").x + box_of(script, low, "0.sup.0").width), 0.0f)) << "none in script style";
    };

    "a matrix: its cells in a grid, columns centred, the whole on the axis"_test = [] {
        const auto formula = read(R"(\begin{matrix} a & bb \\ cc & d \end{matrix})");
        const auto placed = set(formula);
        const auto& a = box_of(formula, placed, "0.cell.0.0");
        const auto& c = box_of(formula, placed, "0.cell.1.0");
        const auto& b = box_of(formula, placed, "0.cell.0.1");
        const auto& d = box_of(formula, placed, "0.cell.1.1");
        expect(eq(a.x + a.width / 2, c.x + c.width / 2) && eq(b.x + b.width / 2, d.x + d.width / 2));
        expect(eq(a.y, b.y) && c.y > a.y && eq(c.y, d.y));
        expect(eq((-placed.ascent + placed.descent) / 2, -25.0f)) << "centred on the axis";
    };

    "aligned: right then left columns, `&=` spaced as a relation, \\jot below each row, \\\\[length] more"_test = [] {
        const auto formula = read(R"(\begin{aligned} a &= b+c \\ dd+e &= f \\[10pt] g &= h \end{aligned})");
        const auto placed = set(formula);
        const auto& a = box_of(formula, placed, "0.cell.0.0");
        const auto& d = box_of(formula, placed, "0.cell.1.0");
        const auto& g = box_of(formula, placed, "0.cell.2.0");
        const auto& right_one = box_of(formula, placed, "0.cell.0.1");
        const auto& right_two = box_of(formula, placed, "0.cell.1.1");
        expect(near(a.x + a.width, d.x + d.width)) << "the right column's cells end together";
        expect(near(right_one.x, right_two.x) && near(right_one.x, d.x + d.width)) << "the left column's start together, no gap between a pair";
        expect(near(box_of(formula, placed, "0.cell.0.1.0").x - right_one.x, 500.0f / 18)) << "a thick space before `=`, as after {}";
        // Rows: the strut (84 above, 36 below at 100 px an em) and \jot (30) below; the length 10 pt (1 em) more.
        expect(near(d.y - a.y, 36 + 30 + 84.0f) && near(g.y - d.y, 36 + 30 + 100 + 84.0f));
        const auto alignat = read(R"(\begin{alignedat}{2} a &= b & c &= d \end{alignedat})");
        const auto at_placed = set(alignat);
        expect(near(box_of(alignat, at_placed, "0.cell.0.2").x, box_of(alignat, at_placed, "0.cell.0.1").x + box_of(alignat, at_placed, "0.cell.0.1").width))
            << "alignedat: no gap between pairs";
        const auto apart = read(R"(\begin{aligned} a &= b & c &= d \end{aligned})");
        const auto apart_placed = set(apart);
        expect(near(box_of(apart, apart_placed, "0.cell.0.2").x - (box_of(apart, apart_placed, "0.cell.0.1").x + box_of(apart, apart_placed, "0.cell.0.1").width), 100.0f))
            << "aligned: a \\quad between pairs";
    };

    "array: its columns' alignment, \\arraycolsep, rules between columns and rows"_test = [] {
        const auto formula = read(R"(\begin{array}{c|l} aa & b \\ \hline c & dd \end{array})");
        const auto& table = formula.find("0")->table;
        expect(table.align == "cl" && table.verticals[1] == math::Line::solid && table.horizontals[1] == math::Line::solid && table.horizontals[0] == math::Line::none);
        const auto placed = set(formula);
        const auto& aa = box_of(formula, placed, "0.cell.0.0");
        const auto& c = box_of(formula, placed, "0.cell.1.0");
        const auto& b = box_of(formula, placed, "0.cell.0.1");
        const auto& dd = box_of(formula, placed, "0.cell.1.1");
        expect(near(aa.x, 50.0f) && near(c.x + c.width / 2, aa.x + aa.width / 2)) << "half a gap outside, centred";
        expect(near(b.x, dd.x) && near(b.x, 50 + 100 + 100.0f)) << "left-aligned; the rule in the middle of the gap takes no room";
        expect(eq(placed.rules.size(), std::size_t{2}));
        if (placed.rules.size() == 2) {
            const auto& across = placed.rules[0];
            const auto& down = placed.rules[1];
            expect(near(across.width, placed.width) && near(across.height, 4.0f) && near(across.y, c.y - 84 - 4)) << "\\hline above the second row";
            expect(near(down.x, 198.0f) && near(down.height, placed.ascent + placed.descent) && near(down.width, 4.0f));
        }
        const auto dashed = read(R"(\begin{array}{c:c} a & b \\ \hdashline c & d \end{array})");
        const auto dashed_placed = set(dashed);
        expect(dashed_placed.rules.size() > 2) << "dashes";
        const auto doubled = read(R"(\begin{array}{c||c} a & b \\ \hline\hline c & d \end{array})");
        expect(doubled.find("0")->table.verticals[1] == math::Line::double_ && doubled.find("0")->table.horizontals[1] == math::Line::double_);
        expect(eq(set(doubled).rules.size(), std::size_t{4}));
    };

    "cases and rcases: left-aligned columns a \\quad apart in a brace; the matrices' fences and options"_test = [] {
        const auto formula = read(R"(\begin{cases} a & b \\ ccc & d \end{cases})");
        expect(formula.find("0")->kind == math::Kind::fenced && formula.find("0")->text == std::u32string{U'{', 0});
        const auto placed = set(formula);
        const auto& a = box_of(formula, placed, "0.body.cell.0.0");
        const auto& c = box_of(formula, placed, "0.body.cell.1.0");
        const auto& b = box_of(formula, placed, "0.body.cell.0.1");
        expect(near(a.x, c.x) && near(b.x - (c.x + c.width), 100.0f));
        expect(read(R"(\begin{rcases} a \end{rcases})").find("0")->text == std::u32string{0, U'}'});
        const auto right = read(R"(\begin{pmatrix*}[r] a & 1 \\ bb & 22 \end{pmatrix*})");
        const auto right_placed = set(right);
        const auto& one = box_of(right, right_placed, "0.body.cell.0.1");
        const auto& two = box_of(right, right_placed, "0.body.cell.1.1");
        expect(near(one.x + one.width, two.x + two.width)) << "[r]: right-aligned";
        const auto small = read(R"(\begin{smallmatrix} a & b \end{smallmatrix})");
        const auto small_placed = set(small);
        expect(!small_placed.glyphs.empty() && near(small_placed.glyphs.front().size, 70.0f)) << "smallmatrix: script style";
    };

    "numbered environments: a number a row, \\nonumber, \\tag; a tag outside them beside the formula"_test = [] {
        const auto formula = read(R"(\begin{align} a &= b \\ c &= d \nonumber \\ e &= f \tag{x} \end{align})");
        expect(formula.find("0.tag.0") != nullptr && formula.find("0.tag.0")->text == U"(1)");
        expect(formula.find("0.tag.1") == nullptr && formula.find("0.tag.2") != nullptr && formula.find("0.tag.2")->text == U"(x)");
        const auto placed = set(formula);
        const auto& tag = box_of(formula, placed, "0.tag.0");
        expect(near(tag.y, box_of(formula, placed, "0.cell.0.0").y) && tag.x > box_of(formula, placed, "0.cell.0.1").x) << "on its row, at the right";
        const auto twice = read(R"(\begin{gather} a \\ b \end{gather})");
        expect(twice.find("0.tag.1") != nullptr && twice.find("0.tag.1")->text == U"(2)");
        expect(read(R"(\begin{align*} a &= b \end{align*})").find("0.tag.0") == nullptr) << "starred: none";
        expect(read(R"(\begin{equation*} a \end{equation*})").find("0")->table.tagged == false);
        const auto starred_tag = read(R"(\begin{equation} a \tag*{A} \end{equation})");
        expect(starred_tag.find("0.tag.0") != nullptr && starred_tag.find("0.tag.0")->text == U"A");
        const auto outside = read(R"(x \tag{2})");
        expect(outside.find("")->kind == math::Kind::matrix && outside.find("tag.0")->text == U"(2)" && outside.find("cell.0.0") != nullptr);
        const auto outside_placed = set(outside);
        expect(near(box_of(outside, outside_placed, "cell.0.0").y, 0.0f)) << "on the formula's baseline";
    };

    "macros: \\def with arguments in groups, \\gdef, \\edef, \\newcommand with a default, \\let, \\expandafter"_test = [] {
        const auto squared = read(R"(\def\sq#1{#1^2} \sq{y})");
        expect(squared.find("0")->kind == math::Kind::scripts && squared.find("0.base")->text == U"𝑦" && squared.find("0.sup")->text == U"2");
        expect(eq(squared.find("0")->source_begin, 16u) && eq(squared.find("0")->source_end, 22u)) << "an expansion's nodes keep their call's bytes";
        expect(!math::parse(R"({\def\a{x}\a}\a)")) << "\\def holds to its group";
        expect(read(R"({\gdef\a{x}}\a)").find("1")->text == U"𝑥") << "\\gdef does not";
        expect(read(R"(\def\foo{a}\edef\fcopy{\foo}\def\foo{b}\fcopy)").find("0")->text == U"𝑎") << "\\edef keeps what it expanded to";
        const auto pair = read(R"(\newcommand{\pair}[2][0]{(#1,#2)}\pair{5}\pair[1]{6})");
        expect(eq(pair.find("")->children.size(), std::size_t{10}) && pair.find("1")->text == U"0" && pair.find("6")->text == U"1");
        expect(read(R"(\let\foo=\alpha \foo)").find("0")->text == U"𝛼");
        const auto after = read(R"(\def\b{{x}{y}}\expandafter\frac\b)");
        expect(after.find("0")->kind == math::Kind::fraction && after.find("0.num")->text == U"𝑥" && after.find("0.den")->text == U"𝑦");
        for (const auto latex : {R"(\renewcommand\nothing{x})", R"(\newcommand\alpha{x})", R"(\def\a{\a}\a)", R"(\def\a#2{x})"}) {
            const auto refused = math::parse(latex);
            expect(!refused && !refused.error().way.empty()) << latex;
        }
    };

    "nested without end: a macro that calls itself, groups, commands and text one inside another, are refused, not run out of stack"_test = [] {
        const auto times = [](std::string_view part, int count) {
            std::string out;
            for (int index = 0; index < count; ++index) out += part;
            return out;
        };
        const auto refused = [](const std::string& latex, std::string_view what) {
            const auto formula = mlibs::testing::on_a_thread([&] { return math::parse(latex); });
            expect(!formula && formula.error().what.contains(what) && !formula.error().way.empty()) << latex.substr(0, 40) << (formula ? " read" : ": " + formula.error().what);
        };
        refused(R"(\def\a{\a}\a)", "a macro that calls itself");
        refused(R"(\def\a{\b}\def\b{\a}x^\a)", "a macro that calls itself");
        refused(times("{", 20000), "one inside another");
        refused(times(R"(\sqrt )", 20000) + "x", "one inside another");
        refused(times(R"(\text{)", 20000), "one inside another");
        refused(times(R"(\left()", 20000), "one inside another");
        // As deep as the limit allows, read and laid out; directives before an argument are read past, however many.
        const auto deep = mlibs::testing::on_a_thread([&] { return math::parse(times("{", 99) + "x" + times("}", 99)); });
        expect(deep.has_value()) << (deep ? "" : deep.error().what);
        const auto roots = mlibs::testing::on_a_thread([&] { return math::parse(times(R"(\sqrt )", 99) + "x"); });
        expect(fatal(roots.has_value())) << (roots ? "" : roots.error().what);
        expect(eq(mlibs::testing::on_a_thread([&] { return set(*roots).glyphs.empty(); }), false));
        // Every kind that holds a formula, forty-nine of each (a level of the reader for the command, one for what it holds).
        const std::array<std::pair<std::string_view, std::string_view>, 9> holders{{{R"(\begin{matrix})", R"(\end{matrix})"}, {R"(\frac{)", "}{x}"}, {R"(\overset{x}{)", "}"}, {R"(\text{$)", "$}"}, {"x^{", "}"},
                                                                                   {R"(\left()", R"(\right))"}, {R"(\hat{)", "}"}, {R"(\underbrace{)", "}"}, {R"(\boxed{)", "}"}}};
        for (const auto& [open, close] : holders) {
            const auto held = mlibs::testing::on_a_thread([&] { return math::parse(times(open, 49) + "x" + times(close, 49)); });
            expect(fatal(held.has_value())) << open << (held ? "" : held.error().what);
            expect(!mlibs::testing::on_a_thread([&] { return set(*held).glyphs.empty(); })) << open;
        }
        expect(math::parse(R"(\frac)" + times(R"(\relax )", 20000) + "ab").has_value());
    };

    "math alphabets and text: \\mathbb, \\mathbf, the old switches; \\text's words, spaces, escapes, ligatures, math in it"_test = [] {
        expect(read(R"(\mathbb{R} \mathbf{x1})").find("0")->text == U"ℝ" && read(R"(\mathbf{x1})").find("0.0")->text == U"𝐱" &&
               read(R"(\mathbf{x1})").find("0.1")->text == U"𝟏");
        expect(read(R"({\rm ab})").find("0.0")->text == U"a" && read(R"({\rm ab})").find("0.0")->upright);
        const auto words = read(R"(\text{if a})");
        expect(words.find("0")->kind == math::Kind::row && words.find("0.0")->text == U"if" && words.find("0.1")->kind == math::Kind::space &&
               words.find("0.2")->text == U"a" && words.find("0.2")->upright);
        const auto mixed = read(R"(\text{\textbf{b} \& $x^2$ -- \'e})");
        bool math_inside = false, dash = false, accented = false, bold = false;
        for (const auto& node : mixed.nodes) {
            math_inside |= node.kind == math::Kind::scripts;
            dash |= node.text.contains(U'–');
            accented |= node.text.contains(U"e\u0301");
            bold |= node.text == U"𝐛";
        }
        expect(math_inside && dash && accented && bold);
        expect(read(R"(\verb!\x y!)").find("0")->text == U"\\𝚡 𝚢") << "\\verb: its bytes, monospace";
        expect(read(R"(\char"41)").find("0")->text == U"A");
    };

    "colours, sizes, styles and classes: on the glyphs, the lengths and the spaces"_test = [] {
        const auto coloured = set(read(R"(\color{red} x \textcolor{#00f}{y} z)"));
        expect(coloured.glyphs.size() == 3 && eq(coloured.glyphs[0].color, 0xff0000ffu) && eq(coloured.glyphs[1].color, 0x0000ffffu) &&
               eq(coloured.glyphs[2].color, 0xff0000ffu)) << "\\color to its group's end, \\textcolor inside it";
        expect(eq(set(read(R"(\color{red}x)")).glyphs[0].color, 0xff0000ffu) && eq(set(read("x")).glyphs[0].color, 0u));
        expect(near(set(read(R"(\large x)")).glyphs[0].size, 120.0f) && near(set(read(R"(\scriptstyle x)")).glyphs[0].size, 70.0f));
        const auto related = read(R"(a\mathrel{x}b)");
        const auto spaced = set(related);
        expect(near(box_of(related, spaced, "1").x - 50, 500.0f / 18)) << "\\mathrel: a thick space before";
        expect(!math::parse(R"(\color{nocolour} x)")) << "a colour CSS does not name";
    };

    "fractions without rules, \\over, \\genfrac; \\big; \\left … \\middle … \\right; \\not"_test = [] {
        const auto binomial = read(R"(\binom{a}{b})");
        const auto laid = set(binomial);
        expect(laid.rules.empty() && binomial.find("0")->text == std::u32string{U'(', U')'});
        expect(std::ranges::any_of(laid.glyphs, [](const auto& glyph) { return glyph.glyph == U'(' || glyph.glyph == paren_large || glyph.glyph == paren_huge; }));
        const auto infix = read(R"({a+1 \over b}+c)");
        expect(infix.find("0.0")->kind == math::Kind::fraction && infix.find("0.0.num")->children.size() == 3 && infix.find("0.0.den")->text == U"𝑏");
        const auto general = read(R"(\genfrac(]{0pt}{0}{a}{b})");
        expect(general.find("0")->style == math::Style::display && general.find("0")->thickness == 0.0f &&
               general.find("0")->text == std::u32string{U'(', U']'});
        const auto big = set(read(R"(\big()"));
        expect(big.glyphs.size() == 1 && eq(big.glyphs[0].glyph, paren_large)) << "\\big: grown to 1.2 em";
        const auto fenced = read(R"(\left( a \middle| b \right))");
        expect(fenced.find("0")->text == U"(|)" && fenced.find("0.body") != nullptr && fenced.find("0.part.1") != nullptr);
        expect(read(R"(\not=)").find("0")->text == U"\u2260" && read(R"(\not\prec)").find("0")->text == U"\u2280");
        expect(read(R"(\not\succeq)").find("0")->text == U"\u2AB0\u0338" && read(R"(\not\succeq)").find("0")->atom == math::AtomClass::rel)
            << "a slash over it where Unicode has no negated character";
    };

    "operators by name with limits; stacks: braces with labels, extensible arrows, \\overset"_test = [] {
        const auto argmax = read(R"(\operatorname*{arg\,max}_x)");
        const auto placed = set(argmax);
        expect(argmax.find("0.name") != nullptr && box_of(argmax, placed, "0.sub").y > box_of(argmax, placed, "0.name").y + 50) << "below it";
        const auto inline_limits = read(R"(\lim\nolimits_x)");
        const auto beside = set(inline_limits);
        expect(box_of(inline_limits, beside, "0.sub").x >= 150 - 1e-3f && !inline_limits.find("0")->limits) << "beside it";
        const auto brace = read(R"(\overbrace{ab}^{n})");
        const auto braced = set(brace);
        expect(brace.find("0")->kind == math::Kind::operator_ && brace.find("0.name")->kind == math::Kind::accent && brace.find("0.sup") != nullptr &&
               box_of(brace, braced, "0.sup").y < box_of(brace, braced, "0.name").y - 70)
            << "a brace is an operator over its body (unicode-math's \\mathop{…}\\limits), its label a limit above it";
        const auto arrow = read(R"(\xrightarrow{abc})");
        const auto stretched = set(arrow);
        expect(arrow.find("0")->atom == math::AtomClass::rel && stretched.width >= box_of(arrow, stretched, "0.over").width + 50 - 1e-3f);
        expect(read(R"(\overset{!}{=})").find("0")->atom == math::AtomClass::rel);
    };

    "enclosures, adjustments, rules, choices, links"_test = [] {
        expect(eq(set(read(R"(\boxed{x})")).rules.size(), std::size_t{4}));
        const auto boxed = set(read(R"(\colorbox{red}{x})"));
        expect(!boxed.rules.empty() && eq(boxed.rules[0].shape, 1u) && eq(boxed.rules[0].color, 0xff0000ffu)) << "a background, under the glyphs";
        const auto cancelled = set(read(R"(\cancel{x})"));
        expect(cancelled.rules.size() == 1 && eq(cancelled.rules[0].shape, 2u) && cancelled.rules[0].run < 0) << "a line up and right";
        const auto phantom = read(R"(\phantom{x}y)");
        const auto hidden = set(phantom);
        expect(hidden.glyphs.size() == 1 && near(hidden.glyphs[0].x, 50.0f)) << "its room, not its ink";
        expect(near(set(read(R"(\smash{x})")).ascent, 0.0f));
        const auto lapped = set(read(R"(\mathllap{x}y)"));
        expect(lapped.glyphs.size() == 2 && near(lapped.glyphs[0].x, -50.0f) && near(lapped.glyphs[1].x, 0.0f));
        const auto raised = set(read(R"(\raisebox{10pt}{x})"));
        expect(near(raised.glyphs[0].y, -100.0f));
        const auto rule = set(read(R"(\rule{1em}{0.5em})"));
        expect(rule.rules.size() == 1 && near(rule.rules[0].width, 100.0f) && near(rule.rules[0].height, 50.0f));
        const auto chosen = set(read(R"(\mathchoice{a}{b}{c}{d})"), math::Style::text);
        expect(chosen.glyphs.size() == 1 && eq(chosen.glyphs[0].glyph, std::uint32_t{U'𝑏'}));
        expect(read(R"(\href{https://example.org}{y})").find("0")->link == "https://example.org");
        const auto data = read(R"(\htmlData{k=v, l=w}{x})").find("0")->attributes;
        expect(data.size() == 2 && data[0].first == "data-k" && data[1].second == "w");
        const auto mirrored = set(read(R"(\reflectbox{ab})"));
        expect(mirrored.glyphs.size() == 2 && eq(mirrored.glyphs[0].mirrored, 1u) && near(mirrored.glyphs[0].x, 100.0f));
    };

    "CD diagrams, lines, \\Braket and \\set"_test = [] {
        const auto diagram = read(R"(\begin{CD} A @>a>> B \\ @VbVV @AAcA \\ C @= D \end{CD})");
        expect(fatal(diagram.find("0") != nullptr && diagram.find("0.cell.1.1") != nullptr));
        expect(diagram.find("0")->kind == math::Kind::matrix && eq(diagram.find("0")->columns, std::uint16_t{3}) &&
               eq(diagram.find("0")->children.size(), std::size_t{9}));
        expect(diagram.find("0.cell.0.1.0") != nullptr && diagram.find("0.cell.0.1.0")->kind == math::Kind::stack &&
               diagram.find("0.cell.1.1")->children.empty());
        const auto lines = read(R"(a \\ b)");
        expect(lines.find("")->kind == math::Kind::matrix && eq(lines.find("")->children.size(), std::size_t{2}));
        expect(near(box_of(lines, set(lines), "cell.0.0").y, 0.0f)) << "the first line on the formula's baseline";
        const auto braket = read(R"(\Braket{a|b})");
        expect(fatal(braket.find("0.0") != nullptr));
        expect(braket.find("0.0")->kind == math::Kind::fenced && braket.find("0.0")->text == U"⟨|⟩");
        bool mid = false;
        for (const auto& node : read(R"(\set{x|x>0})").nodes) mid |= node.text == U"∣";
        expect(mid) << "\\set's first bar a \\mid";
    };

    "an environment refused names its fault and the way out"_test = [] {
        for (const auto latex : {R"(\begin{array}{cx} a \end{array})", R"(\begin{array}{c} a & b \end{array})", R"(\begin{split} a & b & c \end{split})",
                                 R"(\begin{foo} a \end{foo})", R"(\begin{pmatrix} a \end{bmatrix})", R"(\begin{alignat}{} a \end{alignat})",
                                 R"(\begin{matrix} a \\[4] b \end{matrix})", R"(\begin{pmatrix} a)", R"(a \tag{1} \tag{2})"}) {
            const auto refused = math::parse(latex);
            expect(!refused && !refused.error().what.empty() && !refused.error().way.empty()) << latex;
        }
    };

    "a face without MATH, or without a glyph, is refused with the place and the way out"_test = [] {
        const FakeFace plain(false);
        const auto refused = math::layout(read("x"), plain, 1000);
        expect(!refused && refused.error().what.contains("MATH") && !refused.error().way.empty());
        const auto missing = math::layout(read(R"(\frac{1}{☃})"), FakeFace{}, 1000);
        expect(!missing && eq(missing.error().address, std::string("0.den")) && !missing.error().way.empty()) << (missing ? "" : missing.error().address);
    };
    "MathML Core written and read back: the same tree, the same bytes, every kind of node"_test = [] {
        for (const std::string_view latex : {
                 R"(x^2 + \frac{a+b}{\sqrt[3]{x}} - \binom{n}{k} \tbinom{n}{2} {a \atop b} \genfrac{[}{.}{1pt}{0}{x}{y})",
                 R"(\left( a \middle| b \right) \Bigl[ x \Bigr] \left. y \right\} \sum_{i=1}^n \int_0^1 \lim_{x \to 0} \operatorname*{arg\,max}_x f)",
                 R"(\hat{a} \widehat{abc} \vec{v} \underrightarrow{AB} \overline{z} \underline{w} \overbrace{a+b}^{2} \underbrace{c}_{1} \xrightarrow[u]{o} \xleftarrow{} \overset{!}{=} \stackrel{a}{\to})",
                 R"(\begin{pmatrix} 1 & 0 \\ 0 & 1 \end{pmatrix} \begin{array}{c|l} a & b \\ \hline c & d \end{array} \begin{cases} 1 & x > 0 \\ 0 & \text{else} \end{cases})",
                 R"(\begin{align} a &= b \tag{1} \\ c &= d \nonumber \end{align})",
                 R"(\textcolor{red}{x} \colorbox{#00c000}{y} \fcolorbox{red}{yellow}{z} \cancel{w} \boxed{v} \phantom{a} \vphantom{b} \smash[b]{c} \llap{d} \raisebox{2pt}{e} \reflectbox{f})",
                 R"(\rule{1em}{2pt} \rule[-1pt]{2em}{0.5pt} \, \; \quad \! \kern-1em \mathchoice{a}{b}{c}{d} \displaystyle x \scriptstyle y \large z \mathrel{\#} \href{https://example.org}{h} \htmlClass{c}{k} \htmlData{key=v}{q})",
                 R"(\mathbb{R} \mathcal{L} \mathrm{d}x \mathbf{v} \boldsymbol{\alpha} \text{a $b$ c} \verb|x^2| f'(x) x'' \dots \not= \colon \pmod{p} \bmod 2)",
                 R"(\begin{CD} A @>a>> B \\ @VbVV @AAcA \\ C @= D \end{CD} \Braket{ \phi | \psi } \set{x | x > 0})",
             }) {
            const auto formula = math::parse(latex);
            expect(fatal(formula.has_value())) << latex << (formula ? "" : ": " + formula.error().what);
            const std::string written = math::to_mathml(*formula);
            const auto again = math::from_mathml(written);
            expect(fatal(again.has_value())) << latex << (again ? "" : ": " + again.error().what + " at " + std::to_string(again.error().at));
            expect(eq(difference(*formula, *again), std::string())) << latex;
            expect(again->source == formula->source);
            expect(math::to_mathml(*again) == written) << latex;
        }
    };

    "MathML Core as written: x^2"_test = [] {
        expect(eq(math::to_mathml(read("x^2")),
                  std::string(R"(<math xmlns="http://www.w3.org/1998/Math/MathML" display="block"><semantics><mrow><msup><mi>𝑥</mi><mn>2</mn></msup></mrow><annotation encoding="application/x-tex">x^2</annotation></semantics></math>)")));
        expect(eq(math::to_mathml(read(R"(\frac{a}{b})"), {.block = false, .source = false}),
                  std::string(R"(<math xmlns="http://www.w3.org/1998/Math/MathML" display="inline"><mrow><mfrac><mi>𝑎</mi><mi>𝑏</mi></mfrac></mrow></math>)")));
    };

    "MathML from elsewhere: letters italic unless said, operators by their characters, fences, scripts before, tables"_test = [] {
        const auto sum = math::from_mathml(R"(<math xmlns="http://www.w3.org/1998/Math/MathML"><mrow><mi>x</mi><mo>+</mo><mn>12</mn><mo>&#x2062;</mo><mi mathvariant="normal">d</mi><mi>sin</mi></mrow></math>)");
        expect(fatal(sum.has_value())) << (sum ? "" : sum.error().what);
        expect(eq(sum->nodes.size(), std::size_t{6})) << "the invisible times dropped";
        expect(sum->find("0")->text == U"𝑥" && sum->find("1")->atom == math::AtomClass::bin && sum->find("2")->text == U"12");
        expect(sum->find("3")->text == U"d" && sum->find("3")->upright && sum->find("4")->text == U"sin" && sum->find("4")->upright);
        const auto big = math::from_mathml(R"(<math><munderover><mo>∑</mo><mrow><mi>i</mi><mo>=</mo><mn>1</mn></mrow><mi>n</mi></munderover><msup><mi>x</mi><mi>i</mi></msup></math>)");
        expect(fatal(big.has_value())) << (big ? "" : big.error().what);
        const math::Node* operator_node = big->find("0");
        expect(fatal(operator_node != nullptr));
        expect(operator_node->kind == math::Kind::operator_ && operator_node->limits && operator_node->grows && operator_node->text == U"∑");
        expect(big->find("0.sub.2") != nullptr && big->find("0.sup") != nullptr && big->find("1.sup") != nullptr);
        const auto fenced = math::from_mathml(R"(<math><mfenced open="[" close="]"><mi>a</mi><mi>b</mi></mfenced></math>)");
        expect(fatal(fenced.has_value())) << (fenced ? "" : fenced.error().what);
        expect(fenced->nodes[fenced->root].kind == math::Kind::fenced && fenced->nodes[fenced->root].text == U"[,]");
        const auto before = math::from_mathml(R"(<math><mmultiscripts><mi>C</mi><mprescripts/><mn>6</mn><mn>14</mn></mmultiscripts></math>)");
        expect(fatal(before.has_value())) << (before ? "" : before.error().what);
        expect(before->find("0.sub") != nullptr && before->find("0.sup") != nullptr && before->find("1.base") != nullptr) << "{}_6^{14}C";
        const auto table = math::from_mathml(R"(<math><mtable><mtr><mtd><mn>1</mn></mtd><mtd><mn>0</mn></mtd></mtr><mtr><mtd><mn>0</mn></mtd></mtr></mtable></math>)");
        expect(fatal(table.has_value())) << (table ? "" : table.error().what);
        expect(table->nodes[table->root].columns == 2 && table->find("cell.1.1") != nullptr) << "a short row filled";
        const auto accent = math::from_mathml(R"(<math><mover accent="true"><mi>x</mi><mo>^</mo></mover><munder accentunder="true"><mi>y</mi><mo>~</mo></munder></math>)");
        expect(fatal(accent.has_value())) << (accent ? "" : accent.error().what);
        expect(accent->find("0")->kind == math::Kind::accent && accent->find("0")->text == U"\u0302" && accent->find("1")->text == U"\u0330" &&
               accent->find("1")->notation == 1) << "MathML's spacing accents as the combining marks the layout stretches";
        const auto annotated = math::from_mathml(R"(<math><semantics><mi>y</mi><annotation encoding="application/x-tex">y</annotation></semantics></math>)");
        expect(fatal(annotated.has_value()));
        expect(eq(annotated->source, std::string("y")));
        // Each sets where a renderer would put it.
        for (const auto& formula : {*sum, *big, *fenced, *before, *table, *accent})
            expect(math::layout(formula, FakeFace{}, 1000).has_value());
    };

    "MathML refused: the byte and the way out"_test = [] {
        const auto not_xml = math::from_mathml("<math><mi>x</math>");
        expect(!not_xml && not_xml.error().what.contains("not XML") && !not_xml.error().way.empty());
        const auto not_math = math::from_mathml("<svg/>");
        expect(!not_math && not_math.error().what.contains("<svg>"));
        const auto unknown = math::from_mathml("<math><mi>x</mi><mfoo/></math>");
        expect(!unknown && unknown.error().at == 16 && !unknown.error().way.empty()) << (unknown ? 0 : unknown.error().at);
        const auto fraction = math::from_mathml("<math><mfrac><mi>x</mi></mfrac></math>");
        expect(!fraction && fraction.error().what.contains("mfrac") && fraction.error().way.contains("two"));
        const auto value = math::from_mathml(R"(<math><mi data-math-class="sideways">x</mi></math>)");
        expect(!value && value.error().what.contains("data-math-class"));
    };
}};
