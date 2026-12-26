// A formula laid out by the TeXbook's appendix G, its parameters the face's OpenType MATH constants (as MathML
// Core reads them): a box a node, built from its children's, then moved where it goes. Every length is a float in
// pixels, computed in one order with + − × ÷ only: the same formula and face give the same bytes.
module mlibs.text.math;

import std;

namespace mlibs::text::math {

namespace {

struct Box {
    float width = 0, ascent = 0, descent = 0;
    float italic = 0;                    // the italic correction of its last glyph, not in `width`
    std::optional<float> attachment;     // where an accent over it is centred (a single glyph's, from the table)
    bool  character = false;             // a single glyph: scripts' baseline drops are 0 (TeX's rule 18a)
    std::vector<GlyphItem> glyphs;
    std::vector<RuleItem>  rules;
    std::vector<NodeBox>   nodes;

    void move(float across, float down) {
        for (auto& glyph : glyphs) glyph.x += across, glyph.y += down;
        for (auto& rule : rules) rule.x += across, rule.y += down;
        for (auto& node : nodes) node.x += across, node.y += down;
    }
    // `other` with its origin at (across, down) from this one's.
    void take(Box other, float across, float down) {
        other.move(across, down);
        glyphs.insert(glyphs.end(), other.glyphs.begin(), other.glyphs.end());
        rules.insert(rules.end(), other.rules.begin(), other.rules.end());
        nodes.insert(nodes.end(), other.nodes.begin(), other.nodes.end());
    }
};

struct Mode {
    Style style = Style::display;
    bool  cramped = false;
    float magnify = 1;  // a size's (\large): every length times this
};
// The mode in another style, cramped or not, its size kept.
Mode in_style(Mode mode, Style style, bool cramped) { return {style, cramped, mode.magnify}; }
Mode superscript_of(Mode mode) { return in_style(mode, mode.style <= Style::text ? Style::script : Style::script_script, mode.cramped); }
Mode subscript_of(Mode mode) { return in_style(mode, superscript_of(mode).style, true); }
Mode numerator_of(Mode mode) {
    return in_style(mode, mode.style == Style::display ? Style::text : mode.style == Style::text ? Style::script : Style::script_script, mode.cramped);
}
Mode denominator_of(Mode mode) { return in_style(mode, numerator_of(mode).style, true); }

// The space between two atoms, in mu (TeXbook ch. 18): 0, thin 3, medium 4, thick 5; negative: only in display and
// text styles.
constexpr std::array<std::array<int, 8>, 8> spacing{{
    // ord  op  bin  rel  open close punct inner
    {{0, 3, -4, -5, 0, 0, 0, -3}},      // ord
    {{3, 3, 0, -5, 0, 0, 0, -3}},       // op
    {{-4, -4, 0, 0, -4, 0, 0, -4}},     // bin
    {{-5, -5, 0, 0, -5, 0, 0, -5}},     // rel
    {{0, 0, 0, 0, 0, 0, 0, 0}},         // open
    {{0, 3, -4, -5, 0, 0, 0, -3}},      // close
    {{-3, -3, 0, -3, -3, -3, -3, -3}},  // punct
    {{-3, 3, -4, -5, -3, 0, -3, -3}},   // inner
}};

class Setter {
public:
    Setter(const Formula& formula, const ShaperFace& face, const ShaperMath& math, std::uint32_t units_per_em, float size)
        : formula_(formula), face_(face), math_(math), per_unit_(size / static_cast<float>(units_per_em)), size_(size) {}

    // `before`: the class of an atom the node is set after (a row of aligned's left column: ordinary).
    std::expected<Box, LayoutError> node(std::uint32_t index, Mode mode, std::optional<AtomClass> before = std::nullopt) {
        const Node& one = formula_.nodes[index];
        std::expected<Box, LayoutError> made = std::unexpected(LayoutError{});
        switch (one.kind) {
            case Kind::row: made = row(one, mode, before); break;
            case Kind::atom: made = atom(one, mode); break;
            case Kind::fraction: made = fraction(one, mode); break;
            case Kind::scripts: made = scripts(one, mode); break;
            case Kind::radical: made = radical(one, mode); break;
            case Kind::fenced: made = fenced(one, mode); break;
            case Kind::operator_: made = operator_(one, mode); break;
            case Kind::accent: made = accent(one, mode); break;
            case Kind::matrix: made = matrix(one, mode); break;
            case Kind::group: made = group(one, mode); break;
            case Kind::enclose: made = enclose(one, mode); break;
            case Kind::adjust: made = adjust(one, mode); break;
            case Kind::stack: made = stack(one, mode); break;
            case Kind::choice: {
                const std::size_t pick = std::min<std::size_t>(static_cast<std::size_t>(mode.style), one.children.size() - 1);
                made = node(one.children[pick], mode);
                break;
            }
            case Kind::rule: {
                Box rule;
                const float size = em(mode);
                rule.width = std::max(0.0f, one.space * size);
                rule.ascent = (one.raise + one.height) * size;
                rule.descent = -one.raise * size;
                if (rule.width > 0 && one.height > 0) rule.rules.push_back({one.id, 0, -rule.ascent, rule.width, one.height * size});
                rule.ascent = std::max(rule.ascent, 0.0f), rule.descent = std::max(rule.descent, 0.0f);
                made = std::move(rule);
                break;
            }
            case Kind::space: {
                Box space;
                space.width = one.space * em(mode);
                if (one.in_text)  // a word space: the face's own
                    if (const std::uint32_t blank = face_.glyph(U' '); blank != 0) space.width = units(face_.box(blank).advance, mode);
                made = space;
                break;
            }
        }
        if (made) made->nodes.push_back({one.id, 0, 0, made->width + made->italic, made->ascent, made->descent});
        return made;
    }

private:
    // A style's size: the text's, or the table's percentage of it for scripts.
    [[nodiscard]] float scale(Mode mode) const {
        if (mode.style == Style::script) return mode.magnify * static_cast<float>(constant(MathConstant::script_percent_scale_down)) / 100.0f;
        if (mode.style == Style::script_script) return mode.magnify * static_cast<float>(constant(MathConstant::script_script_percent_scale_down)) / 100.0f;
        return mode.magnify;
    }
    [[nodiscard]] float em(Mode mode) const { return size_ * scale(mode); }
    // TeX's \nulldelimiterspace (1.2 pt of a 10 pt em): a length of the text's size, not the style's.
    [[nodiscard]] float null_delimiter(Mode mode) const { return 0.12f * size_ * mode.magnify; }
    [[nodiscard]] std::int32_t constant(MathConstant which) const { return math_.constant(which); }
    // A constant in pixels at the mode's size.
    [[nodiscard]] float length(MathConstant which, Mode mode) const { return static_cast<float>(constant(which)) * per_unit_ * scale(mode); }
    [[nodiscard]] float units(std::int32_t value, Mode mode) const { return static_cast<float>(value) * per_unit_ * scale(mode); }

    [[nodiscard]] Box glyph_box(std::uint32_t glyph, NodeId node, Mode mode) const {
        const GlyphBox ink = face_.box(glyph);
        Box out;
        out.width = units(ink.advance, mode);
        out.ascent = units(ink.top, mode);
        out.descent = -units(ink.bottom, mode);
        out.italic = units(math_.italic_correction(glyph), mode);
        if (const auto attachment = math_.top_accent_attachment(glyph)) out.attachment = units(*attachment, mode);
        out.character = true;
        out.glyphs.push_back({node, glyph, 0, 0, em(mode)});
        return out;
    }

