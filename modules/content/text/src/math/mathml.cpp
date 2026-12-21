// MathML Core written from a formula and read back into one, through one mapping: a node is one element (its
// carrier), what MathML Core says about it read from that element's own name, attributes and content (`implied`),
// and what it cannot say in `data-math-*` attributes the writer adds only where the node differs from what the
// element implies. So whatever a formula is, the formula read back from its MathML is the same tree, and writes the
// same bytes. The XML itself is read in native/mathml.cpp (pugixml) into Elements, which `formula_of` turns into
// nodes here.
module mlibs.text.math;

import std;

namespace mlibs::text::math::mathml {

const std::string* Element::attribute(std::string_view key) const noexcept {
    for (const auto& [name, value] : attributes)
        if (name == key) return &value;
    return nullptr;
}

}  // namespace mlibs::text::math::mathml

namespace mlibs::text::math {

namespace {

using mathml::Element;

constexpr std::string_view namespace_uri = "http://www.w3.org/1998/Math/MathML";
constexpr std::string_view tex_encoding = "application/x-tex";
constexpr std::string_view prefix = "data-math-";  // the attributes MathML has no word for

constexpr std::array<std::string_view, 16> kind_names{"row",   "atom",   "fraction", "scripts", "radical", "fenced", "operator", "accent",
                                                       "table", "space",  "group",    "enclose", "adjust",  "stack",  "rule",     "choice"};
constexpr std::array<std::string_view, 8>  class_names{"ord", "op", "bin", "rel", "open", "close", "punct", "inner"};
constexpr std::array<std::string_view, 4>  style_names{"display", "text", "script", "scriptscript"};
constexpr std::array<std::string_view, 4>  line_names{"none", "solid", "dashed", "double"};

// menclose's words for an enclosure's bits, in the bits' order (a background is mathbackground, not a word).
constexpr std::array<std::pair<Notation, std::string_view>, 7> notation_words{{
    {Notation::frame, "box"}, {Notation::up_diagonal, "updiagonalstrike"}, {Notation::down_diagonal, "downdiagonalstrike"},
    {Notation::strike, "horizontalstrike"}, {Notation::top_line, "top"}, {Notation::right_line, "right"}, {Notation::phasor, "phasorangle"},
}};

template <std::size_t count>
std::optional<std::size_t> index_of(const std::array<std::string_view, count>& names, std::string_view name) {
    const auto found = std::ranges::find(names, name);
    return found == names.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - names.begin()));
}

// ---- text and numbers ---------------------------------------------------------------------------------------

std::string utf8(std::u32string_view text) {
    std::string out;
    for (const char32_t code : text) {
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xc0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3f));
        } else if (code < 0x10000) {
            out += static_cast<char>(0xe0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
            out += static_cast<char>(0x80 | (code & 0x3f));
        } else {
            out += static_cast<char>(0xf0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3f));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
            out += static_cast<char>(0x80 | (code & 0x3f));
        }
    }
    return out;
}

std::u32string decoded(std::string_view text) {
    std::u32string out;
    for (std::size_t at = 0; at < text.size();) {
        const auto byte = static_cast<unsigned char>(text[at]);
        const std::size_t length = byte < 0x80 ? 1 : (byte >> 5) == 6 ? 2 : (byte >> 4) == 14 ? 3 : (byte >> 3) == 30 ? 4 : 0;
        if (length == 0 || at + length > text.size()) {
            out += U'�', ++at;
            continue;
        }
        char32_t code = length == 1 ? byte : length == 2 ? byte & 0x1f : length == 3 ? byte & 0x0f : byte & 0x07;
        for (std::size_t index = 1; index < length; ++index) code = code << 6 | (static_cast<unsigned char>(text[at + index]) & 0x3f);
        out += code;
        at += length;
    }
    return out;
}

// The shortest text that reads back as the same float.
std::string number(float value) { return std::format("{}", value); }

