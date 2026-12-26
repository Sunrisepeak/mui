// The style cascade: each element's declared values from its presentation attributes, the
// document's style sheets (a CSS subset: type, universal, id, class and attribute selectors,
// :first-child, the descendant, child and sibling combinators; specificity, then order) and its
// `style` attribute, `!important` above all; then the computed values, inherited where SVG says.
module mlibs.svg;

import std;
import mlibs.geom;
import mlibs.ascii;

namespace mlibs::svg {

namespace {

// --- selectors ---

struct AttributeTest {
    std::string name, value;
    char op = 0;  // 0: present; '=', '~', '|', '^', '$', '*'
};

struct Compound {
    std::string type;  // empty: any
    std::vector<std::string> ids, classes;
    std::vector<AttributeTest> attributes;
    bool first_child = false;
};

enum class Combinator : std::uint8_t { descendant, child, adjacent, sibling };

struct Selector {
    std::vector<Compound> parts;          // left to right
    std::vector<Combinator> combinators;  // between parts[i] and parts[i + 1]
    std::array<int, 3> specificity{};     // ids, classes and attributes, types
};

struct Declaration {
    std::string name, value;
    bool important = false;
};

struct Rule {
    std::vector<Selector> selectors;
    std::vector<Declaration> declarations;
};

bool name_letter(char letter) {
    return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_' ||
           static_cast<unsigned char>(letter) >= 0x80;
}

std::string take_name(std::string_view& text) {
    std::size_t at = 0;
    while (at < text.size() && name_letter(text[at]))
        ++at;
    std::string out(text.substr(0, at));
    text.remove_prefix(at);
    return out;
}

// One selector of a list; nothing for one this subset does not read (the rule is left out).
std::optional<Selector> parse_selector(std::string_view text) {
    Selector out;
    text = mlibs::ascii::trimmed(text, " \t\n\r\f");
    std::optional<Combinator> pending;
    while (!text.empty()) {
        Compound compound;
        bool any = false;
        if (text.front() == '*') {
            text.remove_prefix(1);
            any = true;
        } else if (name_letter(text.front())) {
            compound.type = take_name(text);
            any = true;
        }
        while (!text.empty() && !mlibs::ascii::space(text.front()) && text.front() != '>' &&
               text.front() != '+' && text.front() != '~') {
            const char kind = text.front();
            text.remove_prefix(1);
            if (kind == '#') {
                compound.ids.push_back(take_name(text));
            } else if (kind == '.') {
                compound.classes.push_back(take_name(text));
            } else if (kind == '[') {
                const std::size_t end = text.find(']');
                if (end == std::string_view::npos)
                    return std::nullopt;
                std::string_view inside = mlibs::ascii::trimmed(text.substr(0, end), " \t\n\r\f");
                text.remove_prefix(end + 1);
                AttributeTest test;
                std::size_t at = 0;
                while (at < inside.size() && (name_letter(inside[at]) || inside[at] == ':'))
                    ++at;
                test.name = std::string(inside.substr(0, at));
                inside = mlibs::ascii::trimmed(inside.substr(at), " \t\n\r\f");
                if (!inside.empty()) {
                    if (inside.front() == '=') {
                        test.op = '=';
                        inside.remove_prefix(1);
                    } else if (inside.size() >= 2 && inside[1] == '=' &&
                               std::string_view("~|^$*").contains(inside.front())) {
                        test.op = inside.front();
                        inside.remove_prefix(2);
                    } else {
                        return std::nullopt;
                    }
                    inside = mlibs::ascii::trimmed(inside, " \t\n\r\f");
                    if (!inside.empty() && (inside.front() == '"' || inside.front() == '\'') &&
                        inside.size() >= 2 && inside.back() == inside.front())
                        inside = inside.substr(1, inside.size() - 2);
                    test.value = std::string(inside);
                }
                compound.attributes.push_back(std::move(test));
            } else if (kind == ':') {
                if (!text.starts_with("first-child"))
                    return std::nullopt;  // other pseudo-classes and elements: not read
                text.remove_prefix(11);
                compound.first_child = true;
            } else {
                return std::nullopt;
            }
            any = true;
        }
        if (!any)
            return std::nullopt;
        if (pending)
            out.combinators.push_back(*pending);
        out.specificity[0] += static_cast<int>(compound.ids.size());
        out.specificity[1] += static_cast<int>(
            compound.classes.size() + compound.attributes.size() + (compound.first_child ? 1 : 0));
        out.specificity[2] += compound.type.empty() ? 0 : 1;
        out.parts.push_back(std::move(compound));
        // A combinator, or the end.
        const bool spaced = !text.empty() && mlibs::ascii::space(text.front());
        text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        if (text.empty())
            break;
        if (text.front() == '>' || text.front() == '+' || text.front() == '~') {
            pending = text.front() == '>'   ? Combinator::child
                      : text.front() == '+' ? Combinator::adjacent
                                            : Combinator::sibling;
            text.remove_prefix(1);
            text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        } else if (spaced) {
            pending = Combinator::descendant;
        } else {
            return std::nullopt;
        }
    }
    if (out.parts.empty() || out.combinators.size() + 1 != out.parts.size())
        return std::nullopt;
    return out;
}

std::vector<Declaration> parse_declarations(std::string_view text) {
    std::vector<Declaration> out;
    while (!text.empty()) {
        const std::size_t end = text.find(';');
        std::string_view one = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const std::size_t colon = one.find(':');
        if (colon == std::string_view::npos)
            continue;
        Declaration declaration;
        declaration.name = mlibs::ascii::lower(mlibs::ascii::trimmed(one.substr(0, colon), " \t\n\r\f"));
        std::string_view value = mlibs::ascii::trimmed(one.substr(colon + 1), " \t\n\r\f");
        if (const std::size_t bang = value.rfind('!');
            bang != std::string_view::npos &&
            mlibs::ascii::lower(mlibs::ascii::trimmed(value.substr(bang + 1), " \t\n\r\f")) == "important") {
            declaration.important = true;
            value = mlibs::ascii::trimmed(value.substr(0, bang), " \t\n\r\f");
        }
        declaration.value = std::string(value);
        if (!declaration.name.empty())
            out.push_back(std::move(declaration));
    }
    return out;
}

std::string without_comments(std::string_view text) {
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        if (text.substr(at).starts_with("/*")) {
            const std::size_t end = text.find("*/", at + 2);
            at = end == std::string_view::npos ? text.size() : end + 2;
            out += ' ';
            continue;
        }
        out += text[at++];
    }
    return out;
}

// A style sheet's rules; at-rules (@media, @import…) and selectors this subset does not read are
// left out, each said.
std::vector<Rule> parse_sheet(std::string_view written, std::vector<std::string>& said) {
    const std::string sheet = without_comments(written);
    std::string_view text = sheet;
    std::vector<Rule> out;
    while (true) {
        text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        if (text.empty())
            break;
        if (text.front() == '@') {
            const std::size_t semicolon = text.find(';'), brace = text.find('{');
            if (brace == std::string_view::npos ||
                (semicolon != std::string_view::npos && semicolon < brace)) {
                said.push_back(std::format("the at-rule \"{}\" is not read",
                                           mlibs::ascii::trimmed(text.substr(0, semicolon), " \t\n\r\f")));
                text = semicolon == std::string_view::npos ? std::string_view{}
                                                           : text.substr(semicolon + 1);
                continue;
            }
            int depth = 0;
            std::size_t at = brace;
            for (; at < text.size(); ++at) {
                if (text[at] == '{')
                    ++depth;
                else if (text[at] == '}' && --depth == 0)
                    break;
            }
            said.push_back(
                std::format("the at-rule \"{}\" is not read", mlibs::ascii::trimmed(text.substr(0, brace), " \t\n\r\f")));
            text = at >= text.size() ? std::string_view{} : text.substr(at + 1);
            continue;
        }
        const std::size_t open = text.find('{');
        if (open == std::string_view::npos)
            break;
        const std::size_t close = text.find('}', open);
        const std::string_view selectors = text.substr(0, open);
        const std::string_view body =
            text.substr(open + 1,
                        (close == std::string_view::npos ? text.size() : close) - open - 1);
        text = close == std::string_view::npos ? std::string_view{} : text.substr(close + 1);
        Rule rule;
        rule.declarations = parse_declarations(body);
        for (std::string_view list = selectors; !list.empty();) {
            const std::size_t comma = list.find(',');
            const std::string_view one = list.substr(0, comma);
            list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
            if (auto selector = parse_selector(one))
                rule.selectors.push_back(std::move(*selector));
            else
                said.push_back(std::format("the selector \"{}\" is not read", mlibs::ascii::trimmed(one, " \t\n\r\f")));
        }
        if (!rule.selectors.empty())
            out.push_back(std::move(rule));
    }
    return out;
}

// --- matching ---

std::vector<std::string_view> classes_of(const Element& element) {
    std::vector<std::string_view> out;
    std::string_view text = element.attribute("class").value_or("");
    while (!text.empty()) {
        text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        std::size_t at = 0;
        while (at < text.size() && !mlibs::ascii::space(text[at]))
            ++at;
        if (at > 0)
            out.push_back(text.substr(0, at));
        text.remove_prefix(at);
    }
    return out;
}

std::size_t previous_sibling(const Document& document, std::size_t at) {
    const std::size_t parent = document.elements[at].parent;
    if (parent == none)
        return none;
    const auto& siblings = document.elements[parent].children;
    const auto found = std::ranges::find(siblings, at);
    return found == siblings.begin() || found == siblings.end() ? none : *std::prev(found);
}

bool matches(const Document& document, std::size_t at, const Compound& compound) {
    const Element& element = document.elements[at];
    if (!compound.type.empty() && compound.type != element.name)
        return false;
    for (const auto& id : compound.ids)
        if (element.id != id)
            return false;
    if (!compound.classes.empty()) {
        const auto classes = classes_of(element);
        for (const auto& wanted : compound.classes)
            if (std::ranges::find(classes, std::string_view(wanted)) == classes.end())
                return false;
    }
    for (const auto& test : compound.attributes) {
        const auto value = element.attribute(test.name);
        if (!value)
            return false;
        const std::string_view written = *value, wanted = test.value;
        switch (test.op) {
            case 0:
                break;
            case '=':
                if (written != wanted)
                    return false;
                break;
            case '~':
                {
                    bool found = false;
                    for (std::string_view rest = written; !rest.empty() && !found;) {
                        rest = mlibs::ascii::trimmed(rest, " \t\n\r\f");
                        std::size_t end = 0;
                        while (end < rest.size() && !mlibs::ascii::space(rest[end]))
                            ++end;
                        found = rest.substr(0, end) == wanted;
                        rest.remove_prefix(end);
                    }
                    if (!found)
                        return false;
                    break;
                }
            case '|':
                if (written != wanted && !written.starts_with(std::string(wanted) + "-"))
                    return false;
                break;
            case '^':
                if (wanted.empty() || !written.starts_with(wanted))
                    return false;
                break;
            case '$':
                if (wanted.empty() || !written.ends_with(wanted))
                    return false;
                break;
            case '*':
                if (wanted.empty() || !written.contains(wanted))
                    return false;
                break;
            default:
                return false;
        }
    }
    if (compound.first_child && previous_sibling(document, at) != none)
        return false;
    return true;
}

// Whether parts[0 … last] match, the last on element `at` (right to left, the descendant and
// sibling combinators trying each candidate).
bool matches(const Document& document, std::size_t at, const Selector& selector, std::size_t last) {
    if (!matches(document, at, selector.parts[last]))
        return false;
    if (last == 0)
        return true;
    switch (selector.combinators[last - 1]) {
        case Combinator::child:
            {
                const std::size_t parent = document.elements[at].parent;
                return parent != none && matches(document, parent, selector, last - 1);
            }
        case Combinator::descendant:
            for (std::size_t up = document.elements[at].parent; up != none;
                 up = document.elements[up].parent)
                if (matches(document, up, selector, last - 1))
                    return true;
            return false;
        case Combinator::adjacent:
            {
                const std::size_t before = previous_sibling(document, at);
                return before != none && matches(document, before, selector, last - 1);
            }
        case Combinator::sibling:
            for (std::size_t before = previous_sibling(document, at); before != none;
                 before = previous_sibling(document, before))
                if (matches(document, before, selector, last - 1))
                    return true;
            return false;
    }
    return false;
}

// --- properties ---

struct Property {
    std::string_view name;
    bool inherited;
};

constexpr std::array<Property, 37> properties{{
    {"fill", true},
    {"fill-opacity", true},
    {"fill-rule", true},
    {"stroke", true},
    {"stroke-opacity", true},
    {"stroke-width", true},
    {"stroke-linecap", true},
    {"stroke-linejoin", true},
    {"stroke-miterlimit", true},
    {"stroke-dasharray", true},
    {"stroke-dashoffset", true},
    {"opacity", false},
    {"display", false},
    {"visibility", true},
    {"color", true},
    {"font-family", true},
    {"font-size", true},
    {"font-weight", true},
    {"font-style", true},
    {"text-anchor", true},
    {"clip-path", false},
    {"mask", false},
    {"filter", false},
    {"marker-start", true},
    {"marker-mid", true},
    {"marker-end", true},
    {"marker", true},
    {"stop-color", false},
    {"stop-opacity", false},
    {"overflow", false},
    {"clip-rule", true},
    {"paint-order", true},
    {"font", true},
    {"transform", false},  // the element's own (Element::transform), set here from CSS
    {"transform-origin", false},
    {"background-color", false},
    {"color-interpolation", true},
}};

const Property* property_of(std::string_view name) {
    for (const auto& property : properties)
        if (property.name == name)
            return &property;
    return nullptr;
}

// A declared value and where it ranks: !important, then its origin (presentation attribute 0,
// style sheet 1, the style attribute 2), then the selector's specificity, then its order.
struct Declared {
    bool set = false;
    std::string value;
    std::tuple<bool, int, std::array<int, 3>, std::size_t> rank{};
};

std::optional<std::string> url_id(std::string_view text) {
    text = mlibs::ascii::trimmed(text, " \t\n\r\f");
    if (!text.starts_with("url("))
        return std::nullopt;
    const std::size_t close = text.find(')');
    if (close == std::string_view::npos)
        return std::nullopt;
    std::string_view inside = mlibs::ascii::trimmed(text.substr(4, close - 4), " \t\n\r\f");
    if (inside.size() >= 2 && (inside.front() == '"' || inside.front() == '\'') &&
        inside.back() == inside.front())
        inside = inside.substr(1, inside.size() - 2);
    if (!inside.starts_with('#'))
        return std::nullopt;  // a reference to another document: not read
    return std::string(inside.substr(1));
}

class Computer {
public:
    // Reading: the styles of every element, problems said, CSS transforms set.
    explicit Computer(Document& document) : document_(document), writable_(&document) {}
    // Afterwards: a style computed again from the declarations kept, nothing said.
    explicit Computer(const Document& document) : document_(document) {}