    // A character's glyph, its script-style form in scripts (the face's optical sizes).
    std::expected<std::uint32_t, LayoutError> glyph_of(char32_t code, const Node& node, std::uint8_t level = 0) const {
        std::uint32_t glyph = level == 0 ? face_.glyph(code) : face_.script_glyph(code, level);
        // A math alphabet's letter the face lacks (Latin Modern Math has no script lower case): the math italic one.
        if (glyph == 0 && code >= U'\U0001D400' && code <= U'\U0001D6A3') {
            const char32_t offset = (code - U'\U0001D400') % 52;
            const char32_t plain = offset < 26 ? U'\U0001D434' + offset : offset == 26 + 7 ? U'ℎ' : U'\U0001D44E' + (offset - 26);
            glyph = level == 0 ? face_.glyph(plain) : face_.script_glyph(plain, level);
        }
        if (glyph == 0)
            return std::unexpected(LayoutError{std::format("the face has no glyph for U+{:04X}", static_cast<std::uint32_t>(code)),
                                               "set the formula in a math face that has it (Latin Modern Math: mlibs.text.fonts.math)", node.address});
        return glyph;
    }

    // Boxes side by side on one baseline.
    static void append(Box& into, Box next, float gap) {
        const float at = into.width + into.italic + gap;
        into.ascent = std::max(into.ascent, next.ascent);
        into.descent = std::max(into.descent, next.descent);
        into.width = at + next.width;
        into.italic = next.italic;
        into.attachment.reset();
        into.character = false;
        into.take(std::move(next), at, 0);
    }

    // A combining mark: drawn over the glyph before it (U+0338's slash through it, the others above it), no advance.
    static bool combining(char32_t code) { return (code >= 0x300 && code <= 0x36f) || (code >= 0x20d0 && code <= 0x20ff); }

    std::expected<Box, LayoutError> atom(const Node& one, Mode mode) {
        if (one.height > 0 && one.text.size() == 1) {
            // \big( and its kin, as amsmath sets them: \left( \vcenter to h{} \right. with h its multiple of 1.2 times
            // a parenthesis' height and depth — the delimiter grown by \left's rule, the box at least h on the axis.
            auto paren = glyph_of(U'(', one);
            if (!paren) return std::unexpected(paren.error());
            const Box measure = glyph_box(*paren, one.id, mode);
            const float tall = one.height * 1.2f * (measure.ascent + measure.descent);
            const float axis = length(MathConstant::axis_height, mode);
            Box out;
            if (one.text[0] != 0) {
                auto grown_delimiter = on_axis(one.text[0], std::max(tall * 0.901f, tall - 0.5f * em(mode)), one, mode);
                if (!grown_delimiter) return grown_delimiter;
                out = std::move(*grown_delimiter);
            }
            out.ascent = std::max(out.ascent, tall / 2 + axis);
            out.descent = std::max(out.descent, tall / 2 - axis);
            out.character = false;
            return out;
        }
        Box out;
        bool first = true;
        // Script-style forms (ssty) in scripts, not for text (\text's words are the text font's).
        const std::uint8_t level = one.in_text ? 0 : mode.style == Style::script ? 1 : mode.style == Style::script_script ? 2 : 0;
        // Where the last glyph was: a mark goes over it.
        float last_x = 0, last_width = 0, last_ascent = 0;
        std::optional<float> last_attachment;
        for (const char32_t code : one.text) {
            auto glyph = glyph_of(code, one, combining(code) ? 0 : level);
            if (!glyph) return std::unexpected(glyph.error());
            Box piece = glyph_box(*glyph, one.id, mode);
            if (combining(code) && !first) {
                const float mark_point = piece.attachment.value_or(piece.width / 2);
                const float base_point = last_attachment.value_or(last_width / 2);
                const bool overlay = code == U'\u0338' || code == U'\u20D2';
                const float raise = overlay ? 0 : std::max(0.0f, last_ascent - length(MathConstant::accent_base_height, mode));
                out.ascent = std::max(out.ascent, piece.ascent + raise);
                out.descent = std::max(out.descent, piece.descent);
                // A mark's own advance is 0 or its ink's; it is placed by its attachment, not after the base.
                const float mark_x = overlay ? last_x + (last_width - piece.width) / 2 : last_x + base_point - mark_point;
                for (auto& item : piece.glyphs) item.x += mark_x, item.y -= raise;
                out.glyphs.insert(out.glyphs.end(), piece.glyphs.begin(), piece.glyphs.end());
                continue;
            }
            last_width = piece.width, last_ascent = piece.ascent, last_attachment = piece.attachment;
            if (first) {
                last_x = 0;
                out = std::move(piece);
            } else {
                last_x = out.width + out.italic;
                append(out, std::move(piece), 0);
            }
            first = false;
        }
        out.character = one.text.size() == 1;
        if (one.in_text) out.italic = 0;  // text has no italic correction after it (TeX adds it in math only)
        return out;
    }

    // A child's class for spacing: its own, its base's for scripts, inner for fractions and fences.
    [[nodiscard]] AtomClass class_of(std::uint32_t index) const {
        const Node& one = formula_.nodes[index];
        switch (one.kind) {
            case Kind::atom: case Kind::operator_: case Kind::stack: return one.atom;
            case Kind::scripts: return class_of(one.children[0]);
            case Kind::fenced: return AtomClass::inner;  // \left … \right; a fraction is ordinary (LaTeX's \frac is a group)
            case Kind::group: {
                // A class given (\mathrel{…}), else its body's where that is one item (\color{red}{=} stays a relation).
                if (one.classed) return one.atom;
                const Node& body = formula_.nodes[one.children[0]];
                if (body.kind == Kind::row) return body.children.size() == 1 ? class_of(body.children[0]) : AtomClass::ord;
                return class_of(one.children[0]);
            }
            case Kind::adjust: return class_of(one.children[0]);
            default: return AtomClass::ord;
        }
    }

    std::expected<Box, LayoutError> row(const Node& one, Mode mode, std::optional<AtomClass> lead = std::nullopt) {
        Box out;
        // The classes, a binary operator where it cannot be one made ordinary (TeX's rules 5 and 6).
        std::vector<std::optional<AtomClass>> classes;
        for (const auto child : one.children)
            classes.push_back(formula_.nodes[child].kind == Kind::space ? std::nullopt : std::optional<AtomClass>(class_of(child)));
        std::optional<AtomClass> before = lead;
        for (std::size_t at = 0; at < classes.size(); ++at) {
            if (!classes[at]) continue;
            if (*classes[at] == AtomClass::bin &&
                (!before || *before == AtomClass::bin || *before == AtomClass::op || *before == AtomClass::rel || *before == AtomClass::open || *before == AtomClass::punct))
                classes[at] = AtomClass::ord;
            before = classes[at];
        }
        for (std::size_t at = 0; at + 1 < classes.size(); ++at)
            if (classes[at] == AtomClass::bin) {
                std::size_t next = at + 1;
                while (next < classes.size() && !classes[next]) ++next;
                if (next == classes.size() || classes[next] == AtomClass::rel || classes[next] == AtomClass::close || classes[next] == AtomClass::punct)
                    classes[at] = AtomClass::ord;
            }
        if (!classes.empty() && classes.back() == AtomClass::bin) classes.back() = AtomClass::ord;
        std::optional<AtomClass> previous = lead;
        bool first = true;
        float lead_gap = 0;  // the space after `lead`, before the first item
        for (std::size_t at = 0; at < one.children.size(); ++at) {
            auto child = node(one.children[at], mode);
            if (!child) return child;
            float gap = 0;
            if (previous && classes[at]) {
                const int mu = spacing[static_cast<std::size_t>(*previous)][static_cast<std::size_t>(*classes[at])];
                if (mu > 0 || (mu < 0 && mode.style <= Style::text)) gap = static_cast<float>(mu < 0 ? -mu : mu) * em(mode) / 18.0f;
            }
            if (classes[at]) previous = classes[at];
            if (first) {
                out = std::move(*child), first = false;
                lead_gap = gap;
            } else {
                append(out, std::move(*child), gap);
            }
        }
        if (lead_gap != 0) {
            out.move(lead_gap, 0);
            out.width += lead_gap;
        }
        // A list packed into a box: its height and depth from 0 up (a row of `=` alone has no depth below 0).
        if (one.children.size() != 1) out.ascent = std::max(out.ascent, 0.0f), out.descent = std::max(out.descent, 0.0f);
        if (one.children.size() != 1) out.character = false;
        return out;
    }