std::optional<float> parse_number(std::string_view text) {
    float value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

// A length in ems: "0.5em", a plain number (ems), "50%" (of an em).
std::optional<float> ems(std::string_view text) {
    while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
    if (text.ends_with("em")) return parse_number(text.substr(0, text.size() - 2));
    if (text.ends_with("%")) {
        const auto value = parse_number(text.substr(0, text.size() - 1));
        return value ? std::optional<float>(*value / 100) : std::nullopt;
    }
    return parse_number(text);
}

std::string colour_text(std::uint32_t rgba) { return std::format("#{:08x}", rgba); }

// "#rgb", "#rrggbb", "#rrggbbaa" or a CSS name, as RGBA.
std::optional<std::uint32_t> colour_of(std::string_view text) {
    if (text.starts_with('#')) {
        std::string digits(text.substr(1));
        if (digits.size() == 3) digits = std::string{digits[0], digits[0], digits[1], digits[1], digits[2], digits[2]};
        if (digits.size() == 6) digits += "ff";
        std::uint32_t value = 0;
        if (digits.size() != 8 || std::from_chars(digits.data(), digits.data() + 8, value, 16).ec != std::errc{}) return std::nullopt;
        return value;
    }
    return tables::colour(text);
}

std::string words(const std::vector<float>& values) {
    std::string out;
    for (const float value : values) out += (out.empty() ? "" : " ") + number(value);
    return out;
}
std::string words(const std::vector<Line>& lines) {
    std::string out;
    for (const Line line : lines) out += std::string(out.empty() ? "" : " ") + std::string(line_names[static_cast<std::size_t>(line)]);
    return out;
}
std::vector<std::string_view> split(std::string_view text) {
    std::vector<std::string_view> out;
    for (std::size_t at = 0; at < text.size();) {
        while (at < text.size() && text[at] == ' ') ++at;
        const std::size_t end = std::min(text.find(' ', at), text.size());
        if (end > at) out.push_back(text.substr(at, end - at));
        at = end;
    }
    return out;
}

// An accent's mark as MathML writes it: the spacing character MathML's operator dictionary stretches (^ for U+0302,
// → for U+20D7), where the formula holds the combining one; over and under apart (~ over is U+0303, under U+0330).
constexpr std::array<std::pair<char32_t, char32_t>, 17> marks_over{{
    {U'\u0302', U'^'}, {U'\u030C', U'\u02C7'}, {U'\u0303', U'~'}, {U'\u0304', U'\u00AF'}, {U'\u0307', U'\u02D9'}, {U'\u0308', U'\u00A8'},
    {U'\u0306', U'\u02D8'}, {U'\u0301', U'\u00B4'}, {U'\u0300', U'`'}, {U'\u030A', U'\u02DA'}, {U'\u20D7', U'\u2192'}, {U'\u20D6', U'\u2190'},
    {U'\u20E1', U'\u2194'}, {U'\u20D1', U'\u21C0'}, {U'\u20D0', U'\u21BC'}, {U'\u0305', U'\u203E'}, {U'\u20DB', U'\u20DB'},
}};
constexpr std::array<std::pair<char32_t, char32_t>, 5> marks_under{{
    {U'\u20EF', U'\u2192'}, {U'\u20EE', U'\u2190'}, {U'\u034D', U'\u2194'}, {U'\u0330', U'~'}, {U'\u0332', U'_'},
}};
char32_t shown_mark(char32_t mark, bool below) {
    const auto pick = [&](const auto& table) {
        const auto found = std::ranges::find(table, mark, &std::pair<char32_t, char32_t>::first);
        return found == table.end() ? mark : found->second;
    };
    return below ? pick(marks_under) : pick(marks_over);
}
char32_t held_mark(char32_t shown, bool below) {
    const auto pick = [&](const auto& table) {
        const auto found = std::ranges::find(table, shown, &std::pair<char32_t, char32_t>::second);
        return found == table.end() ? shown : found->first;
    };
    return below ? pick(marks_under) : pick(marks_over);
}

bool letter(char32_t code) {
    return (code >= U'A' && code <= U'Z') || (code >= U'a' && code <= U'z') || (code >= 0x391 && code <= 0x3c9) || (code >= 0x3d0 && code <= 0x3f5) ||
           (code >= 0x1d400 && code <= 0x1d7cb) || (code >= 0x2100 && code <= 0x214f) || code == 0x131 || code == 0x237;
}
bool digit(char32_t code) { return (code >= U'0' && code <= U'9') || (code >= 0x1d7ce && code <= 0x1d7ff); }

// ---- what an element says by itself -------------------------------------------------------------------------

std::string_view local(std::string_view name) {
    const std::size_t colon = name.find(':');
    return colon == std::string_view::npos ? name : name.substr(colon + 1);
}
bool token(std::string_view name) { return name == "mi" || name == "mn" || name == "mo" || name == "mtext" || name == "ms"; }
bool scripted(std::string_view name) {
    return name == "msub" || name == "msup" || name == "msubsup" || name == "munder" || name == "mover" || name == "munderover";
}
bool is(const Element& element, std::string_view key, std::string_view value) {
    const std::string* found = element.attribute(key);
    return found != nullptr && *found == value;
}
const Element* first_element(const Element& element) { return element.children.empty() ? nullptr : &element.children.front(); }

// A large operator's own character, where a <mo> is one.
const tables::Operator* operator_of(const Element& element) {
    if (local(element.name) != "mo") return nullptr;
    const std::u32string text = decoded(element.text);
    return text.size() == 1 ? tables::large_operator_of(text[0]) : nullptr;
}

// The kind an element stands for: its data-math-kind, else by its name (a scripted element by its base: an
// operator's nucleus makes it the operator, an accent attribute an accent).
std::optional<Kind> kind_of(const Element& element) {
    if (const std::string* said = element.attribute("data-math-kind")) {
        const auto index = index_of(kind_names, *said);
        if (!index) return std::nullopt;
        return static_cast<Kind>(*index);
    }
    const std::string_view name = local(element.name);
    if (name == "mo") return element.attribute("largeop") || element.attribute("movablelimits") || operator_of(element) ? Kind::operator_ : Kind::atom;
    if (token(name)) return Kind::atom;
    if (name == "mspace") return Kind::space;
    if (name == "mrow" || name == "math" || name == "merror") return Kind::row;
    if (name == "mfrac") return Kind::fraction;
    if (name == "msqrt" || name == "mroot") return Kind::radical;
    if (name == "mstyle") return Kind::group;
    if (name == "menclose") return Kind::enclose;
    if (name == "mphantom" || name == "mpadded") return Kind::adjust;
    if (name == "mtable") return Kind::matrix;
    if (name == "mfenced") return Kind::fenced;
    if (name == "mmultiscripts") return Kind::scripts;
    if (scripted(name)) {
        const Element* base = first_element(element);
        if (base != nullptr && kind_of(*base) == Kind::operator_ && !base->attribute("data-math-mark")) return Kind::operator_;
        if ((name == "mover" && is(element, "accent", "true")) || (name == "munder" && is(element, "accentunder", "true"))) return Kind::accent;
        if (name == "msub" || name == "msup" || name == "msubsup") return Kind::scripts;
        return Kind::stack;
    }
    return std::nullopt;
}

std::optional<Style> style_of(const Element& element) {
    const std::string* display = element.attribute("displaystyle");
    const std::string* level = element.attribute("scriptlevel");
    if (level && *level == "2") return Style::script_script;
    if (level && *level == "1") return Style::script;
    if (display) return *display == "true" ? Style::display : Style::text;
    return std::nullopt;
}
void write_style(Element& element, std::optional<Style> style) {
    if (!style) return;
    element.attributes.emplace_back("displaystyle", *style == Style::display ? "true" : "false");
    if (*style == Style::script) element.attributes.emplace_back("scriptlevel", "1");
    if (*style == Style::script_script) element.attributes.emplace_back("scriptlevel", "2");
}

// The node `carrier` stands for as MathML says it (its kind given), without children and without the data-math-*
// attributes; the text a token holds.
Node implied(const Element& carrier, Kind kind) {
    Node node;
    node.kind = kind;
    const std::string_view name = local(carrier.name);
    const std::u32string text = decoded(carrier.text);
    if (kind == Kind::atom) {
        node.text = text;
        // A single letter in <mi> is italic unless its mathvariant says otherwise (MathML's text-transform: math-auto).
        if (name == "mi" && text.size() == 1 && !is(carrier, "mathvariant", "normal")) node.text[0] = tables::italic(text[0]);
        if (name == "mo") node.atom = text.size() == 1 ? tables::class_of(text[0]) : AtomClass::ord;
        if (name == "mi") node.upright = is(carrier, "mathvariant", "normal") || text.size() > 1;
        if (name == "mtext" || name == "ms") node.in_text = true;
    }
    if (kind == Kind::operator_) {
        node.atom = AtomClass::op;
        node.upright = true;
        if (token(name)) node.text = text;
        const tables::Operator* known = operator_of(carrier);
        node.grows = carrier.attribute("largeop") ? is(carrier, "largeop", "true") : known != nullptr && known->grows;
        node.limits = carrier.attribute("movablelimits") ? is(carrier, "movablelimits", "true") : known != nullptr && known->limits;
    }
    if (kind == Kind::space && name == "mspace")
        if (const std::string* width = carrier.attribute("width"))
            if (const auto value = ems(*width)) node.space = *value;
    if (kind == Kind::rule) {
        if (const std::string* width = carrier.attribute("width"))
            if (const auto value = ems(*width)) node.space = *value;
        if (const std::string* height = carrier.attribute("height"))
            if (const auto value = ems(*height)) node.height = *value;
    }
    if (kind == Kind::fraction && name == "mfrac") {
        if (const std::string* thickness = carrier.attribute("linethickness")) node.thickness = ems(*thickness);
        node.style = style_of(carrier);
    }
    if (kind == Kind::group) {
        node.style = style_of(carrier);
        if (const std::string* colour = carrier.attribute("mathcolor"))
            if (const auto value = colour_of(*colour)) node.color = *value;
        if (const std::string* size = carrier.attribute("mathsize"))
            if (const auto value = ems(*size)) node.scale = *value;
        if (const std::string* link = carrier.attribute("href")) node.link = *link;
        if (name == "merror") node.color = 0xff0000ffu;
    }
    if (kind == Kind::enclose) {
        if (const std::string* notation = carrier.attribute("notation"))
            for (const auto word : split(*notation)) {
                for (const auto& [bit, said] : notation_words)
                    if (said == word) node.notation |= bit;
                if (word == "roundedbox" || word == "circle") node.notation |= Notation::frame;
                if (word == "actuarial") node.notation |= Notation::top_line | Notation::right_line;
            }
        if (const std::string* background = carrier.attribute("mathbackground"))
            if (const auto value = colour_of(*background)) node.notation |= Notation::background, node.color = *value;
    }
    if (kind == Kind::adjust) {
        if (name == "mphantom") node.notation |= Adjustment::hidden;
        if (is(carrier, "width", "0")) node.notation |= Adjustment::no_width;
        if (is(carrier, "height", "0")) node.notation |= Adjustment::no_height;
        if (is(carrier, "depth", "0")) node.notation |= Adjustment::no_depth;
        if (const std::string* offset = carrier.attribute("voffset"))
            if (const auto value = ems(*offset)) node.raise = *value;
    }
    if (kind == Kind::accent && name == "munder") node.notation = 1;
    // The global attributes a formula keeps (\htmlClass, \htmlId, \htmlStyle, \htmlData).
    for (const auto& [key, value] : carrier.attributes)
        if (key == "class" || key == "id" || key == "style" || (key.starts_with("data-") && !key.starts_with(prefix)))
            node.attributes.emplace_back(key, value);
    return node;
}

// ---- what MathML cannot say -----------------------------------------------------------------------------------

std::string flag(bool value) { return value ? "true" : "false"; }

// The data-math-* attributes for what `node` has and `said` (what its element implies) has not.
void annotate(Element& carrier, const Node& node, const Node& said) {
    auto& out = carrier.attributes;
    const auto add = [&](std::string_view key, std::string value) { out.emplace_back(std::string(prefix) + std::string(key), std::move(value)); };
    if (node.atom != said.atom) add("class", std::string(class_names[static_cast<std::size_t>(node.atom)]));
    if (node.limits != said.limits) add("limits", flag(node.limits));
    if (node.grows != said.grows) add("grows", flag(node.grows));
    if (node.upright != said.upright) add("upright", flag(node.upright));
    if (node.in_text != said.in_text) add("text", flag(node.in_text));
    if (node.space != said.space) add("space", number(node.space));
    if (node.style != said.style) add("style", node.style ? std::string(style_names[static_cast<std::size_t>(*node.style)]) : "none");
    if (node.height != said.height) add("height", number(node.height));
    if (node.raise != said.raise) add("raise", number(node.raise));
    if (node.thickness != said.thickness) add("thickness", node.thickness ? number(*node.thickness) : "none");
    if (node.scale != said.scale) add("scale", number(node.scale));
    if (node.color != said.color) add("color", colour_text(node.color));
    if (node.border != said.border) add("border", colour_text(node.border));
    if (node.notation != said.notation) add("notation", std::to_string(node.notation));
    if (node.classed != said.classed) add("classed", flag(node.classed));
    if (node.link != said.link) add("href", node.link);
    const Table defaults;
    const Table& table = node.table;
    if (table.align != defaults.align) add("align", table.align);
    if (table.gaps != defaults.gaps) add("gaps", words(table.gaps));
    if (table.verticals != defaults.verticals) add("verticals", words(table.verticals));
    if (table.horizontals != defaults.horizontals) add("horizontals", words(table.horizontals));
    if (table.leading != defaults.leading) add("leading", words(table.leading));
    if (table.stretch != defaults.stretch) add("stretch", number(table.stretch));
    if (table.cells != defaults.cells) add("cells", table.cells ? std::string(style_names[static_cast<std::size_t>(*table.cells)]) : "none");
    if (table.pairs != defaults.pairs) add("pairs", flag(table.pairs));
    if (table.centred != defaults.centred) add("centred", flag(table.centred));
    if (table.baseline != defaults.baseline) add("baseline", number(table.baseline));
    if (table.skip != defaults.skip) add("skip", number(table.skip));
}

// The data-math-* attributes on `carrier` over what it implies; a value that does not read is refused.
std::optional<std::string> apply(const Element& carrier, Node& node) {
    const auto boolean = [](const std::string& value) -> std::optional<bool> {
        if (value == "true") return true;
        if (value == "false") return false;
        return std::nullopt;
    };
    for (const auto& [key, value] : carrier.attributes) {
        if (!key.starts_with(prefix)) continue;
        const std::string_view field = std::string_view(key).substr(prefix.size());
        bool read = true;
        const auto set_flag = [&](bool& target) {
            const auto parsed = boolean(value);
            read = parsed.has_value();
            if (parsed) target = *parsed;
        };
        const auto set_number = [&](float& target) {
            const auto parsed = parse_number(value);
            read = parsed.has_value();
            if (parsed) target = *parsed;
        };
        const auto set_numbers = [&](std::vector<float>& target) {
            target.clear();
            for (const auto word : split(value)) {
                const auto parsed = parse_number(word);
                if (!parsed) read = false;
                else target.push_back(*parsed);
            }
        };
        const auto set_lines = [&](std::vector<Line>& target) {
            target.clear();
            for (const auto word : split(value)) {
                const auto index = index_of(line_names, word);
                if (!index) read = false;
                else target.push_back(static_cast<Line>(*index));
            }
        };
        const auto set_style = [&](std::optional<Style>& target) {
            if (value == "none") return void(target.reset());
            const auto index = index_of(style_names, value);
            read = index.has_value();
            if (index) target = static_cast<Style>(*index);
        };
        const auto set_colour = [&](std::uint32_t& target) {
            const auto parsed = colour_of(value);
            read = parsed.has_value();
            if (parsed) target = *parsed;
        };
        if (field == "kind" || field == "mark" || field == "tag" || field == "none") continue;  // structure, read by the walk
        else if (field == "class") {
            const auto index = index_of(class_names, value);
            read = index.has_value();
            if (index) node.atom = static_cast<AtomClass>(*index);
        } else if (field == "limits") set_flag(node.limits);
        else if (field == "grows") set_flag(node.grows);
        else if (field == "upright") set_flag(node.upright);
        else if (field == "text") set_flag(node.in_text);
        else if (field == "space") set_number(node.space);
        else if (field == "style") set_style(node.style);
        else if (field == "height") set_number(node.height);
        else if (field == "raise") set_number(node.raise);
        else if (field == "thickness") {
            if (value == "none") node.thickness.reset();
            else {
                float thickness = 0;
                set_number(thickness);
                node.thickness = thickness;
            }
        } else if (field == "scale") set_number(node.scale);
        else if (field == "color") set_colour(node.color);
        else if (field == "border") set_colour(node.border);
        else if (field == "notation") {
            unsigned bits = 0;
            read = std::from_chars(value.data(), value.data() + value.size(), bits).ec == std::errc{} && bits < 256;
            if (read) node.notation = static_cast<std::uint8_t>(bits);
        } else if (field == "classed") set_flag(node.classed);
        else if (field == "href") node.link = value;
        else if (field == "align") node.table.align = value;
        else if (field == "gaps") set_numbers(node.table.gaps);
        else if (field == "verticals") set_lines(node.table.verticals);
        else if (field == "horizontals") set_lines(node.table.horizontals);
        else if (field == "leading") set_numbers(node.table.leading);
        else if (field == "stretch") set_number(node.table.stretch);
        else if (field == "cells") set_style(node.table.cells);
        else if (field == "pairs") set_flag(node.table.pairs);
        else if (field == "centred") set_flag(node.table.centred);
        else if (field == "baseline") set_number(node.table.baseline);
        else if (field == "skip") set_number(node.table.skip);
        else return std::format("{}: an attribute this reader does not know", key);
        if (!read) return std::format("{}=\"{}\": not a value it takes", key, value);
    }
    return std::nullopt;
}

// ---- writing ------------------------------------------------------------------------------------------------------

class Writer {
public:
    explicit Writer(const Formula& formula) : formula_(formula) {}

    Element element(std::uint32_t index) const {
        if (index == no_node) return Element{.name = "mrow", .attributes = {{"data-math-none", ""}}};
        const Node& node = formula_.nodes[index];
        const auto child = [&](std::size_t at) { return at < node.children.size() ? node.children[at] : no_node; };
        Element out;
        switch (node.kind) {
            case Kind::row: {
                out.name = "mrow";
                for (const auto item : node.children) out.children.push_back(element(item));
                return finish(std::move(out), node);
            }
            case Kind::atom: {
                out.name = node.in_text ? "mtext" : name_of_atom(node.text);
                out.text = utf8(node.text);
                // A letter as it is (upright, or one italic would change: \Alpha's A) says so; an italic one is italic already.
                if (out.name == "mi" && node.text.size() == 1 && (node.upright || tables::italic(node.text[0]) != node.text[0]))
                    out.attributes.emplace_back("mathvariant", "normal");
                return finish(std::move(out), node);
            }
            case Kind::space: {
                out.name = "mspace";
                if (node.space >= 0) out.attributes.emplace_back("width", number(node.space) + "em");
                return finish(std::move(out), node);
            }
            case Kind::rule: {
                out.name = "mspace";
                out.attributes.emplace_back("data-math-kind", "rule");
                out.attributes.emplace_back("width", number(node.space) + "em");
                out.attributes.emplace_back("height", number(node.height) + "em");
                out.attributes.emplace_back("mathbackground", "currentcolor");
                return finish(std::move(out), node);
            }
            case Kind::fraction: {
                out.name = "mfrac";
                if (node.thickness) out.attributes.emplace_back("linethickness", *node.thickness == 0 ? "0" : number(*node.thickness) + "em");
                write_style(out, node.style);
                out.children = {element(child(0)), element(child(1))};
                out = finish(std::move(out), node);
                if (node.text.size() != 2) return out;
                // \binom's: the delimiters around it, as a fence would be written.
                Element around{.name = "mrow", .attributes = {{"data-math-kind", "fraction"}}};
                if (node.text[0] != 0) around.children.push_back(fence(node.text[0]));
                around.children.push_back(std::move(out));
                if (node.text[1] != 0) around.children.push_back(fence(node.text[1]));
                if (node.text[0] == 0) around.attributes.emplace_back("data-math-open", "none");
                if (node.text[1] == 0) around.attributes.emplace_back("data-math-close", "none");
                return around;
            }
            case Kind::scripts: {
                out.name = child(1) != no_node && child(2) != no_node ? "msubsup" : child(2) != no_node ? "msup" : "msub";
                out.children.push_back(element(child(0)));
                if (child(1) != no_node || child(2) == no_node) out.children.push_back(element(child(1)));
                if (child(2) != no_node) out.children.push_back(element(child(2)));
                return finish(std::move(out), node);
            }
            case Kind::radical: {
                out.name = child(1) == no_node ? "msqrt" : "mroot";
                out.children.push_back(element(child(0)));
                if (child(1) != no_node) out.children.push_back(element(child(1)));
                return finish(std::move(out), node);
            }
            case Kind::fenced: {
                out.name = "mrow";
                out.attributes.emplace_back("data-math-kind", "fenced");
                for (std::size_t at = 0; at < node.children.size(); ++at) {
                    out.children.push_back(fence(at < node.text.size() ? node.text[at] : 0, at > 0));
                    out.children.push_back(element(node.children[at]));
                }
                out.children.push_back(fence(node.children.size() < node.text.size() ? node.text[node.children.size()] : 0));
                return finish(std::move(out), node);
            }
            case Kind::operator_: {
                // The nucleus carries the operator; its scripts are the element around it.
                Element nucleus;
                if (child(2) != no_node) {
                    nucleus.name = "mrow";
                    nucleus.attributes.emplace_back("data-math-kind", "operator");
                    nucleus.children.push_back(element(child(2)));
                } else if (!node.text.empty() && std::ranges::all_of(node.text, letter)) {
                    nucleus.name = "mi";
                    nucleus.text = utf8(node.text);
                    nucleus.attributes.emplace_back("data-math-kind", "operator");
                } else {
                    nucleus.name = "mo";
                    nucleus.text = utf8(node.text);
                    const tables::Operator* known = node.text.size() == 1 ? tables::large_operator_of(node.text[0]) : nullptr;
                    if (node.grows != (known != nullptr && known->grows)) nucleus.attributes.emplace_back("largeop", flag(node.grows));
                    if (node.limits != (known != nullptr && known->limits)) nucleus.attributes.emplace_back("movablelimits", flag(node.limits));
                    if (kind_of(nucleus) != Kind::operator_) nucleus.attributes.emplace_back("largeop", flag(node.grows));
                }
                nucleus = finish(std::move(nucleus), node);
                if (child(0) == no_node && child(1) == no_node) return nucleus;
                const bool limits = node.limits;
                out.name = child(0) != no_node && child(1) != no_node ? (limits ? "munderover" : "msubsup")
                           : child(1) != no_node                     ? (limits ? "mover" : "msup")
                                                                       : (limits ? "munder" : "msub");
                out.children.push_back(std::move(nucleus));
                if (child(0) != no_node) out.children.push_back(element(child(0)));
                if (child(1) != no_node) out.children.push_back(element(child(1)));
                return out;
            }
            case Kind::accent: {
                const bool below = node.notation == 1;
                out.name = below ? "munder" : "mover";
                out.attributes.emplace_back(below ? "accentunder" : "accent", "true");
                std::u32string shown = node.text;
                if (shown.size() == 1) shown[0] = shown_mark(shown[0], below);
                out.children = {element(child(0)), Element{.name = "mo", .text = utf8(shown)}};
                return finish(std::move(out), node);
            }
            case Kind::matrix: return table(node);
            case Kind::group: {
                out.name = "mstyle";
                write_style(out, node.style);
                if (node.color != 0) out.attributes.emplace_back("mathcolor", colour_text(node.color));
                if (node.scale != 1) out.attributes.emplace_back("mathsize", number(node.scale) + "em");
                if (!node.link.empty()) out.attributes.emplace_back("href", node.link);
                out.children.push_back(element(child(0)));
                return finish(std::move(out), node);
            }
            case Kind::enclose: {
                out.name = "menclose";
                std::string notation;
                for (const auto& [bit, word] : notation_words)
                    if (node.notation & bit) notation += (notation.empty() ? "" : " ") + std::string(word);
                if (!notation.empty()) out.attributes.emplace_back("notation", notation);
                if (node.notation & Notation::background) out.attributes.emplace_back("mathbackground", colour_text(node.color));
                out.children.push_back(element(child(0)));
                return finish(std::move(out), node);
            }
            case Kind::adjust: {
                const bool hidden_only = node.notation == Adjustment::hidden && node.raise == 0;
                out.name = hidden_only ? "mphantom" : "mpadded";
                if (!hidden_only) {
                    if (node.notation & Adjustment::no_width) out.attributes.emplace_back("width", "0");
                    if (node.notation & Adjustment::no_height) out.attributes.emplace_back("height", "0");
                    if (node.notation & Adjustment::no_depth) out.attributes.emplace_back("depth", "0");
                    if (node.raise != 0) out.attributes.emplace_back("voffset", number(node.raise) + "em");
                }
                out.children.push_back(element(child(0)));
                return finish(std::move(out), node);
            }
            case Kind::stack: return stack(node);
            case Kind::choice: {
                out.name = "mrow";
                out.attributes.emplace_back("data-math-kind", "choice");
                for (const auto item : node.children) out.children.push_back(element(item));
                return finish(std::move(out), node);
            }
        }
        return out;
    }

private:
    static std::string name_of_atom(const std::u32string& text) {
        if (!text.empty() && std::ranges::all_of(text, [](char32_t code) { return digit(code) || code == U'.'; }) &&
            std::ranges::any_of(text, digit))
            return "mn";
        if (!text.empty() && std::ranges::all_of(text, letter)) return "mi";
        return "mo";
    }
    // A delimiter as a stretchy operator (empty: none).
    static Element fence(char32_t code, bool middle = false) {
        Element out{.name = "mo", .text = code == 0 ? std::string() : utf8(std::u32string(1, code))};
        if (!middle) out.attributes.emplace_back("fence", "true");
        out.attributes.emplace_back("stretchy", "true");
        return out;
    }
    // The node's kind where its element says another, then what else the element does not say.
    static Element finish(Element carrier, const Node& node) {
        const auto kind = kind_of(carrier);
        if (kind != node.kind) carrier.attributes.emplace_back("data-math-kind", std::string(kind_names[static_cast<std::size_t>(node.kind)]));
        for (const auto& [key, value] : node.attributes) carrier.attributes.emplace_back(key, value);
        annotate(carrier, node, implied(carrier, node.kind));
        return carrier;
    }

    Element table(const Node& node) const {
        Element out{.name = "mtable"};
        const std::size_t columns = std::max<std::size_t>(node.columns, 1);
        const std::size_t count = node.children.size();
        const std::size_t rows = node.table.tagged ? count / (columns + 1) : count / columns;
        const std::size_t cells = rows * columns;
        for (std::size_t row = 0; row < rows; ++row) {
            Element line{.name = "mtr"};
            for (std::size_t column = 0; column < columns; ++column) line.children.push_back(cell(node.children[row * columns + column], false));
            if (node.table.tagged) line.children.push_back(cell(node.children[cells + row], true));
            out.children.push_back(std::move(line));
        }
        return finish(std::move(out), node);
    }
    Element cell(std::uint32_t index, bool tag) const {
        Element out{.name = "mtd"};
        if (tag) out.attributes.emplace_back("data-math-tag", "");
        if (index != no_node) out.children.push_back(element(index));
        return out;
    }

    // A stack: its body with its marks over and under (or its own mark alone, an arrow), then its labels around.
    Element stack(const Node& node) const {
        const auto child = [&](std::size_t at) { return at < node.children.size() ? node.children[at] : no_node; };
        const char32_t own = node.text.size() > 0 ? node.text[0] : 0, over = node.text.size() > 1 ? node.text[1] : 0,
                       under = node.text.size() > 2 ? node.text[2] : 0;
        const auto mark = [](char32_t code, std::optional<bool> below = std::nullopt) {
            return Element{.name = "mo", .attributes = {{"stretchy", "true"}}, .text = utf8(std::u32string(1, below ? shown_mark(code, *below) : code))};
        };
        Element core;
        if (child(0) == no_node) {
            core = mark(own);
            core.attributes.emplace_back("data-math-mark", "");
        } else if (over != 0 || under != 0) {
            core.name = over != 0 && under != 0 ? "munderover" : over != 0 ? "mover" : "munder";
            core.attributes.emplace_back("data-math-mark", "");
            core.children.push_back(element(child(0)));
            if (under != 0) core.children.push_back(mark(under, true));
            if (over != 0) core.children.push_back(mark(over, false));
        } else {
            core = Element{.name = "mrow", .children = {element(child(0))}};
            core.attributes.emplace_back("data-math-mark", "");
        }
        if (child(1) == no_node && child(2) == no_node) {
            core.attributes.emplace_back("data-math-kind", "stack");
            return finish_stack(std::move(core), node);
        }
        Element out;
        out.name = child(1) != no_node && child(2) != no_node ? "munderover" : child(1) != no_node ? "mover" : "munder";
        out.attributes.emplace_back("data-math-kind", "stack");
        out.children.push_back(std::move(core));
        if (child(2) != no_node) out.children.push_back(element(child(2)));
        if (child(1) != no_node) out.children.push_back(element(child(1)));
        return finish_stack(std::move(out), node);
    }
    static Element finish_stack(Element carrier, const Node& node) {
        for (const auto& [key, value] : node.attributes) carrier.attributes.emplace_back(key, value);
        annotate(carrier, node, implied(carrier, Kind::stack));
        return carrier;
    }

    const Formula& formula_;
};

void escape(std::string& out, std::string_view text, bool attribute) {
    for (const char character : text) {
        switch (character) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += attribute ? "&quot;" : "\""; break;
            default: out += character;
        }
    }
}