    void run() {
        std::vector<std::string> said;
        std::vector<Rule> rules;
        for (std::size_t at = 0; at < document_.elements.size(); ++at) {
            const Element& element = document_.elements[at];
            if (element.kind != Kind::style)
                continue;
            if (const auto type = element.attribute("type");
                type && !type->empty() && mlibs::ascii::lower(mlibs::ascii::trimmed(*type, " \t\n\r\f")) != "text/css")
                continue;
            said.clear();
            for (auto& rule : parse_sheet(element.text, said))
                rules.push_back(std::move(rule));
            for (const auto& line : said)
                problem(at, line);
        }
        writable_->styles.assign(document_.elements.size(), Style{});
        writable_->declarations.assign(document_.elements.size(), {});
        for (std::size_t at = 0; at < document_.elements.size(); ++at)
            compute(at, rules);
    }

    // Element `at`'s style from its declarations kept, inheriting from `parent`.
    Style computed(std::size_t at, const Style& parent) {
        Style style;
        from_declarations(at, document_.declarations[at], parent, style);
        return style;
    }
private:
    void problem(std::size_t at, std::string message) {
        if (!writable_)
            return;
        writable_->problems.push_back(
            {document_.file, document_.elements[at].where,
             std::format("<{}>: {}", document_.elements[at].name, std::move(message))});
    }