    // A fraction (TeX's rule 15): with its rule, the numerator and denominator kept their gaps from it; without one
    // (\binom, \atop), from each other by the stack's constants. Delimiters around it (\binom's parentheses) grow to
    // TeX's \delim1 (2.39 em) in display style, \delim2 (1.01 em) else.
    std::expected<Box, LayoutError> fraction(const Node& one, Mode mode) {
        if (one.style) mode.style = *one.style;
        auto top = node(one.children[0], numerator_of(mode));
        if (!top) return top;
        auto bottom = node(one.children[1], denominator_of(mode));
        if (!bottom) return bottom;
        const bool display = mode.style == Style::display;
        const float axis = length(MathConstant::axis_height, mode);
        const float rule = one.thickness ? *one.thickness * em(mode) : length(MathConstant::fraction_rule_thickness, mode);
        float up = 0, down = 0;
        if (rule > 0) {
            up = length(display ? MathConstant::fraction_numerator_display_style_shift_up : MathConstant::fraction_numerator_shift_up, mode);
            down = length(display ? MathConstant::fraction_denominator_display_style_shift_down : MathConstant::fraction_denominator_shift_down, mode);
            const float above_gap = length(display ? MathConstant::fraction_num_display_style_gap_min : MathConstant::fraction_numerator_gap_min, mode);
            const float below_gap = length(display ? MathConstant::fraction_denom_display_style_gap_min : MathConstant::fraction_denominator_gap_min, mode);
            up = std::max(up, axis + rule / 2 + above_gap + top->descent);
            down = std::max(down, below_gap + bottom->ascent - axis + rule / 2);
        } else {
            // XeTeX's \atop: TeX's num1 and denom1 in display style, num3 and denom2 otherwise, mapped to the face's
            // fraction shifts but for num3 (StackTopShiftUp); then StackGapMin's clearance, half each way.
            up = length(display ? MathConstant::fraction_numerator_display_style_shift_up : MathConstant::stack_top_shift_up, mode);
            down = length(display ? MathConstant::fraction_denominator_display_style_shift_down : MathConstant::fraction_denominator_shift_down, mode);
            const float least = length(display ? MathConstant::stack_display_style_gap_min : MathConstant::stack_gap_min, mode);
            const float gap = (up - top->descent) - (bottom->ascent - down);
            if (gap < least) up += (least - gap) / 2, down += (least - gap) / 2;
        }
        const bool fenced_by = one.text.size() == 2 && (one.text[0] != 0 || one.text[1] != 0);
        const float padding = fenced_by ? 0 : null_delimiter(mode);  // TeX's null delimiters each side
        const float inner = std::max(top->width + top->italic, bottom->width + bottom->italic);
        Box out;
        out.width = inner + 2 * padding;
        out.ascent = up + top->ascent;
        out.descent = down + bottom->descent;
        const float top_width = top->width + top->italic, bottom_width = bottom->width + bottom->italic;
        out.take(std::move(*top), padding + (inner - top_width) / 2, -up);
        out.take(std::move(*bottom), padding + (inner - bottom_width) / 2, down);
        if (rule > 0) out.rules.push_back({one.id, padding, -(axis + rule / 2), inner, rule});
        if (!fenced_by) return out;
        // amsmath's \genfrac (\binom): each delimiter \left of a \vcenter 2.39 (display), 1 (text), 1.45 (script) or
        // 1.35 (scriptscript) quads tall, the box at least that; TeX's own \choose and \atopwithdelims: the delimiter
        // as the face's base size (unicode-math sets XeTeX's \delim1 and \delim2 to 0).
        float tall = 0, least = length(MathConstant::delimited_sub_formula_min_height, mode);
        if (one.grows) {
            constexpr std::array<float, 4> quads{2.39f, 1.0f, 1.45f, 1.35f};
            least = tall = quads[static_cast<std::size_t>(mode.style)] * em(mode);
        }
        Box whole;
        bool first = true;
        const auto delimiter = [&](char32_t code) -> std::expected<Box, LayoutError> {
            auto made = on_axis(code, least, one, mode);
            if (!made) return made;
            made->ascent = std::max(made->ascent, tall / 2 + axis);
            made->descent = std::max(made->descent, tall / 2 - axis);
            return made;
        };
        if (one.text[0] != 0) {
            auto open = delimiter(one.text[0]);
            if (!open) return open;
            whole = std::move(*open), first = false;
        }
        if (first) whole = std::move(out);
        else append(whole, std::move(out), 0);
        if (one.text[1] != 0) {
            auto close = delimiter(one.text[1]);
            if (!close) return close;
            append(whole, std::move(*close), 0);
        }
        whole.character = false;
        return whole;
    }

    std::expected<Box, LayoutError> scripts(const Node& one, Mode mode) {
        auto base = node(one.children[0], mode);
        if (!base) return base;
        std::optional<Box> below, above;
        if (one.children[1] != no_node) {
            auto made = node(one.children[1], subscript_of(mode));
            if (!made) return made;
            below = std::move(*made);
        }
        if (one.children[2] != no_node) {
            auto made = node(one.children[2], superscript_of(mode));
            if (!made) return made;
            above = std::move(*made);
        }
        return attach(std::move(*base), std::move(below), std::move(above), mode);
    }

    // The cut-in kern between a glyph and its script (OpenType MATH's MathKernInfo, as XeTeX places scripts): the
    // base's kern at its corner plus the script glyph's (a single character's) at the facing one, at a height in the
    // base's units. A superscript's is the smaller of two: at the base's top and at -(the script's depth + its
    // shift), XeTeX's get_ot_math_kern. A subscript's is at the script's top over the baseline: what XeTeX 0.999995
    // gives, measured in STIX Two Math (V_k 0.202 em, σ_k 0.057 em: the kern at the script's top, where the other
    // height of its source, the base's bottom, would give -0.222 em and -0.095 em).
    float cut_in(std::uint32_t base_glyph, const std::optional<Box>& script, bool superscript, float shift, Mode mode) const {
        const std::uint32_t script_glyph = script && script->character && script->glyphs.size() == 1 ? script->glyphs[0].glyph : 0;
        const Mode script_mode = superscript ? superscript_of(mode) : subscript_of(mode);
        const float unit = units(1, mode);
        const GlyphBox script_ink = script_glyph != 0 ? face_.box(script_glyph) : GlyphBox{};
        const MathCorner corner = superscript ? MathCorner::top_right : MathCorner::bottom_right,
                         facing = superscript ? MathCorner::bottom_left : MathCorner::top_left;
        const auto at = [&](float height) {
            const auto units_high = static_cast<std::int32_t>(height);
            return math_.kern(base_glyph, corner, units_high) + (script_glyph != 0 ? math_.kern(script_glyph, facing, units_high) : 0);
        };
        if (!superscript) return units(at(((script_glyph != 0 ? units(script_ink.top, script_mode) : 0.0f) - shift) / unit), mode);
        const float script_depth = script_glyph != 0 ? -units(script_ink.bottom, script_mode) : 0.0f;
        return units(std::min(at(static_cast<float>(face_.box(base_glyph).top)), at(-(script_depth + shift) / unit)), mode);
    }