void serialise(std::string& out, const Element& element) {
    out += '<';
    out += element.name;
    for (const auto& [key, value] : element.attributes) {
        out += ' ';
        out += key;
        out += "=\"";
        escape(out, value, true);
        out += '"';
    }
    if (element.text.empty() && element.children.empty()) {
        out += "/>";
        return;
    }
    out += '>';
    escape(out, element.text, false);
    for (const auto& child : element.children) serialise(out, child);
    out += "</";
    out += element.name;
    out += '>';
}

// ---- reading ------------------------------------------------------------------------------------------------------

class Reader {
public:
    std::expected<Formula, ParseError> read(const Element& math) {
        std::vector<const Element*> top;
        for (const auto& child : math.children) top.push_back(&child);
        if (top.size() == 1 && local(top.front()->name) == "semantics") {
            const Element& semantics = *top.front();
            top.clear();
            for (const auto& child : semantics.children) {
                const std::string_view name = local(child.name);
                if (name == "annotation" || name == "annotation-xml") {
                    if (is(child, "encoding", tex_encoding)) out_.source = child.text;
                } else if (top.empty()) {
                    top.push_back(&child);
                }
            }
        }
        Result root = row_of(top);
        if (!root) return std::unexpected(root.error());
        if (*root == no_node) return fail(math.offset, "the formula is empty", "put its content in <math>: <math><mi>x</mi></math>");
        out_.root = *root;
        out_.renumber();
        return std::move(out_);
    }

private:
    using Result = std::expected<std::uint32_t, ParseError>;