    void declare(std::map<std::string, Declared>& declared, const std::string& name,
                 std::string value, std::tuple<bool, int, std::array<int, 3>, std::size_t> rank) {
        if (name == "marker") {  // the shorthand: all three
            for (const auto part : {"marker-start", "marker-mid", "marker-end"})
                declare(declared, part, value, rank);
            return;
        }
        auto& slot = declared[name];
        if (!slot.set || slot.rank <= rank) {
            slot.set = true;
            slot.value = std::move(value);
            slot.rank = rank;
        }
    }

    void compute(std::size_t at, const std::vector<Rule>& rules) {
        const Element& element = document_.elements[at];
        std::map<std::string, Declared> declared;
        std::size_t order = 0;
        for (const auto& [name, value] : element.attributes)
            if (property_of(name))
                declare(declared, name, value, {false, 0, {}, order++});
        for (const auto& rule : rules)
            for (const auto& selector : rule.selectors) {
                if (!matches(document_, at, selector, selector.parts.size() - 1))
                    continue;
                ++order;
                for (const auto& declaration : rule.declarations)
                    if (property_of(declaration.name))
                        declare(declared, declaration.name, declaration.value,
                                {declaration.important, 1, selector.specificity, order});
            }
        if (const auto inline_style = element.attribute("style"))
            for (const auto& declaration : parse_declarations(without_comments(*inline_style)))
                if (property_of(declaration.name))
                    declare(declared, declaration.name, declaration.value,
                            {declaration.important, 2, {}, ++order});

        // The winning values kept, in the order the computation takes them.
        auto& kept = writable_->declarations[at];
        for (const auto& [name, value] : declared)
            kept.emplace_back(name, value.value);
        const Style parent = element.parent == none ? Style{} : document_.styles[element.parent];
        from_declarations(at, kept, parent, writable_->styles[at]);
        transform_of(at, declared);
    }