    // Scripts on a base (TeXbook rule 18 with OpenType's parameters, at the base's size as MathML Core reads them).
    // `slant`: a large operator's italic correction, inside its advance: its subscript moves left by it, its
    // superscript stays at the advance; a letter's is outside it: its superscript moves right by it. A glyph's
    // scripts move by its cut-in kerns; an operator's (`kerned` false) do not, its glyph boxed as XeTeX's is.
    Box attach(Box base, std::optional<Box> below, std::optional<Box> above, Mode mode, float slant = 0, bool kerned = true) {
        // The drops at the scripts' size, as TeX reads sub_drop and sup_drop from the script's font (XeTeX too).
        const float sub_drop = base.character ? 0 : base.descent + length(MathConstant::subscript_baseline_drop_min, subscript_of(mode));
        const float sup_drop = base.character ? 0 : base.ascent - length(MathConstant::superscript_baseline_drop_max, superscript_of(mode));
        float down = 0, up = 0;
        if (below) {
            down = std::max({length(MathConstant::subscript_shift_down, mode), sub_drop,
                             below->ascent - length(MathConstant::subscript_top_max, mode)});
        }
        if (above) {
            const float shift = length(mode.cramped ? MathConstant::superscript_shift_up_cramped : MathConstant::superscript_shift_up, mode);
            up = std::max({shift, sup_drop, above->descent + length(MathConstant::superscript_bottom_min, mode)});
        }
        if (below && above) {
            const float gap = (up - above->descent) - (below->ascent - down);
            const float least = length(MathConstant::sub_superscript_gap_min, mode);
            if (gap < least) {
                down += least - gap;
                const float most = length(MathConstant::superscript_bottom_max_with_subscript, mode) - (up - above->descent);
                if (most > 0) up += most, down -= most;
            }
        }
        // TeX's \scriptspace after each script, 0.5 pt of a 10 pt em at the text's size (LaTeX's; XeTeX adds it, not the
        // face's SpaceAfterScript).
        const float after = 0.05f * size_ * mode.magnify;
        float sub_kern = 0, sup_kern = 0;
        if (kerned && base.character && base.glyphs.size() == 1) {
            if (below) sub_kern = cut_in(base.glyphs[0].glyph, below, false, down, mode);
            if (above) sup_kern = cut_in(base.glyphs[0].glyph, above, true, up, mode);
        }
        Box out = std::move(base);
        const float origin = out.width;
        float right = out.width + out.italic;
        out.ascent = above ? std::max(out.ascent, up + above->ascent) : out.ascent;
        out.descent = below ? std::max(out.descent, down + below->descent) : out.descent;
        if (above) {
            const float x = origin + out.italic + sup_kern;
            right = std::max(right, x + above->width + above->italic);
            out.take(std::move(*above), x, -up);
        }
        if (below) {
            const float x = origin - slant + sub_kern;
            right = std::max(right, x + below->width + below->italic);
            out.take(std::move(*below), x, down);
        }
        out.width = right + after;
        out.italic = 0;
        out.attachment.reset();
        out.character = false;
        return out;
    }

    // A glyph grown along a direction to at least `target` (pixels): the first variant that reaches it, else its
    // assembly, else its largest variant (OpenType MATH, MathML Core's stretching).
    std::expected<Box, LayoutError> grown(std::uint32_t glyph, float target, bool vertical, NodeId node, Mode mode) {
        const auto variants = math_.variants(glyph, vertical);
        for (const auto& variant : variants)
            if (units(variant.advance, mode) >= target) return glyph_box(variant.glyph, node, mode);
        if (const auto assembly = math_.assembly(glyph, vertical); assembly && !assembly->parts.empty()) return assemble(*assembly, target, vertical, node, mode);
        return glyph_box(variants.empty() ? glyph : variants.back().glyph, node, mode);
    }

    Box assemble(const GlyphAssembly& assembly, float target, bool vertical, NodeId node, Mode mode) {
        // XeTeX's (build_opentype_assembly): each joint overlaps as far as its connectors allow (the shorter of the
        // two), and may give back down to the face's MinConnectorOverlap (or less, where the connectors are
        // shorter); the extenders repeat until that loosest form reaches the target, then the joints give back in
        // proportion to what each can, until it does.
        const std::int32_t least = math_.min_connector_overlap();
        const auto sequence = [&](std::size_t times) {
            std::vector<GlyphPart> parts;
            for (const auto& part : assembly.parts)
                for (std::size_t copy = 0; copy < (part.extender ? times : 1); ++copy) parts.push_back(part);
            return parts;
        };
        // Each joint's overlap at its most and at its least (the first part's is none), in font units.
        const auto joints = [&](const std::vector<GlyphPart>& parts) {
            std::vector<std::pair<std::int32_t, std::int32_t>> out(parts.size(), {0, 0});
            for (std::size_t at = 1; at < parts.size(); ++at) {
                const std::int32_t most = std::min(parts[at].start_connector, parts[at - 1].end_connector);
                out[at] = {most, std::min(most, least)};
            }
            return out;
        };
        const auto loosest = [&](const std::vector<GlyphPart>& parts) {
            const auto overlaps = joints(parts);
            float sum = 0;
            for (std::size_t at = 0; at < parts.size(); ++at) sum += units(parts[at].full_advance - overlaps[at].second, mode);
            return sum;
        };
        const bool repeats = std::ranges::any_of(assembly.parts, &GlyphPart::extender);
        std::size_t times = 0;
        auto parts = sequence(times);
        while (repeats && loosest(parts) < target && times < 64) parts = sequence(++times);
        const auto overlaps = joints(parts);
        float natural = 0, give = 0;
        for (std::size_t at = 0; at < parts.size(); ++at) {
            natural += units(parts[at].full_advance - overlaps[at].first, mode);
            give += units(overlaps[at].first - overlaps[at].second, mode);
        }
        const float stretch = give > 0 && target > natural ? std::min(target - natural, give) / give : 0.0f;
        Box out;
        float along = 0;
        float thickest = 0;
        for (std::size_t at = 0; at < parts.size(); ++at) {
            const GlyphPart& part = parts[at];
            const auto [most, fewest] = overlaps[at];
            along -= units(most, mode) - stretch * units(most - fewest, mode);
            const GlyphBox ink = face_.box(part.glyph);
            if (vertical) {
                // Bottom to top: each part's baseline `along` up from the bottom.
                out.glyphs.push_back({node, part.glyph, 0, -along, em(mode)});
                thickest = std::max(thickest, units(ink.advance, mode));
            } else {
                out.glyphs.push_back({node, part.glyph, along, 0, em(mode)});
                out.ascent = std::max(out.ascent, units(ink.top, mode));
                out.descent = std::max(out.descent, -units(ink.bottom, mode));
            }
            along += units(part.full_advance, mode);
        }
        if (vertical) {
            out.width = thickest;
            out.ascent = along;  // from the bottom of the first part; moved onto the axis by its user
            out.descent = 0;
        } else {
            out.width = along;
        }
        out.italic = units(assembly.italic_correction, mode);
        return out;
    }

    // A glyph grown to `target` and centred on the math axis.
    std::expected<Box, LayoutError> on_axis(char32_t code, float target, const Node& one, Mode mode) {
        auto glyph = glyph_of(code, one);
        if (!glyph) return std::unexpected(glyph.error());
        auto made = grown(*glyph, target, true, one.id, mode);
        if (!made) return made;
        const float axis = length(MathConstant::axis_height, mode);
        const float shift = (made->ascent - made->descent) / 2 - axis;  // down by this: its middle on the axis
        made->move(0, shift);
        made->ascent -= shift, made->descent += shift;
        return made;
    }

    // \left … \middle … \right: every delimiter grown to cover the tallest body around the axis (TeX's
    // \delimiterfactor 901 and \delimitershortfall 5 pt), a missing one (`.`) \nulldelimiterspace wide (1.2 pt).
    std::expected<Box, LayoutError> fenced(const Node& one, Mode mode) {
        std::vector<Box> bodies;
        for (const auto child : one.children) {
            auto body = node(child, mode);
            if (!body) return body;
            bodies.push_back(std::move(*body));
        }
        const float axis = length(MathConstant::axis_height, mode);
        float half = 0;
        for (const auto& body : bodies) half = std::max({half, body.ascent - axis, body.descent + axis});
        const float target = std::max(half * 2 * 0.901f, half * 2 - 0.5f * em(mode));
        Box out;
        bool first = true;
        const auto put = [&](Box next) {
            if (first) out = std::move(next), first = false;
            else append(out, std::move(next), 0);
        };
        for (std::size_t at = 0; at < one.text.size(); ++at) {
            const char32_t code = one.text[at];
            if (code == 0) {
                Box none;
                none.width = null_delimiter(mode);
                put(std::move(none));
            } else {
                auto delimiter = on_axis(code, target, one, mode);
                if (!delimiter) return delimiter;
                put(std::move(*delimiter));
            }
            if (at < bodies.size()) put(std::move(bodies[at]));
        }
        out.character = false;
        return out;
    }