    static std::unexpected<ParseError> fail(std::size_t at, std::string what, std::string way) {
        return std::unexpected(ParseError{at, std::move(what), std::move(way)});
    }

    std::uint32_t add(Node node) {
        out_.nodes.push_back(std::move(node));
        return static_cast<std::uint32_t>(out_.nodes.size() - 1);
    }

    // A node from its carrier: what the element implies, then its data-math-* attributes.
    std::expected<Node, ParseError> made(const Element& carrier, Kind kind) {
        Node node = implied(carrier, kind);
        if (const auto refused = apply(carrier, node)) return fail(carrier.offset, *refused, "write it as this reader's writer does (to_mathml), or leave it out");
        return node;
    }

    // Elements as one: one element itself, none or several a row of them.
    Result row_of(const std::vector<const Element*>& items) {
        if (items.size() == 1) return node(*items.front());
        Node row;
        row.kind = Kind::row;
        const std::uint32_t index = add(std::move(row));
        std::vector<std::uint32_t> children;
        for (const Element* item : items) {
            if (invisible(*item)) continue;
            auto child = node(*item);
            if (!child) return child;
            children.push_back(*child);
        }
        out_.nodes[index].children = std::move(children);
        return index;
    }
    Result body_of(const Element& element) {
        std::vector<const Element*> items;
        for (const auto& child : element.children) items.push_back(&child);
        if (items.empty()) {
            Node row;
            row.kind = Kind::row;
            return add(std::move(row));
        }
        return row_of(items);
    }
    // MathML's invisible operators (function application, invisible times, separator, plus): no glyph to set.
    static bool invisible(const Element& element) {
        if (local(element.name) != "mo" || element.attribute("data-math-kind")) return false;
        const std::u32string text = decoded(element.text);
        return text.size() == 1 && text[0] >= 0x2061 && text[0] <= 0x2064;
    }
    Result node(const Element& element) {
        if (element.attribute("data-math-none")) return no_node;
        const std::string_view name = local(element.name);
        if (name == "semantics" || name == "maction") {
            if (element.children.empty()) return fail(element.offset, std::format("<{}> with nothing in it", name), "give it the content it presents");
            return node(element.children.front());
        }
        const auto kind = kind_of(element);
        if (!kind)
            return fail(element.offset, std::format("<{}>: not MathML Core this reader sets", element.name),
                        element.attribute("data-math-kind") ? "a data-math-kind is one of row, atom, fraction, scripts, radical, fenced, operator, accent, table, space, group, enclose, adjust, stack, rule, choice"
                                                            : "write it with MathML Core's elements (mi mn mo mtext mspace mrow mfrac msqrt mroot msub msup msubsup munder mover munderover mstyle mpadded mphantom mtable)");
        const auto wrong = [&](std::string_view expected) {
            return fail(element.offset, std::format("<{}> with {} children", element.name, element.children.size()), std::format("give it {}", expected));
        };
        switch (*kind) {
            case Kind::row: {
                if (name == "merror") return group(element);
                auto node = made(element, Kind::row);
                if (!node) return std::unexpected(node.error());
                const std::uint32_t index = add(std::move(*node));
                std::vector<std::uint32_t> children;
                for (const auto& child : element.children) {
                    if (invisible(child)) continue;
                    auto read = this->node(child);
                    if (!read) return read;
                    children.push_back(*read);
                }
                out_.nodes[index].children = std::move(children);
                return index;
            }
            case Kind::atom: case Kind::space: case Kind::rule: {
                auto node = made(element, *kind);
                if (!node) return std::unexpected(node.error());
                if (*kind == Kind::atom && name == "ms") node->text = U"\"" + node->text + U"\"";
                return add(std::move(*node));
            }
            case Kind::fraction: {
                const Element* fraction = &element;
                char32_t open = 0, close = 0;
                bool delimited = false;
                if (name != "mfrac") {
                    // \binom's: an mrow of the fraction between its delimiters.
                    const auto found = std::ranges::find_if(element.children, [](const Element& child) { return local(child.name) == "mfrac"; });
                    if (found == element.children.end()) return fail(element.offset, "a delimited fraction without its <mfrac>", "put the <mfrac> between its delimiters");
                    fraction = &*found;
                    delimited = true;
                    const auto at = static_cast<std::size_t>(found - element.children.begin());
                    const auto code = [](const Element& mo) { const auto text = decoded(mo.text); return text.empty() ? char32_t{0} : text[0]; };
                    if (!is(element, "data-math-open", "none") && at > 0) open = code(element.children[at - 1]);
                    if (!is(element, "data-math-close", "none") && at + 1 < element.children.size()) close = code(element.children[at + 1]);
                }
                if (fraction->children.size() != 2) return fail(fraction->offset, std::format("<mfrac> with {} children", fraction->children.size()), "give it two: the numerator and the denominator");
                auto node = made(*fraction, Kind::fraction);
                if (!node) return std::unexpected(node.error());
                if (delimited) node->text = {open, close};
                const std::uint32_t index = add(std::move(*node));
                return children(index, *fraction, {0, 1});
            }
            case Kind::scripts: {
                if (name == "mmultiscripts") return multiscripts(element);
                const std::size_t expected = name == "msubsup" ? 3 : 2;
                if (element.children.size() != expected) return wrong(expected == 3 ? "three: the base, the subscript, the superscript" : "two: the base and its script");
                auto node = made(element, Kind::scripts);
                if (!node) return std::unexpected(node.error());
                node->children = {no_node, no_node, no_node};
                const std::uint32_t index = add(std::move(*node));
                const auto base = this->node(element.children[0]);
                if (!base) return base;
                out_.nodes[index].children[0] = *base;
                for (std::size_t at = 1; at < element.children.size(); ++at) {
                    const auto script = this->node(element.children[at]);
                    if (!script) return script;
                    const bool superscript = name == "msup" || (name == "msubsup" && at == 2);
                    out_.nodes[index].children[superscript ? 2 : 1] = *script;
                }
                return index;
            }
            case Kind::radical: {
                if (name == "mroot" && element.children.size() != 2) return wrong("two: the radicand and the index");
                auto node = made(element, Kind::radical);
                if (!node) return std::unexpected(node.error());
                node->children = {no_node, no_node};
                const std::uint32_t index = add(std::move(*node));
                const auto body = name == "mroot" ? this->node(element.children[0]) : body_of(element);
                if (!body) return body;
                out_.nodes[index].children[0] = *body;
                if (name == "mroot") {
                    const auto degree = this->node(element.children[1]);
                    if (!degree) return degree;
                    out_.nodes[index].children[1] = *degree;
                }
                return index;
            }
            case Kind::fenced: return fenced(element);
            case Kind::operator_: return operator_(element);
            case Kind::accent: {
                if (element.children.size() != 2) return wrong("two: the base and its accent");
                auto node = made(element, Kind::accent);
                if (!node) return std::unexpected(node.error());
                node->text = decoded(element.children[1].text);
                if (node->text.size() != 1) return fail(element.children[1].offset, "an accent that is not one character", "give the accent's <mo> one character");
                node->text[0] = held_mark(node->text[0], node->notation == 1);
                const std::uint32_t index = add(std::move(*node));
                return children(index, element, {0});
            }
            case Kind::matrix: return table(element);
            case Kind::group: return group(element);
            case Kind::enclose: case Kind::adjust: {
                auto node = made(element, *kind);
                if (!node) return std::unexpected(node.error());
                node->children = {no_node};
                const std::uint32_t index = add(std::move(*node));
                const auto body = body_of(element);
                if (!body) return body;
                out_.nodes[index].children[0] = *body;
                return index;
            }
            case Kind::stack: return stack(element);
            case Kind::choice: {
                if (element.children.size() != 4) return wrong("four: the display, text, script and scriptscript forms");
                auto node = made(element, Kind::choice);
                if (!node) return std::unexpected(node.error());
                const std::uint32_t index = add(std::move(*node));
                return children(index, element, {0, 1, 2, 3});
            }
        }
        return fail(element.offset, "an element this reader cannot place", "write it with MathML Core's elements");
    }