    // The computed values from the declared ones: inherited properties from `parent`.
    void from_declarations(std::size_t at,
                           const std::vector<std::pair<std::string, std::string>>& declared,
                           const Style& parent, Style& style) {
        // Inherited properties start from the parent's; the others from their initial values.
        style = Style{};
        style.fill = parent.fill;
        style.fill_opacity = parent.fill_opacity;
        style.fill_rule = parent.fill_rule;
        style.stroke = parent.stroke;
        style.stroke_opacity = parent.stroke_opacity;
        style.stroke_width = parent.stroke_width;
        style.stroke_linecap = parent.stroke_linecap;
        style.stroke_linejoin = parent.stroke_linejoin;
        style.stroke_miterlimit = parent.stroke_miterlimit;
        style.stroke_dasharray = parent.stroke_dasharray;
        style.stroke_dashoffset = parent.stroke_dashoffset;
        style.visible = parent.visible;
        style.color = parent.color;
        style.font_family = parent.font_family;
        style.font_size = parent.font_size;
        style.font_weight = parent.font_weight;
        style.font_style = parent.font_style;
        style.text_anchor = parent.text_anchor;
        style.marker_start = parent.marker_start;
        style.marker_mid = parent.marker_mid;
        style.marker_end = parent.marker_end;
        style.color_interpolation = parent.color_interpolation;
        // A display: none hides the subtree.
        style.display = parent.display;
        // SVG's user-agent style sheet: a viewport inside the root (a nested <svg>, a symbol, an image, a marker, a
        // pattern) clips what it holds unless told otherwise.
        if (const Kind kind = document_.elements[at].kind;
            (kind == Kind::svg && document_.elements[at].parent != none) || kind == Kind::symbol ||
            kind == Kind::image || kind == Kind::marker || kind == Kind::pattern)
            style.overflow = Style::Overflow::hidden;

        const auto value_of = [&](std::string_view name) -> std::optional<std::string_view> {
            for (const auto& [property, value] : declared)
                if (property == name)
                    return std::string_view(value);
            return std::nullopt;
        };
        // Font size and colour first: lengths in em and currentColor depend on them.
        if (auto size = value_of("font-size"))
            apply(at, "font-size", *size, parent, style);
        if (auto colour = value_of("color"))
            apply(at, "color", *colour, parent, style);
        for (const auto& [name, value] : declared)
            if (name != "font-size" && name != "color" && name != "transform" &&
                name != "transform-origin")
                apply(at, name, value, parent, style);
        // currentColor is inherited as itself: each element's own colour.
        for (Paint* paint : {&style.fill, &style.stroke})
            if (paint->current_color)
                paint->color = style.color;
    }