    std::expected<Box, LayoutError> radical(const Node& one, Mode mode) {
        auto body = node(one.children[0], in_style(mode, mode.style, true));
        if (!body) return body;
        const float rule = length(MathConstant::radical_rule_thickness, mode);
        float gap = length(mode.style == Style::display ? MathConstant::radical_display_style_vertical_gap : MathConstant::radical_vertical_gap, mode);
        const float extra = length(MathConstant::radical_extra_ascender, mode);
        auto sign_glyph = glyph_of(U'√', one);
        if (!sign_glyph) return std::unexpected(sign_glyph.error());
        auto sign = grown(*sign_glyph, body->ascent + body->descent + gap + rule, true, one.id, mode);
        if (!sign) return sign;
        // The sign's top at the rule's top; any room it has beyond the body's shared above and below.
        const float sign_height = sign->ascent + sign->descent;
        const float excess = sign_height - (body->ascent + body->descent + gap + rule);
        if (excess > 0) gap += excess / 2;
        const float top = body->ascent + gap + rule;  // the rule's top, above the baseline
        sign->move(0, sign->ascent - top);
        const float sign_descent = sign_height - top;
        Box out;
        float x = 0;
        if (one.children[1] != no_node) {
            auto index = node(one.children[1], in_style(mode, Style::script_script, false));
            if (!index) return index;
            const float before = length(MathConstant::radical_kern_before_degree, mode), after = length(MathConstant::radical_kern_after_degree, mode);
            const float raise = static_cast<float>(constant(MathConstant::radical_degree_bottom_raise_percent)) / 100.0f * sign_height - sign_descent;
            const float index_width = index->width + index->italic;
            out.ascent = std::max(out.ascent, raise + index->ascent);
            out.take(std::move(*index), before, -raise);
            x = std::max(0.0f, before + index_width + after);
        }
        const float sign_width = sign->width;
        out.take(std::move(*sign), x, 0);
        x += sign_width;
        out.rules.push_back({one.id, x, -top, body->width + body->italic, rule});
        out.ascent = std::max(out.ascent, top + extra);
        out.descent = std::max({out.descent, body->descent, sign_descent});
        const float body_width = body->width + body->italic;
        out.take(std::move(*body), x, 0);
        out.width = x + body_width;
        return out;
    }

    std::expected<Box, LayoutError> operator_(const Node& one, Mode mode) {
        Box base;
        float slant = 0;
        if (one.grows) {
            auto glyph = glyph_of(one.text[0], one);
            if (!glyph) return std::unexpected(glyph.error());
            if (mode.style == Style::display) {
                // The display size: the first variant at least DisplayOperatorMinHeight tall.
                const float least = length(MathConstant::display_operator_min_height, mode);
                auto grown_glyph = grown(*glyph, least, true, one.id, mode);
                if (!grown_glyph) return grown_glyph;
                base = std::move(*grown_glyph);
            } else {
                base = glyph_box(*glyph, one.id, mode);
            }
            // Centred on the axis; its italic correction is inside its advance (OpenType's large operators).
            const float shift = (base.ascent - base.descent) / 2 - length(MathConstant::axis_height, mode);
            base.move(0, shift);
            base.ascent -= shift, base.descent += shift;
            base.character = false;
            slant = base.italic;
            base.italic = 0;
        } else if (one.children.size() > 2 && one.children[2] != no_node) {  // \operatorname{…}, \mathop{…}
            auto body = node(one.children[2], mode);
            if (!body) return body;
            base = std::move(*body);
            base.width += base.italic;  // its last letter's italic correction is inside the list, in its width
            base.italic = 0;
            base.character = false;
        } else {
            auto word = atom(one, mode);
            if (!word) return word;
            base = std::move(*word);
            if (one.text.size() > 1) base.width += base.italic;  // a name (inf): as a list of letters
            base.italic = 0;
        }
        std::optional<Box> below, above;
        if (one.children[0] != no_node) {
            auto made = node(one.children[0], subscript_of(mode));
            if (!made) return made;
            below = std::move(*made);
        }
        if (one.children[1] != no_node) {
            auto made = node(one.children[1], superscript_of(mode));
            if (!made) return made;
            above = std::move(*made);
        }
        if (!(one.limits && mode.style == Style::display) || (!below && !above)) {
            if (!below && !above) return base;
            return attach(std::move(base), std::move(below), std::move(above), mode, slant, false);
        }
        // Limits above and below, centred, the italic correction shared between them (TeXbook rule 13a).
        const float delta = slant;
        const float width = std::max({base.width, above ? above->width + above->italic : 0.0f, below ? below->width + below->italic : 0.0f});
        Box out;
        out.width = width;
        out.ascent = base.ascent;
        out.descent = base.descent;
        if (above) {
            const float rise = std::max(length(MathConstant::upper_limit_baseline_rise_min, mode), length(MathConstant::upper_limit_gap_min, mode) + above->descent);
            const float y = -(base.ascent + rise);
            // TeX's big_op_spacing5 beyond the limit: XeTeX's is the face's StackGapMin.
            out.ascent = base.ascent + rise + above->ascent + length(MathConstant::stack_gap_min, mode);
            const float above_width = above->width + above->italic;
            out.take(std::move(*above), (width - above_width) / 2 + delta / 2, y);
        }
        if (below) {
            const float drop = std::max(length(MathConstant::lower_limit_baseline_drop_min, mode), length(MathConstant::lower_limit_gap_min, mode) + below->ascent);
            const float y = base.descent + drop;
            out.descent = base.descent + drop + below->descent + length(MathConstant::stack_gap_min, mode);
            const float below_width = below->width + below->italic;
            out.take(std::move(*below), (width - below_width) / 2 - delta / 2, y);
        }
        const float base_width = base.width;
        out.take(std::move(base), (width - base_width) / 2, 0);
        return out;
    }

    std::expected<Box, LayoutError> accent(const Node& one, Mode mode) {
        auto base = node(one.children[0], in_style(mode, mode.style, true));
        if (!base) return base;
        auto mark = glyph_of(one.text[0], one);
        if (!mark) return std::unexpected(mark.error());
        const float base_width = base->width + base->italic;
        // A wide mark grows across its base (\widehat, \overrightarrow), as far as the face allows; the others keep
        // their size.
        Box sign = glyph_box(*mark, one.id, mode);
        if (one.grows && sign.width < base_width) {
            auto wide = grown(*mark, base_width, false, one.id, mode);
            if (!wide) return wide;
            sign = std::move(*wide);
        }
        const bool below = one.notation & 1;
        const float base_point = below ? base_width / 2 : base->attachment.value_or(base_width / 2);
        const float mark_point = below ? sign.width / 2 : sign.attachment.value_or(sign.width / 2);
        if (below) {
            // Under it: the mark, drawn to sit below a baseline, lowered by the base's depth.
            const float drop = std::max(0.0f, base->descent);
            Box out = std::move(*base);
            out.descent = std::max(out.descent, drop + sign.descent);
            out.take(std::move(sign), base_point - mark_point, drop);
            out.character = false;
            out.attachment.reset();
            return out;
        }
        // Raised by as much as the base is taller than AccentBaseHeight (the mark is drawn for one that high).
        const float raise = std::max(0.0f, base->ascent - length(MathConstant::accent_base_height, mode));
        Box out = std::move(*base);
        out.ascent = std::max(out.ascent, raise + sign.ascent);
        out.take(std::move(sign), base_point - mark_point, -raise);
        out.character = false;
        out.attachment.reset();
        return out;
    }