    // The children of `element` at `places`, as the node's, in order.
    Result children(std::uint32_t index, const Element& element, std::initializer_list<std::size_t> places) {
        std::vector<std::uint32_t> read;
        for (const std::size_t at : places) {
            auto child = node(element.children[at]);
            if (!child) return child;
            read.push_back(*child);
        }
        out_.nodes[index].children = std::move(read);
        return index;
    }

    Result group(const Element& element) {
        auto node = made(element, Kind::group);
        if (!node) return std::unexpected(node.error());
        node->children = {no_node};
        const std::uint32_t index = add(std::move(*node));
        const auto body = body_of(element);
        if (!body) return body;
        out_.nodes[index].children[0] = *body;
        return index;
    }

    // A fence: its delimiters and bodies in turn (an mrow written so, or MathML 3's <mfenced>).
    Result fenced(const Element& element) {
        auto node = made(element, Kind::fenced);
        if (!node) return std::unexpected(node.error());
        const std::uint32_t index = add(std::move(*node));
        std::u32string delimiters;
        std::vector<std::uint32_t> bodies;
        if (local(element.name) == "mfenced") {
            const auto said = [&](std::string_view key, std::u32string_view otherwise) {
                const std::string* value = element.attribute(key);
                return value ? decoded(*value) : std::u32string(otherwise);
            };
            const std::u32string open = said("open", U"("), close = said("close", U")"), separators = said("separators", U",");
            delimiters += open.empty() ? char32_t{0} : open[0];
            for (std::size_t at = 0; at < element.children.size(); ++at) {
                auto body = this->node(element.children[at]);
                if (!body) return body;
                bodies.push_back(*body);
                if (at + 1 < element.children.size()) delimiters += separators.empty() ? char32_t{0} : separators[std::min(at, separators.size() - 1)];
            }
            delimiters += close.empty() ? char32_t{0} : close[0];
            if (bodies.empty()) {
                Node row;
                row.kind = Kind::row;
                bodies.push_back(add(std::move(row)));
            }
        } else {
            const std::size_t count = element.children.size();
            if (count < 3 || count % 2 == 0)
                return fail(element.offset, std::format("a fence of {} elements", count), "write its delimiters and bodies in turn: <mo>(</mo> body <mo>|</mo> body <mo>)</mo>");
            for (std::size_t at = 0; at < count; ++at) {
                const Element& item = element.children[at];
                if (at % 2 == 0) {
                    if (local(item.name) != "mo") return fail(item.offset, "a fence's delimiter that is not an <mo>", "write each delimiter as an <mo> (empty: none)");
                    const auto text = decoded(item.text);
                    delimiters += text.empty() ? char32_t{0} : text[0];
                } else {
                    auto body = this->node(item);
                    if (!body) return body;
                    bodies.push_back(*body);
                }
            }
        }
        out_.nodes[index].text = std::move(delimiters);
        out_.nodes[index].children = std::move(bodies);
        return index;
    }