    // The element's transform: CSS's (a style sheet's or the style attribute's) over the
    // attribute, about its transform-origin (the root's by default its viewport's centre, as CSS
    // has it for the outermost <svg>; every other element's its user space's origin).
    void transform_of(std::size_t at, const std::map<std::string, Declared>& declared) {
        Element& element = writable_->elements[at];
        if (const auto found = declared.find("transform");
            found != declared.end() && std::get<1>(found->second.rank) > 0) {
            // CSS writes units SVG's syntax leaves out: px and deg are SVG's own.
            std::string plain;
            const std::string& written = found->second.value;
            for (std::size_t index = 0; index < written.size(); ++index) {
                const bool after_number =
                    index > 0 && (std::isdigit(static_cast<unsigned char>(written[index - 1])) ||
                                  written[index - 1] == '.');
                if (after_number && (written.substr(index, 2) == "px"))
                    ++index;
                else if (after_number && written.substr(index, 3) == "deg")
                    index += 2;
                else
                    plain += written[index];
            }
            if (const auto parsed = parse_transform(plain))
                element.transform = *parsed;
            else
                problem(at,
                        std::format("transform: \"{}\" is not a transform list: none is applied",
                                    written));
        }
        const auto origin = declared.find("transform-origin");
        if (origin == declared.end() && at != 0)
            return;
        // A coordinate of the origin: a keyword, a length, or a percentage of the viewport's
        // (the root's: its own size).
        const auto coordinate = [&](std::string_view text, char axis) -> std::optional<double> {
            if (text == "left" || text == "top")
                text = "0%";
            else if (text == "center")
                text = "50%";
            else if (text == "right" || text == "bottom")
                text = "100%";
            const auto length = parse_length(text);
            if (!length)
                return std::nullopt;
            if (at == 0 && length->unit == Length::Unit::percent)
                return length->value / 100 * (axis == 'x' ? document_.width : document_.height);
            return document_.user_units(*length, at, axis);
        };
        std::array<std::string_view, 2> parts{"50%", "50%"};
        if (origin != declared.end()) {
            std::string_view rest = mlibs::ascii::trimmed(origin->second.value, " \t\n\r\f");
            std::vector<std::string_view> words;
            while (!rest.empty()) {
                std::size_t end = 0;
                while (end < rest.size() && !mlibs::ascii::space(rest[end]))
                    ++end;
                words.push_back(rest.substr(0, end));
                rest = mlibs::ascii::trimmed(rest.substr(end), " \t\n\r\f");
            }
            if (words.empty() || words.size() > 3) {
                problem(at, std::format("transform-origin: \"{}\" is not an origin: 0 0 is used",
                                        origin->second.value));
                return;
            }
            // One value: the other is the centre; a vertical keyword first swaps them.
            parts = {words[0], words.size() > 1 ? words[1] : std::string_view("center")};
            if (parts[0] == "top" || parts[0] == "bottom" || parts[1] == "left" ||
                parts[1] == "right")
                std::swap(parts[0], parts[1]);
        }
        const auto x = coordinate(parts[0], 'x'), y = coordinate(parts[1], 'y');
        if (!x || !y) {
            problem(at, std::format("transform-origin: \"{}\" is not an origin: 0 0 is used",
                                    origin->second.value));
            return;
        }
        element.transform = geom::AffineD{1, 0, 0, 1, *x, *y} * element.transform *
                            geom::AffineD{1, 0, 0, 1, -*x, -*y};
    }