    // A rule of a table: solid, dashed (arydshln's 4 pt dashes and gaps) or two lines \doublerulesep (2 pt) apart.
    static void table_rule(Box& out, NodeId node, Line line, bool vertical, float x, float y, float length, float thickness, float size) {
        const auto one = [&](float across) {
            if (line != Line::dashed) {
                out.rules.push_back(vertical ? RuleItem{node, x + across, y, thickness, length} : RuleItem{node, x, y + across, length, thickness});
                return;
            }
            const float dash = 0.4f * size;
            for (float along = 0; along < length; along += 2 * dash) {
                const float piece = std::min(dash, length - along);
                out.rules.push_back(vertical ? RuleItem{node, x + across, y + along, thickness, piece} : RuleItem{node, x + along, y + across, piece, thickness});
            }
        };
        one(0);
        if (line == Line::double_) one(thickness + 0.2f * size);
    }
    // The room a rule takes across: its thickness, or two and the space between.
    static float rule_room(Line line, float thickness, float size) {
        return line == Line::none ? 0 : line == Line::double_ ? 2 * thickness + 0.2f * size : thickness;
    }

    // A table (LaTeX's array, amsmath's environments as KaTeX sets them): rows at least their strut (1.2 em by
    // \arraystretch, 0.7 of it above the baseline), the leading below each, columns aligned and the gaps between
    // them, the rules (\arrayrulewidth 0.4 pt) taking their room; centred on the math axis, the tags a \quad after.
    std::expected<Box, LayoutError> matrix(const Node& one, Mode mode) {
        const Table& table = one.table;
        const std::size_t columns = std::max<std::size_t>(one.columns, 1);
        const std::size_t rows = one.children.size() / (columns + (table.tagged ? 1 : 0));
        const Mode inner = table.cells ? in_style(mode, *table.cells, false) : mode;
        const float size = em(inner);
        const auto at_or = [](const auto& values, std::size_t at, auto otherwise) { return at < values.size() ? values[at] : otherwise; };
        std::vector<Box> cells;
        for (std::size_t at = 0; at < rows * columns; ++at) {
            const std::size_t column = at % columns;
            // aligned's left column: as if after an ordinary atom (amsmath's {}), so `&=` is spaced as a relation.
            const bool after_ord = table.pairs && column % 2 == 1;
            auto made = node(one.children[at], inner, after_ord ? std::optional<AtomClass>(AtomClass::ord) : std::nullopt);
            if (!made) return made;
            cells.push_back(std::move(*made));
        }
        std::vector<float> widths(columns, 0), ascents(rows, 0.7f * 1.2f * table.stretch * size), descents(rows, 0.3f * 1.2f * table.stretch * size);
        for (std::size_t at = 0; at < cells.size(); ++at) {
            widths[at % columns] = std::max(widths[at % columns], cells[at].width + cells[at].italic);
            ascents[at / columns] = std::max(ascents[at / columns], cells[at].ascent);
            descents[at / columns] = std::max(descents[at / columns], cells[at].descent);
        }
        std::vector<std::optional<Box>> tags(rows);
        if (table.tagged)
            for (std::size_t row_index = 0; row_index < rows; ++row_index) {
                const std::uint32_t child = one.children[rows * columns + row_index];
                if (child == no_node) continue;
                auto made = node(child, in_style(mode, Style::text, false));
                if (!made) return made;
                ascents[row_index] = std::max(ascents[row_index], made->ascent);
                descents[row_index] = std::max(descents[row_index], made->descent);
                tags[row_index] = std::move(*made);
            }
        const float thickness = 0.04f * size;
        // Down the table: each row's baseline from its top, and where its rules go.
        std::vector<float> baselines(rows, 0), rule_tops(rows + 1, 0);
        float y = 0, after_last = 0;  // after_last: the last row's bottom, before its leading and rules
        for (std::size_t row_index = 0; row_index <= rows; ++row_index) {
            rule_tops[row_index] = y;
            y += rule_room(at_or(table.horizontals, row_index, Line::none), thickness, size);
            if (row_index == rows) break;
            baselines[row_index] = y + ascents[row_index];
            // Rows by \baselineskip (smallmatrix): this far from the last baseline, or \lineskip between their ink.
            if (table.baseline > 0 && row_index > 0)
                baselines[row_index] = std::max(baselines[row_index] + table.skip * size, baselines[row_index - 1] + table.baseline * size + (y - after_last));
            y = baselines[row_index] + descents[row_index];
            after_last = y;
            y += at_or(table.leading, row_index, 0.0f) * size;
        }
        const float total = y;
        // Across: each column's left, the rules in its gaps (outside at the edges, in the middle between columns).
        std::vector<float> lefts(columns, 0);
        std::vector<std::pair<float, Line>> verticals;
        float x = 0;
        for (std::size_t place = 0; place <= columns; ++place) {
            const float gap = at_or(table.gaps, place, place == 0 || place == columns ? 0.0f : 1.0f) * size;
            const Line line = at_or(table.verticals, place, Line::none);
            // LaTeX's \vline backs up half its width each side: a rule takes no room across.
            const float room = 0;
            if (place == 0) {
                if (line != Line::none) verticals.push_back({x - rule_room(line, thickness, size) / 2, line});
                x += room + gap;
            } else if (place == columns) {
                x += gap;
                if (line != Line::none) verticals.push_back({x - rule_room(line, thickness, size) / 2, line});
                x += room;
            } else {
                x += gap / 2;
                if (line != Line::none) verticals.push_back({x - rule_room(line, thickness, size) / 2, line});
                x += room + gap / 2;
            }
            if (place < columns) lefts[place] = x, x += widths[place];
        }
        const float width = x;
        // Centred on the axis (the top `total / 2 + axis` above the baseline), or on the first row's baseline.
        const float top = table.centred ? -(total / 2 + length(MathConstant::axis_height, mode)) : -(rows > 0 ? baselines.front() : 0.0f);
        Box out;
        for (std::size_t at = 0; at < cells.size(); ++at) {
            const std::size_t column = at % columns, row_index = at / columns;
            const float cell_width = cells[at].width + cells[at].italic;
            const char align = at_or(table.align, column, 'c');
            const float slack = widths[column] - cell_width;
            out.take(std::move(cells[at]), lefts[column] + (align == 'l' ? 0 : align == 'r' ? slack : slack / 2), top + baselines[row_index]);
        }
        for (std::size_t row_index = 0; row_index <= rows; ++row_index)
            if (const Line line = at_or(table.horizontals, row_index, Line::none); line != Line::none)
                table_rule(out, one.id, line, false, 0, top + rule_tops[row_index], width, thickness, size);
        for (const auto& [across, line] : verticals) table_rule(out, one.id, line, true, across, top, total, thickness, size);
        out.width = width;
        float tagged_width = width;
        for (std::size_t row_index = 0; row_index < rows; ++row_index)
            if (tags[row_index]) {
                const float tag_width = tags[row_index]->width + tags[row_index]->italic;
                out.take(std::move(*tags[row_index]), width + size, top + baselines[row_index]);
                tagged_width = std::max(tagged_width, width + size + tag_width);
            }
        out.width = tagged_width;
        out.ascent = -top;
        out.descent = total + top;
        return out;
    }

    // The items of `box` with no colour of their own take `color`.
    static void paint(Box& box, std::uint32_t color) {
        if (color == 0) return;
        for (auto& glyph : box.glyphs)
            if (glyph.color == 0) glyph.color = color;
        for (auto& rule : box.rules)
            if (rule.color == 0) rule.color = color;
    }

    // A group: its body in its style (\displaystyle), at its size (\large: of the text's), in its colour.
    std::expected<Box, LayoutError> group(const Node& one, Mode mode) {
        Mode inner = mode;
        if (one.style) inner = in_style(mode, *one.style, false);
        if (one.scale != 1) inner.magnify = one.scale;
        auto body = node(one.children[0], inner);
        if (!body) return body;
        paint(*body, one.color);
        return body;
    }