    // An operator: its nucleus (a large operator's <mo>, a name's <mi>, an mrow of a name made of nodes), and the
    // scripts of the element around it.
    Result operator_(const Element& element) {
        const std::string_view name = local(element.name);
        const bool around = scripted(name);
        const Element& nucleus = around ? element.children.front() : element;
        if (around && element.children.size() != (name == "msubsup" || name == "munderover" ? 3u : 2u))
            return fail(element.offset, std::format("<{}> with {} children", element.name, element.children.size()), "give it its base and its scripts");
        auto node = made(nucleus, Kind::operator_);
        if (!node) return std::unexpected(node.error());
        node->children = {no_node, no_node, no_node};
        const bool named = !token(local(nucleus.name));
        if (named) node->text.clear();
        const std::uint32_t index = add(std::move(*node));
        if (named) {
            const auto inside = body_of(nucleus);
            if (!inside) return inside;
            out_.nodes[index].children[2] = *inside;
        }
        if (!around) return index;
        for (std::size_t at = 1; at < element.children.size(); ++at) {
            auto script = this->node(element.children[at]);
            if (!script) return script;
            const bool upper = name == "msup" || name == "mover" || ((name == "msubsup" || name == "munderover") && at == 2);
            out_.nodes[index].children[upper ? 1 : 0] = *script;
        }
        return index;
    }