    std::optional<Paint> paint(std::string_view text, const Style& style) {
        text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        if (text == "none")
            return Paint{};
        if (text == "currentColor" || text == "currentcolor")
            return Paint{.kind = Paint::Kind::color, .color = style.color, .current_color = true};
        if (text == "context-fill")
            return Paint{Paint::Kind::context_fill};
        if (text == "context-stroke")
            return Paint{Paint::Kind::context_stroke};
        if (text.starts_with("url(")) {
            const auto id = url_id(text);
            if (!id)
                return std::nullopt;
            Paint out{Paint::Kind::server, geom::Color::black(), *id};
            const std::string_view rest = mlibs::ascii::trimmed(text.substr(text.find(')') + 1), " \t\n\r\f");
            if (rest == "none") {
                out.fallback = true;
                out.color = geom::Color::transparent();
            } else if (!rest.empty()) {
                const bool current = rest == "currentColor" || rest == "currentcolor";
                const auto colour = current ? std::optional(style.color) : parse_color(rest);
                if (!colour)
                    return std::nullopt;
                out.fallback = true;
                out.color = *colour;
                out.current_color = current;
            }
            return out;
        }
        if (const auto colour = parse_color(text))
            return Paint{Paint::Kind::color, *colour};
        return std::nullopt;
    }

    std::optional<float> fraction(std::string_view text) {
        text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        const auto value = take_number(text);
        if (!value)
            return std::nullopt;
        if (text == "%")
            return static_cast<float>(std::clamp(*value / 100, 0.0, 1.0));
        if (!text.empty())
            return std::nullopt;
        return static_cast<float>(std::clamp(*value, 0.0, 1.0));
    }

    std::optional<double> length(std::size_t at, std::string_view text, char axis) {
        const auto parsed = parse_length(text);
        if (!parsed)
            return std::nullopt;
        return document_.user_units(*parsed, at, axis);
    }