    // An enclosure: its body padded, a background under it, a frame, strikes and diagonals over it (\fboxsep 0.3 em,
    // \fboxrule 0.04 em).
    std::expected<Box, LayoutError> enclose(const Node& one, Mode mode) {
        auto body = node(one.children[0], mode);
        if (!body) return body;
        const float size = em(mode), padding = one.space * size;
        const float line = one.thickness.value_or(0.04f) * size;
        const bool framed = one.notation & Notation::frame;
        const float edge = padding + (framed ? line : 0);
        const float phase = one.notation & Notation::phasor ? 0.5f * (body->ascent + body->descent + 2 * padding) : 0;
        Box out;
        const float body_width = body->width + body->italic;
        out.width = phase + body_width + 2 * edge;
        out.ascent = body->ascent + edge;
        out.descent = body->descent + edge;
        const float top = -out.ascent, height = out.ascent + out.descent;
        const std::uint32_t border = one.border;
        if (one.notation & Notation::background) out.rules.push_back({one.id, 0, top, out.width, height, one.color, 1, 0});
        out.take(std::move(*body), phase + edge, 0);
        if (framed) {
            out.rules.push_back({one.id, 0, top, out.width, line, border, 0, 0});
            out.rules.push_back({one.id, 0, out.descent - line, out.width, line, border, 0, 0});
            out.rules.push_back({one.id, 0, top, line, height, border, 0, 0});
            out.rules.push_back({one.id, out.width - line, top, line, height, border, 0, 0});
        }
        if (one.notation & Notation::up_diagonal) out.rules.push_back({one.id, phase, out.descent, out.width - phase, line, border, 2, -height});
        if (one.notation & Notation::down_diagonal) out.rules.push_back({one.id, phase, top, out.width - phase, line, border, 2, height});
        if (one.notation & Notation::strike) {
            const float axis = length(MathConstant::axis_height, mode);
            out.rules.push_back({one.id, 0, -axis - line / 2, out.width, line, border, 0, 0});
        }
        if (one.notation & Notation::top_line) out.rules.push_back({one.id, 0, top, out.width, line, border, 0, 0});
        if (one.notation & Notation::right_line) out.rules.push_back({one.id, out.width - line, top, line, height, border, 0, 0});
        if (one.notation & Notation::phasor) {
            out.rules.push_back({one.id, 0, out.descent - line, out.width, line, border, 0, 0});
            out.rules.push_back({one.id, 0, out.descent, phase, line, border, 2, -height});
        }
        return out;
    }

    // An adjustment: its body hidden, smashed, lapped, raised, centred on the axis or mirrored.
    std::expected<Box, LayoutError> adjust(const Node& one, Mode mode) {
        auto body = node(one.children[0], mode);
        if (!body) return body;
        Box out = std::move(*body);
        const std::uint8_t how = one.notation;
        if (how & Adjustment::centred) {
            const float shift = (out.ascent - out.descent) / 2 - length(MathConstant::axis_height, mode);
            out.move(0, shift);
            out.ascent -= shift, out.descent += shift;
        }
        if (one.raise != 0) {
            const float up = one.raise * em(mode);
            out.move(0, -up);
            out.ascent += up, out.descent -= up;
        }
        if (how & Adjustment::hidden) out.glyphs.clear(), out.rules.clear();
        const float width = out.width + out.italic;
        if (how & Adjustment::mirrored) {
            for (auto& glyph : out.glyphs) glyph.x = width - glyph.x, glyph.mirrored ^= 1;
            for (auto& rule : out.rules) {
                if (rule.shape == 2) rule.x = width - rule.x, rule.width = -rule.width;
                else rule.x = width - (rule.x + rule.width);
            }
            for (auto& placed : out.nodes) placed.x = width - (placed.x + placed.width);
        }
        if (how & Adjustment::no_width) {
            if (how & Adjustment::lap_left) out.move(-width, 0);
            else if (how & Adjustment::lap_centre) out.move(-width / 2, 0);
            out.width = 0, out.italic = 0;
        }
        if (how & Adjustment::no_height) out.ascent = 0;
        if (how & Adjustment::no_depth) out.descent = 0;
        out.character = false;
        out.attachment.reset();
        return out;
    }

    // A mark stretched across `width`: a glyph's variants or assembly; U+0305 and U+0332 a rule; U+20E9 and U+032A
    // a segment with its two ends; `=` two rules.
    std::expected<Box, LayoutError> mark(char32_t code, float width, const Node& one, Mode mode) {
        const float rule = length(MathConstant::overbar_rule_thickness, mode);
        Box out;
        out.width = width;
        if (code == U'\u0305' || code == U'\u0332') {
            out.ascent = rule;
            out.rules.push_back({one.id, 0, -rule, width, rule});
            return out;
        }
        if (code == U'\u20E9' || code == U'\u032A') {
            const float tick = 0.2f * em(mode);
            const bool over_it = code == U'\u20E9';
            out.ascent = over_it ? tick : rule;
            out.descent = over_it ? 0 : tick - rule;
            const float bar = over_it ? -tick : -rule;
            out.rules.push_back({one.id, 0, bar, width, rule});
            out.rules.push_back({one.id, 0, -out.ascent, rule, out.ascent + out.descent});
            out.rules.push_back({one.id, width - rule, -out.ascent, rule, out.ascent + out.descent});
            return out;
        }
        if (code == U'=') {
            const float axis = length(MathConstant::axis_height, mode), apart = 0.11f * em(mode);
            out.ascent = axis + apart + rule / 2;
            out.descent = -(axis - apart - rule / 2);
            out.rules.push_back({one.id, 0, -(axis + apart + rule / 2), width, rule});
            out.rules.push_back({one.id, 0, -(axis - apart + rule / 2), width, rule});
            return out;
        }
        auto glyph = glyph_of(code, one);
        if (!glyph) return std::unexpected(glyph.error());
        // Wider than the glyph: its assembly to the width exactly where it has one (amsmath's arrows are leaders, as
        // long as asked), else its variants.
        std::expected<Box, LayoutError> made = std::unexpected(LayoutError{});
        const float natural = glyph_box(*glyph, one.id, mode).width;
        if (width <= natural * 1.0001f)
            made = glyph_box(*glyph, one.id, mode);
        else if (const auto assembly = math_.assembly(*glyph, false); assembly && !assembly->parts.empty())
            made = assemble(*assembly, width, false, one.id, mode);
        else
            made = grown(*glyph, width, false, one.id, mode);
        if (!made) return made;
        // Centred across the width it was asked for (a glyph a little wider or narrower than it).
        const float slack = width - made->width;
        made->move(slack / 2, 0);
        made->width = std::max(width, made->width);
        made->italic = 0;
        return made;
    }

    // An extensible arrow as amsmath's fill draws it: its left end, a leader of the shaft (the relation's bar, − or
    // =), its right end.
    struct ArrowEnds {
        char32_t left, shaft, right;
    };
    static std::optional<ArrowEnds> arrow_ends(char32_t arrow) noexcept {
        switch (arrow) {
            case U'→': return ArrowEnds{U'−', U'−', U'→'};
            case U'←': return ArrowEnds{U'←', U'−', U'−'};
            case U'↔': return ArrowEnds{U'←', U'−', U'→'};
            case U'⇒': return ArrowEnds{U'=', U'=', U'⇒'};
            case U'⇐': return ArrowEnds{U'⇐', U'=', U'='};
            case U'⇔': return ArrowEnds{U'⇐', U'=', U'⇒'};
            default: return std::nullopt;
        }
    }
    // The fill `width` wide: the ends at either side and copies of the shaft between them, each overlapping the next.
    std::expected<Box, LayoutError> arrow_fill(const ArrowEnds& ends, float width, const Node& one, Mode mode) {
        auto left = glyph_of(ends.left, one), shaft = glyph_of(ends.shaft, one), right = glyph_of(ends.right, one);
        if (!left) return std::unexpected(left.error());
        if (!shaft) return std::unexpected(shaft.error());
        if (!right) return std::unexpected(right.error());
        Box out;
        out.width = width;
        const auto place = [&](std::uint32_t glyph, float across) {
            Box one_glyph = glyph_box(glyph, one.id, mode);
            out.ascent = std::max(out.ascent, one_glyph.ascent);
            out.descent = std::max(out.descent, one_glyph.descent);
            out.take(std::move(one_glyph), across, 0);
        };
        const float left_width = glyph_box(*left, one.id, mode).width, shaft_width = glyph_box(*shaft, one.id, mode).width,
                    right_width = glyph_box(*right, one.id, mode).width;
        place(*left, 0);
        // The shaft from where the left end stops to where the right one starts, a copy each 4 mu short of its width.
        const float from = left_width - shaft_width, to = width - right_width, stride = std::max(shaft_width - 4.0f / 18 * em(mode), shaft_width / 2);
        for (float across = from + stride; across < to; across += stride) place(*shaft, std::min(across, to));
        place(*right, width - right_width);
        return out;
    }