    Result table(const Element& element) {
        auto node = made(element, Kind::matrix);
        if (!node) return std::unexpected(node.error());
        const std::uint32_t index = add(std::move(*node));
        std::vector<std::vector<const Element*>> rows;
        std::vector<const Element*> tags;
        bool tagged = false;
        for (const auto& row : element.children) {
            const std::string_view row_name = local(row.name);
            if (row_name != "mtr" && row_name != "mlabeledtr") return fail(row.offset, std::format("<{}> in a table", row.name), "put a table's rows in <mtr>");
            std::vector<const Element*> cells;
            const Element* tag = nullptr;
            for (std::size_t at = 0; at < row.children.size(); ++at) {
                const Element& cell = row.children[at];
                if (local(cell.name) != "mtd") return fail(cell.offset, std::format("<{}> in a table's row", cell.name), "put each cell in <mtd>");
                if (cell.attribute("data-math-tag") || (row_name == "mlabeledtr" && at == 0)) tag = &cell, tagged = true;
                else cells.push_back(&cell);
            }
            rows.push_back(std::move(cells));
            tags.push_back(tag);
        }
        std::size_t columns = 0;
        for (const auto& row : rows) columns = std::max(columns, row.size());
        std::vector<std::uint32_t> children;
        for (const auto& row : rows)
            for (std::size_t column = 0; column < columns; ++column) {
                auto cell = column < row.size() ? body_of(*row[column]) : body_of(Element{.name = "mtd"});
                if (!cell) return cell;
                children.push_back(*cell);
            }
        if (tagged)
            for (const Element* tag : tags) {
                if (tag == nullptr || tag->children.empty()) {
                    children.push_back(no_node);
                    continue;
                }
                auto read = body_of(*tag);
                if (!read) return read;
                children.push_back(*read);
            }
        out_.nodes[index].children = std::move(children);
        out_.nodes[index].columns = static_cast<std::uint16_t>(std::max<std::size_t>(columns, 1));
        out_.nodes[index].table.tagged = tagged;
        return index;
    }