    void apply(std::size_t at, std::string_view name, std::string_view text, const Style& parent,
               Style& style) {
        text = mlibs::ascii::trimmed(text, " \t\n\r\f");
        const auto wrong = [&](std::string_view what) {
            problem(at, std::format("{}=\"{}\" is not {}: left as it would be without it", name,
                                    text, what));
        };
        if (text == "inherit") {
            inherit(name, parent, style);
            return;
        }
        if (name == "fill" || name == "stroke") {
            if (const auto read = paint(text, style))
                (name == "fill" ? style.fill : style.stroke) = *read;
            else
                wrong("a paint");
        } else if (name == "fill-opacity" || name == "stroke-opacity" || name == "opacity" ||
                   name == "stop-opacity") {
            const auto read = fraction(text);
            if (!read)
                return wrong("a number or a percentage");
            (name == "fill-opacity"     ? style.fill_opacity
             : name == "stroke-opacity" ? style.stroke_opacity
             : name == "opacity"        ? style.opacity
                                        : style.stop_opacity) = *read;
        } else if (name == "color-interpolation") {
            if (text == "sRGB" || text == "auto")
                style.color_interpolation = Style::Interpolation::srgb;
            else if (text == "linearRGB")
                style.color_interpolation = Style::Interpolation::linear_rgb;
            else
                return wrong("sRGB, linearRGB or auto");
        } else if (name == "fill-rule" || name == "clip-rule") {
            if (text != "nonzero" && text != "evenodd")
                return wrong("nonzero or evenodd");
            if (name == "fill-rule")
                style.fill_rule =
                    text == "evenodd" ? geom::FillRule::even_odd : geom::FillRule::nonzero;
        } else if (name == "stroke-width") {
            const auto read = length(at, text, 'd');
            if (!read || *read < 0)
                return wrong("a length not below zero");
            style.stroke_width = *read;
        } else if (name == "stroke-linecap") {
            if (text == "butt")
                style.stroke_linecap = LineCap::butt;
            else if (text == "round")
                style.stroke_linecap = LineCap::round;
            else if (text == "square")
                style.stroke_linecap = LineCap::square;
            else
                wrong("butt, round or square");
        } else if (name == "stroke-linejoin") {
            constexpr std::array<std::pair<std::string_view, LineJoin>, 5> joins{{
                {"miter", LineJoin::miter},
                {"miter-clip", LineJoin::miter_clip},
                {"round", LineJoin::round},
                {"bevel", LineJoin::bevel},
                {"arcs", LineJoin::arcs},
            }};
            const auto found =
                std::ranges::find(joins, text, &std::pair<std::string_view, LineJoin>::first);
            if (found == joins.end())
                return wrong("a line join");
            style.stroke_linejoin = found->second;
        } else if (name == "stroke-miterlimit") {
            std::string_view rest = text;
            const auto value = take_number(rest);
            if (!value || !rest.empty() || *value < 1)
                return wrong("a number of at least 1");
            style.stroke_miterlimit = *value;
        } else if (name == "stroke-dasharray") {
            if (text == "none") {
                style.stroke_dasharray.clear();
                return;
            }
            std::vector<double> dashes;
            std::string_view rest = text;
            while (!rest.empty()) {
                rest = mlibs::ascii::trimmed(rest, " \t\n\r\f");
                std::size_t end = 0;
                while (end < rest.size() && rest[end] != ',' && !mlibs::ascii::space(rest[end]))
                    ++end;
                const auto read = length(at, rest.substr(0, end), 'd');
                if (!read || *read < 0)
                    return wrong("a list of lengths not below zero");
                dashes.push_back(*read);
                rest.remove_prefix(end);
                rest = mlibs::ascii::trimmed(rest, " \t\n\r\f");
                if (!rest.empty() && rest.front() == ',')
                    rest.remove_prefix(1);
            }
            if (dashes.size() % 2 == 1)
                dashes.insert(dashes.end(), dashes.begin(), dashes.end());
            const double total = std::accumulate(dashes.begin(), dashes.end(), 0.0);
            style.stroke_dasharray = total > 0 ? std::move(dashes) : std::vector<double>{};
        } else if (name == "stroke-dashoffset") {
            const auto read = length(at, text, 'd');
            if (!read)
                return wrong("a length");
            style.stroke_dashoffset = *read;
        } else if (name == "display") {
            if (text == "none")
                style.display = false;
        } else if (name == "visibility") {
            if (text == "visible")
                style.visible = true;
            else if (text == "hidden" || text == "collapse")
                style.visible = false;
            else
                wrong("visible, hidden or collapse");
        } else if (name == "color") {
            if (text == "currentColor" || text == "currentcolor")
                style.color = parent.color;
            else if (const auto colour = parse_color(text))
                style.color = *colour;
            else
                wrong("a colour");
        } else if (name == "background-color") {
            if (text == "currentColor" || text == "currentcolor")
                style.background = style.color;
            else if (const auto colour = parse_color(text))
                style.background = *colour;
            else
                wrong("a colour");
        } else if (name == "stop-color") {
            if (text == "currentColor" || text == "currentcolor")
                style.stop_color = style.color;
            else if (const auto colour = parse_color(text))
                style.stop_color = *colour;
            else
                wrong("a colour");
        } else if (name == "font-family") {
            style.font_family = std::string(text);
        } else if (name == "font-size") {
            constexpr std::array<std::pair<std::string_view, double>, 7> sizes{{
                {"xx-small", 9},
                {"x-small", 10},
                {"small", 13},
                {"medium", 16},
                {"large", 18},
                {"x-large", 24},
                {"xx-large", 32},
            }};
            const auto found =
                std::ranges::find(sizes, text, &std::pair<std::string_view, double>::first);
            if (found != sizes.end()) {
                style.font_size = found->second;
            } else if (text == "larger") {
                style.font_size = parent.font_size * 1.2;
            } else if (text == "smaller") {
                style.font_size = parent.font_size / 1.2;
            } else if (const auto parsed = parse_length(text); parsed && parsed->value >= 0) {
                // em, ex and percentages of the parent's size.
                style.font_size =
                    parsed->unit == Length::Unit::em   ? parsed->value * parent.font_size
                    : parsed->unit == Length::Unit::ex ? parsed->value * parent.font_size / 2
                    : parsed->unit == Length::Unit::percent
                        ? parsed->value / 100 * parent.font_size
                        : document_.user_units(*parsed, at, 'd');
            } else {
                wrong("a font size");
            }
        } else if (name == "font-weight") {
            if (text == "normal") {
                style.font_weight = 400;
            } else if (text == "bold") {
                style.font_weight = 700;
            } else if (text == "bolder") {
                style.font_weight = parent.font_weight < 350   ? 400
                                    : parent.font_weight < 550 ? 700
                                                               : 900;
            } else if (text == "lighter") {
                style.font_weight = parent.font_weight < 550   ? 100
                                    : parent.font_weight < 750 ? 400
                                                               : 700;
            } else {
                std::string_view rest = text;
                const auto value = take_number(rest);
                if (!value || !rest.empty() || *value < 1 || *value > 1000)
                    return wrong("a font weight");
                style.font_weight = static_cast<int>(*value);
            }
        } else if (name == "font-style") {
            if (text == "normal")
                style.font_style = Style::FontStyle::normal;
            else if (text == "italic")
                style.font_style = Style::FontStyle::italic;
            else if (text.starts_with("oblique"))
                style.font_style = Style::FontStyle::oblique;
            else
                wrong("normal, italic or oblique");
        } else if (name == "text-anchor") {
            if (text == "start")
                style.text_anchor = Style::Anchor::start;
            else if (text == "middle")
                style.text_anchor = Style::Anchor::middle;
            else if (text == "end")
                style.text_anchor = Style::Anchor::end;
            else
                wrong("start, middle or end");
        } else if (name == "clip-path" || name == "mask" || name == "marker-start" ||
                   name == "marker-mid" || name == "marker-end") {
            std::string& slot = name == "clip-path"      ? style.clip_path
                                : name == "mask"         ? style.mask
                                : name == "marker-start" ? style.marker_start
                                : name == "marker-mid"   ? style.marker_mid
                                                         : style.marker_end;
            if (text == "none") {
                slot.clear();
            } else if (const auto id = url_id(text)) {
                slot = *id;
            } else {
                wrong("none or url(#id)");
            }
        } else if (name == "filter") {
            // An element's filter, or filter functions (kept as written).
            style.filter =
                text == "none" ? std::string() : url_id(text).value_or(std::string(text));
        } else if (name == "overflow") {
            if (text == "visible" || text == "auto")
                style.overflow = Style::Overflow::visible;
            else if (text == "hidden" || text == "scroll")
                style.overflow = Style::Overflow::hidden;
            else
                wrong("visible, hidden, scroll or auto");
        }
        // paint-order and the font shorthand: read by the text and the renderer later.
    }

    void inherit(std::string_view name, const Style& parent, Style& style) {
        if (name == "opacity")
            style.opacity = parent.opacity;
        else if (name == "clip-path")
            style.clip_path = parent.clip_path;
        else if (name == "mask")
            style.mask = parent.mask;
        else if (name == "filter")
            style.filter = parent.filter;
        else if (name == "stop-color")
            style.stop_color = parent.stop_color;
        else if (name == "background-color")
            style.background = parent.background;
        else if (name == "stop-opacity")
            style.stop_opacity = parent.stop_opacity;
        else if (name == "overflow")
            style.overflow = parent.overflow;
        // An inherited property's value is the parent's already.
    }

    const Document& document_;
    Document* writable_ = nullptr;
};

}  // namespace

void cascade(Document& document) {
    Computer(document).run();
}

const Style& Document::style(std::size_t at) const {
    return styles[at];
}

Style Document::style_in(std::size_t at, const Style& parent) const {
    return Computer(*this).computed(at, parent);
}

}  // namespace mlibs::svg