    // A stack: a body with a mark stretched over or under it (\overbrace, \overrightarrow, \underline), labels over
    // and under (\overset, a brace's limits, \xrightarrow's), or an arrow alone stretched across its labels.
    std::expected<Box, LayoutError> stack(const Node& one, Mode mode) {
        const char32_t base_mark = one.text.size() > 0 ? one.text[0] : 0, over_mark = one.text.size() > 1 ? one.text[1] : 0,
                       under_mark = one.text.size() > 2 ? one.text[2] : 0;
        std::optional<Box> over, under;
        if (one.children[1] != no_node) {
            auto made = node(one.children[1], superscript_of(mode));
            if (!made) return made;
            over = std::move(*made);
        }
        if (one.children[2] != no_node) {
            auto made = node(one.children[2], subscript_of(mode));
            if (!made) return made;
            under = std::move(*made);
        }
        const float size = em(mode);
        const auto width_of = [](const std::optional<Box>& box) { return box ? box->width + box->italic : 0.0f; };
        Box middle;
        if (one.children[0] == no_node) {
            // An extensible arrow, as amsmath's \ext@arrow: as wide as itself, or as its labels and 14 mu of the
            // labels' style (5 and 9 each side), its labels as limits.
            auto glyph = glyph_of(base_mark, one);
            if (!glyph) return std::unexpected(glyph.error());
            // amsmath's fill (\arrowfill@): its two ends 7 mu into a leader of the shaft between them, so as wide as
            // both ends less 14 mu; a glyph's own width where it is no such fill.
            const auto ends = arrow_ends(base_mark);
            float natural = glyph_box(*glyph, one.id, mode).width;
            if (ends) {
                auto left = glyph_of(ends->left, one), right = glyph_of(ends->right, one);
                if (!left) return std::unexpected(left.error());
                if (!right) return std::unexpected(right.error());
                natural = glyph_box(*left, one.id, mode).width + glyph_box(*right, one.id, mode).width - 14.0f / 18 * em(mode);
            }
            const float padding = 14.0f / 18 * em(superscript_of(mode));
            const float target = std::max({natural, width_of(over) + padding, width_of(under) + padding});
            auto made = mark(base_mark, target, one, mode);
            if (!made) return made;
            // The face's assembly cannot come to the width (STIX Two Math's arrowhead has no connector to overlap):
            // the fill itself, as amsmath draws it.
            if (ends && made->width > target + 1e-4f * em(mode)) made = arrow_fill(*ends, target, one, mode);
            if (!made) return made;
            middle = std::move(*made);
        } else {
            auto body = node(one.children[0], mode);
            if (!body) return body;
            middle = std::move(*body);
            const float body_width = middle.width;  // the italic correction is not under the bar (XeTeX's)
            if (over_mark != 0) {
                auto made = mark(over_mark, body_width, one, mode);
                if (!made) return made;
                // A bar as TeX's \overline draws it (XeTeX's make_over): three rule thicknesses above the body, the
                // rule, one more above; another mark the face's gap.
                const float thick = length(MathConstant::overbar_rule_thickness, mode);
                const float gap = over_mark == U'\u0305' ? 3 * thick : length(MathConstant::overbar_vertical_gap, mode);
                const float bottom = -(middle.ascent + gap);  // where the mark's ink ends below, y down
                const float mark_width = made->width, mark_descent = made->descent;
                const float mark_top = -bottom + made->ascent + mark_descent;  // its ink's top, above the baseline
                middle.take(std::move(*made), (body_width - mark_width) / 2, bottom - mark_descent);
                middle.ascent = std::max(middle.ascent, mark_top);
                if (over_mark == U'\u0305') middle.ascent += thick;
            }
            if (under_mark != 0) {
                auto made = mark(under_mark, body_width, one, mode);
                if (!made) return made;
                const bool bar = under_mark == U'\u0332';
                // \underline as TeX's make_under: three rule thicknesses below, the rule, one more below.
                const float thick = length(MathConstant::underbar_rule_thickness, mode);
                const float gap = bar ? 3 * thick : length(MathConstant::overbar_vertical_gap, mode);
                const float top = middle.descent + gap;  // the mark's ink top, below the baseline
                const float mark_width = made->width;
                const float mark_height = made->ascent + made->descent;
                middle.take(std::move(*made), (body_width - mark_width) / 2, top + made->ascent);
                middle.descent = std::max(middle.descent, top + mark_height);
                if (bar) middle.descent += thick;
            }
            middle.width = std::max(middle.width, body_width);
        }
        if (!over && !under) {
            middle.character = false;
            return middle;
        }
        // The labels as limits over and under (TeX's rule 13a, amsmath's \overset and \ext@arrow are \mathop{…}\limits),
        // StackGapMin beyond them (XeTeX's big_op_spacing5).
        const float width = std::max({middle.width + middle.italic, width_of(over), width_of(under)});
        const float beyond = length(MathConstant::stack_gap_min, mode);
        Box out;
        out.width = width;
        out.ascent = middle.ascent;
        out.descent = middle.descent;
        if (over) {
            const float rise = std::max(middle.ascent + length(MathConstant::upper_limit_gap_min, mode) + over->descent,
                                        middle.ascent + length(MathConstant::upper_limit_baseline_rise_min, mode));
            out.ascent = std::max(out.ascent, rise + over->ascent + beyond);
            const float over_width = width_of(over);
            out.take(std::move(*over), (width - over_width) / 2, -rise);
        }
        if (under) {
            const float drop = std::max(middle.descent + length(MathConstant::lower_limit_gap_min, mode) + under->ascent,
                                        middle.descent + length(MathConstant::lower_limit_baseline_drop_min, mode));
            out.descent = std::max(out.descent, drop + under->descent + beyond);
            const float under_width = width_of(under);
            out.take(std::move(*under), (width - under_width) / 2, drop);
        }
        const float middle_width = middle.width + middle.italic;
        out.take(std::move(middle), (width - middle_width) / 2, 0);
        return out;
    }

    const Formula&    formula_;
    const ShaperFace& face_;
    const ShaperMath& math_;
    float             per_unit_, size_;
};

}  // namespace

std::expected<Layout, LayoutError> layout(const Formula& formula, const ShaperFace& face, std::uint32_t units_per_em, Options options) {
    const ShaperMath* math = face.math();
    if (!math) return std::unexpected(LayoutError{"the face has no MATH table", "set formulas in a math face: Latin Modern Math (mlibs.text.fonts.math)", {}});
    if (formula.nodes.empty()) return Layout{};
    if (!(options.size > 0) || units_per_em == 0) return std::unexpected(LayoutError{"a size of 0 or less, or a face of no units", "give a size above 0", {}});
    Setter setter(formula, face, *math, units_per_em, options.size);
    auto box = setter.node(formula.root, {options.style, false});
    if (!box) return std::unexpected(box.error());
    Layout out;
    out.glyphs = std::move(box->glyphs);
    out.rules = std::move(box->rules);
    out.width = box->width + box->italic;
    out.ascent = std::max(box->ascent, 0.0f);
    out.descent = std::max(box->descent, 0.0f);
    // Every node's box in the formula's order.
    out.nodes.resize(formula.nodes.size());
    for (const auto& placed : box->nodes) {
        const Node* node = formula.by_id(placed.node);
        if (node) out.nodes[static_cast<std::size_t>(node - formula.nodes.data())] = placed;
    }
    return out;
}

}  // namespace mlibs::text::math