    // A stack: labels around the core (where the core is the element's base), the core a body with its marks or a
    // mark alone.
    Result stack(const Element& element) {
        const std::string_view name = local(element.name);
        const bool core_itself = element.attribute("data-math-mark") != nullptr || !scripted(name);
        const Element* core = &element;
        if (!core_itself) {
            if (element.children.empty()) return fail(element.offset, "a stack with nothing in it", "give it its body and its labels");
            core = &element.children.front();
        }
        auto node = made(element, Kind::stack);
        if (!node) return std::unexpected(node.error());
        node->children = {no_node, no_node, no_node};
        node->text = {0, 0, 0};
        const std::uint32_t index = add(std::move(*node));
        // The core.
        const std::string_view core_name = local(core->name);
        const auto code = [](const Element& mo) { const auto text = decoded(mo.text); return text.empty() ? char32_t{0} : text[0]; };
        if (core_name == "mo" && (core->attribute("data-math-mark") || core_itself)) {
            out_.nodes[index].text[0] = code(*core);
        } else if (core->attribute("data-math-mark") && scripted(core_name)) {
            const std::size_t expected = core_name == "munderover" ? 3 : 2;
            if (core->children.size() != expected) return fail(core->offset, "a stack's marks without their body", "give the marked body and its marks");
            auto body = this->node(core->children[0]);
            if (!body) return body;
            out_.nodes[index].children[0] = *body;
            if (core_name == "munder" || core_name == "munderover") out_.nodes[index].text[2] = held_mark(code(core->children[1]), true);
            if (core_name == "mover") out_.nodes[index].text[1] = held_mark(code(core->children[1]), false);
            if (core_name == "munderover") out_.nodes[index].text[1] = held_mark(code(core->children[2]), false);
        } else if (core_name == "mrow" && core->attribute("data-math-mark")) {
            auto body = body_of(*core);
            if (!body) return body;
            out_.nodes[index].children[0] = *body;
        } else {
            auto body = this->node(*core);
            if (!body) return body;
            out_.nodes[index].children[0] = *body;
        }
        if (core_itself) return index;
        // The labels: under and over, as the element has them.
        for (std::size_t at = 1; at < element.children.size(); ++at) {
            auto label = this->node(element.children[at]);
            if (!label) return label;
            const bool upper = name == "mover" || (name == "munderover" && at == 2);
            out_.nodes[index].children[upper ? 1 : 2] = *label;
        }
        return index;
    }

    // MathML's scripts before and after a base: the ones before on an empty base first (TeX's {}_a^b x).
    Result multiscripts(const Element& element) {
        if (element.children.empty()) return fail(element.offset, "<mmultiscripts> with nothing in it", "give it its base and its scripts");
        std::vector<const Element*> after, before;
        bool prescripts = false;
        for (std::size_t at = 1; at < element.children.size(); ++at) {
            const Element& item = element.children[at];
            if (local(item.name) == "mprescripts") prescripts = true;
            else (prescripts ? before : after).push_back(&item);
        }
        const auto pair = [&](const std::vector<const Element*>& scripts, std::optional<std::uint32_t> base) -> Result {
            Node node;
            node.kind = Kind::scripts;
            node.children = {no_node, no_node, no_node};
            const std::uint32_t index = add(std::move(node));
            if (base) out_.nodes[index].children[0] = *base;
            else {
                Node empty;
                empty.kind = Kind::row;
                out_.nodes[index].children[0] = add(std::move(empty));
            }
            for (std::size_t at = 0; at < scripts.size() && at < 2; ++at) {
                if (local(scripts[at]->name) == "none") continue;
                auto script = this->node(*scripts[at]);
                if (!script) return script;
                out_.nodes[index].children[at == 0 ? 1 : 2] = *script;
            }
            return index;
        };
        Node row;
        row.kind = Kind::row;
        const std::uint32_t index = add(std::move(row));
        std::vector<std::uint32_t> items;
        if (!before.empty()) {
            auto prefix_scripts = pair(before, std::nullopt);
            if (!prefix_scripts) return prefix_scripts;
            items.push_back(*prefix_scripts);
        }
        auto base = node(element.children.front());
        if (!base) return base;
        auto main = pair(after, *base);
        if (!main) return main;
        items.push_back(*main);
        out_.nodes[index].children = std::move(items);
        return index;
    }

    Formula out_;
};

}  // namespace

std::string to_mathml(const Formula& formula, MathmlOptions options) {
    std::string out = std::format("<math xmlns=\"{}\" display=\"{}\">", namespace_uri, options.block ? "block" : "inline");
    const Element root = Writer(formula).element(formula.nodes.empty() ? no_node : formula.root);
    if (options.source && !formula.source.empty()) {
        out += "<semantics>";
        serialise(out, root);
        out += std::format("<annotation encoding=\"{}\">", tex_encoding);
        escape(out, formula.source, false);
        out += "</annotation></semantics>";
    } else {
        serialise(out, root);
    }
    out += "</math>";
    return out;
}

namespace mathml {

std::expected<Formula, ParseError> formula_of(const Element& math) { return Reader().read(math); }

}  // namespace mathml

}  // namespace mlibs::text::math
