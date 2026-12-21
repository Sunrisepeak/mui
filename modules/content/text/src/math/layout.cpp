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
};
Mode superscript_of(Mode mode) { return {mode.style <= Style::text ? Style::script : Style::script_script, mode.cramped}; }
Mode subscript_of(Mode mode) { return {superscript_of(mode).style, true}; }
Mode numerator_of(Mode mode) {
    return {mode.style == Style::display ? Style::text : mode.style == Style::text ? Style::script : Style::script_script, mode.cramped};
}
Mode denominator_of(Mode mode) { return {numerator_of(mode).style, true}; }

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
            case Kind::space: {
                Box space;
                space.width = one.space * em(mode);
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
        if (mode.style == Style::script) return static_cast<float>(constant(MathConstant::script_percent_scale_down)) / 100.0f;
        if (mode.style == Style::script_script) return static_cast<float>(constant(MathConstant::script_script_percent_scale_down)) / 100.0f;
        return 1.0f;
    }
    [[nodiscard]] float em(Mode mode) const { return size_ * scale(mode); }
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
        const std::uint32_t glyph = level == 0 ? face_.glyph(code) : face_.script_glyph(code, level);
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

    std::expected<Box, LayoutError> atom(const Node& one, Mode mode) {
        Box out;
        bool first = true;
        const std::uint8_t level = mode.style == Style::script ? 1 : mode.style == Style::script_script ? 2 : 0;
        for (const char32_t code : one.text) {
            auto glyph = glyph_of(code, one, level);
            if (!glyph) return std::unexpected(glyph.error());
            Box piece = glyph_box(*glyph, one.id, mode);
            if (first) out = std::move(piece);
            else append(out, std::move(piece), 0);
            first = false;
        }
        out.character = one.text.size() == 1;
        return out;
    }

    // A child's class for spacing: its own, its base's for scripts, inner for fractions and fences.
    [[nodiscard]] AtomClass class_of(std::uint32_t index) const {
        const Node& one = formula_.nodes[index];
        switch (one.kind) {
            case Kind::atom: case Kind::operator_: return one.atom;
            case Kind::scripts: return class_of(one.children[0]);
            case Kind::fraction: case Kind::fenced: return AtomClass::inner;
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
        if (one.children.size() != 1) out.character = false;
        return out;
    }

    std::expected<Box, LayoutError> fraction(const Node& one, Mode mode) {
        if (one.style) mode.style = *one.style;
        auto top = node(one.children[0], numerator_of(mode));
        if (!top) return top;
        auto bottom = node(one.children[1], denominator_of(mode));
        if (!bottom) return bottom;
        const bool display = mode.style == Style::display;
        const float axis = length(MathConstant::axis_height, mode), rule = length(MathConstant::fraction_rule_thickness, mode);
        float up = length(display ? MathConstant::fraction_numerator_display_style_shift_up : MathConstant::fraction_numerator_shift_up, mode);
        float down = length(display ? MathConstant::fraction_denominator_display_style_shift_down : MathConstant::fraction_denominator_shift_down, mode);
        const float above_gap = length(display ? MathConstant::fraction_num_display_style_gap_min : MathConstant::fraction_numerator_gap_min, mode);
        const float below_gap = length(display ? MathConstant::fraction_denom_display_style_gap_min : MathConstant::fraction_denominator_gap_min, mode);
        up = std::max(up, axis + rule / 2 + above_gap + top->descent);
        down = std::max(down, below_gap + bottom->ascent - axis + rule / 2);
        const float padding = 0.12f * em(mode);  // TeX's null delimiters, 1.2 pt each side of a 10 pt fraction
        const float inner = std::max(top->width + top->italic, bottom->width + bottom->italic);
        Box out;
        out.width = inner + 2 * padding;
        out.ascent = up + top->ascent;
        out.descent = down + bottom->descent;
        const float top_width = top->width + top->italic, bottom_width = bottom->width + bottom->italic;
        out.take(std::move(*top), padding + (inner - top_width) / 2, -up);
        out.take(std::move(*bottom), padding + (inner - bottom_width) / 2, down);
        out.rules.push_back({one.id, padding, -(axis + rule / 2), inner, rule});
        return out;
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

    // Scripts on a base (TeXbook rule 18 with OpenType's parameters, at the base's size as MathML Core reads them).
    // `slant`: a large operator's italic correction, inside its advance: its subscript moves left by it, its
    // superscript stays at the advance; a letter's is outside it: its superscript moves right by it.
    Box attach(Box base, std::optional<Box> below, std::optional<Box> above, Mode mode, float slant = 0) {
        const float sub_drop = base.character ? 0 : base.descent + length(MathConstant::subscript_baseline_drop_min, mode);
        const float sup_drop = base.character ? 0 : base.ascent - length(MathConstant::superscript_baseline_drop_max, mode);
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
        const float after = length(MathConstant::space_after_script, mode);
        Box out = std::move(base);
        const float origin = out.width;
        float right = out.width + out.italic;
        out.ascent = above ? std::max(out.ascent, up + above->ascent) : out.ascent;
        out.descent = below ? std::max(out.descent, down + below->descent) : out.descent;
        if (above) {
            const float x = origin + out.italic;
            right = std::max(right, x + above->width + above->italic);
            out.take(std::move(*above), x, -up);
        }
        if (below) {
            right = std::max(right, origin - slant + below->width + below->italic);
            out.take(std::move(*below), origin - slant, down);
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
        const float overlap = units(math_.min_connector_overlap(), mode);
        // The parts with each extender repeated `times`, until they reach the target at the least overlap.
        const auto sequence = [&](std::size_t times) {
            std::vector<GlyphPart> parts;
            for (const auto& part : assembly.parts)
                for (std::size_t copy = 0; copy < (part.extender ? times : 1); ++copy) parts.push_back(part);
            return parts;
        };
        const auto reach = [&](const std::vector<GlyphPart>& parts, float each) {
            float sum = 0;
            for (const auto& part : parts) sum += units(part.full_advance, mode);
            return sum - each * static_cast<float>(parts.size() > 0 ? parts.size() - 1 : 0);
        };
        std::size_t times = 0;
        auto parts = sequence(times);
        while (reach(parts, overlap) < target && times < 64) parts = sequence(++times);
        // Then the overlap as large as the connectors allow, so it comes to the target and no further.
        float most = std::numeric_limits<float>::max();
        for (std::size_t at = 0; at + 1 < parts.size(); ++at)
            most = std::min(most, units(std::min(parts[at].end_connector, parts[at + 1].start_connector), mode));
        float each = overlap;
        if (parts.size() > 1) each = std::clamp((reach(parts, 0) - target) / static_cast<float>(parts.size() - 1), overlap, std::max(overlap, most));
        Box out;
        float along = 0;
        float thickest = 0;
        for (const auto& part : parts) {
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
            along += units(part.full_advance, mode) - each;
        }
        along += each;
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

    std::expected<Box, LayoutError> fenced(const Node& one, Mode mode) {
        auto body = node(one.children[0], mode);
        if (!body) return body;
        const float axis = length(MathConstant::axis_height, mode);
        const float half = std::max(body->ascent - axis, body->descent + axis);
        // TeX's \delimiterfactor 901 and \delimitershortfall 5 pt (of a 10 pt em).
        const float target = std::max(half * 2 * 0.901f, half * 2 - 0.5f * em(mode));
        Box out;
        bool first = true;
        if (one.text.size() > 0 && one.text[0] != 0) {
            auto open = on_axis(one.text[0], target, one, mode);
            if (!open) return open;
            out = std::move(*open), first = false;
        }
        if (first) out = std::move(*body), first = false;
        else append(out, std::move(*body), 0);
        if (one.text.size() > 1 && one.text[1] != 0) {
            auto close = on_axis(one.text[1], target, one, mode);
            if (!close) return close;
            append(out, std::move(*close), 0);
        }
        out.character = false;
        return out;
    }

    std::expected<Box, LayoutError> radical(const Node& one, Mode mode) {
        auto body = node(one.children[0], {mode.style, true});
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
            auto index = node(one.children[1], {Style::script_script, false});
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
        } else {
            auto word = atom(one, mode);
            if (!word) return word;
            base = std::move(*word);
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
            return attach(std::move(base), std::move(below), std::move(above), mode, slant);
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
            out.ascent = base.ascent + rise + above->ascent;
            const float above_width = above->width + above->italic;
            out.take(std::move(*above), (width - above_width) / 2 + delta / 2, y);
        }
        if (below) {
            const float drop = std::max(length(MathConstant::lower_limit_baseline_drop_min, mode), length(MathConstant::lower_limit_gap_min, mode) + below->ascent);
            const float y = base.descent + drop;
            out.descent = base.descent + drop + below->descent;
            const float below_width = below->width + below->italic;
            out.take(std::move(*below), (width - below_width) / 2 - delta / 2, y);
        }
        const float base_width = base.width;
        out.take(std::move(base), (width - base_width) / 2, 0);
        return out;
    }

    std::expected<Box, LayoutError> accent(const Node& one, Mode mode) {
        auto base = node(one.children[0], {mode.style, true});
        if (!base) return base;
        auto mark = glyph_of(one.text[0], one);
        if (!mark) return std::unexpected(mark.error());
        const float base_width = base->width + base->italic;
        // A mark too narrow for its base grows across it (a wide hat over several letters), as far as the face allows.
        Box sign = glyph_box(*mark, one.id, mode);
        if (!base->character && sign.width < base_width) {
            auto wide = grown(*mark, base_width, false, one.id, mode);
            if (!wide) return wide;
            sign = std::move(*wide);
        }
        const float base_point = base->attachment.value_or(base_width / 2);
        const float mark_point = sign.attachment.value_or(sign.width / 2);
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
        const Mode inner = table.cells ? Mode{*table.cells, false} : mode;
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
                auto made = node(child, {Style::text, false});
                if (!made) return made;
                ascents[row_index] = std::max(ascents[row_index], made->ascent);
                descents[row_index] = std::max(descents[row_index], made->descent);
                tags[row_index] = std::move(*made);
            }
        const float thickness = 0.04f * size;
        // Down the table: each row's baseline from its top, and where its rules go.
        std::vector<float> baselines(rows, 0), rule_tops(rows + 1, 0);
        float y = 0;
        for (std::size_t row_index = 0; row_index <= rows; ++row_index) {
            rule_tops[row_index] = y;
            y += rule_room(at_or(table.horizontals, row_index, Line::none), thickness, size);
            if (row_index == rows) break;
            baselines[row_index] = y + ascents[row_index];
            y = baselines[row_index] + descents[row_index] + at_or(table.leading, row_index, 0.0f) * size;
        }
        const float total = y;
        // Across: each column's left, the rules in its gaps (outside at the edges, in the middle between columns).
        std::vector<float> lefts(columns, 0);
        std::vector<std::pair<float, Line>> verticals;
        float x = 0;
        for (std::size_t place = 0; place <= columns; ++place) {
            const float gap = at_or(table.gaps, place, place == 0 || place == columns ? 0.0f : 1.0f) * size;
            const Line line = at_or(table.verticals, place, Line::none);
            const float room = rule_room(line, thickness, size);
            if (place == 0) {
                if (line != Line::none) verticals.push_back({x, line});
                x += room + gap;
            } else if (place == columns) {
                x += gap;
                if (line != Line::none) verticals.push_back({x, line});
                x += room;
            } else {
                x += gap / 2;
                if (line != Line::none) verticals.push_back({x, line});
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
    out.ascent = box->ascent;
    out.descent = box->descent;
    // Every node's box in the formula's order.
    out.nodes.resize(formula.nodes.size());
    for (const auto& placed : box->nodes) {
        const Node* node = formula.by_id(placed.node);
        if (node) out.nodes[static_cast<std::size_t>(node - formula.nodes.data())] = placed;
    }
    return out;
}

}  // namespace mlibs::text::math
