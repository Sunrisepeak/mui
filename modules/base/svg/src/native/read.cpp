// The document read with pugixml (mwrap's collection): its elements in order, their attributes as
// written, their own transforms; the root's viewport and viewBox; what each value that cannot be
// taken leaves as a problem at its line and column.
module mlibs.svg;

import std;
import mcpplibs.mwrap.pugixml;
import mlibs.geom;

namespace mlibs::svg {

namespace {

// Where text an internal entity put in came from: runs of the text pugixml reads, each copied from
// the document as written or put in for a reference (`&name;`, whose place the run takes).
struct Run {
    std::size_t read = 0, written = 0;  // offsets in the text read and in the document as written
    bool replaced = false;
};

// Byte offsets to lines and columns, in the document as written.
class Lines {
public:
    explicit Lines(std::string_view text, std::vector<Run> runs = {}) : runs_(std::move(runs)) {
        starts_.push_back(0);
        for (std::size_t at = 0; at < text.size(); ++at)
            if (text[at] == '\n')
                starts_.push_back(at + 1);
    }
    // An element's place: pugixml gives its name's offset in `read` (the text it read); the column
    // is its `<`'s.
    [[nodiscard]] Where element(std::string_view read, std::ptrdiff_t offset) const {
        if (offset > 0 && static_cast<std::size_t>(offset) <= read.size() &&
            read[offset - 1] == '<')
            --offset;
        return at(offset);
    }
    [[nodiscard]] Where at(std::ptrdiff_t offset) const {
        auto position = static_cast<std::size_t>(std::max<std::ptrdiff_t>(offset, 0));
        if (!runs_.empty()) {
            const auto run = std::upper_bound(runs_.begin(), runs_.end(), position,
                                              [](std::size_t wanted, const Run& each) {
                                                  return wanted < each.read;
                                              }) -
                             1;
            position = run->replaced ? run->written : run->written + (position - run->read);
        }
        const auto line = std::upper_bound(starts_.begin(), starts_.end(), position) - 1;
        return {static_cast<std::size_t>(line - starts_.begin()) + 1, position - *line + 1};
    }
private:
    std::vector<std::size_t> starts_;
    std::vector<Run> runs_;
};

// The internal entities a DOCTYPE declares (`<!ENTITY name "value">`), each reference after it
// replaced by its value (references inside values too, to a depth of 8): pugixml keeps only XML's
// five. Nothing when there are none; an error past `most` bytes (entities that multiply).
struct Expanded {
    std::string text;
    std::vector<Run> runs;
};

std::expected<std::optional<Expanded>, std::string> expand_entities(std::string_view text,
                                                                    std::size_t most) {
    const std::size_t doctype = text.find("<!DOCTYPE");
    if (doctype == std::string_view::npos)
        return std::nullopt;
    const std::size_t open = text.find_first_of("[>", doctype);
    if (open == std::string_view::npos || text[open] != '[')
        return std::nullopt;
    const std::size_t close = text.find(']', open);
    if (close == std::string_view::npos)
        return std::nullopt;
    const std::size_t after = text.find('>', close);
    if (after == std::string_view::npos)
        return std::nullopt;
    std::map<std::string, std::string, std::less<>> entities;
    const auto blank = [](char each) {
        return each == ' ' || each == '\t' || each == '\n' || each == '\r';
    };
    std::string_view subset = text.substr(open + 1, close - open - 1);
    for (std::size_t at = subset.find("<!ENTITY"); at != std::string_view::npos;
         at = subset.find("<!ENTITY", at + 1)) {
        std::string_view rest = subset.substr(at + 8);
        while (!rest.empty() && blank(rest.front()))
            rest.remove_prefix(1);
        if (rest.starts_with('%'))
            continue;  // a parameter entity: the DTD's own
        std::size_t end = 0;
        while (end < rest.size() && !blank(rest[end]) && rest[end] != '"' && rest[end] != '\'')
            ++end;
        const std::string name(rest.substr(0, end));
        rest.remove_prefix(end);
        while (!rest.empty() && blank(rest.front()))
            rest.remove_prefix(1);
        if (rest.empty() || (rest.front() != '"' && rest.front() != '\''))
            continue;  // SYSTEM or PUBLIC: an external entity, not read
        const std::size_t quote_end = rest.find(rest.front(), 1);
        if (quote_end == std::string_view::npos || name.empty())
            continue;
        entities.try_emplace(name, rest.substr(1, quote_end - 1));
    }
    if (entities.empty())
        return std::nullopt;
    Expanded out;
    out.text.assign(text.substr(0, after + 1));
    out.runs.push_back({0, 0, false});
    const auto append = [&](this const auto& self, std::string_view piece,
                            int depth) -> std::expected<void, std::string> {
        for (std::size_t at = 0; at < piece.size();) {
            const std::size_t amp = piece.find('&', at);
            const std::size_t semicolon =
                amp == std::string_view::npos ? amp : piece.find(';', amp);
            const auto found = semicolon == std::string_view::npos
                                   ? entities.end()
                                   : entities.find(piece.substr(amp + 1, semicolon - amp - 1));
            if (found == entities.end() || depth >= 8) {
                const std::size_t end = amp == std::string_view::npos ? piece.size() : amp + 1;
                out.text.append(piece.substr(at, end - at));
                at = end;
                continue;
            }
            out.text.append(piece.substr(at, amp - at));
            if (const auto inner = self(found->second, depth + 1); !inner)
                return inner;
            if (out.text.size() > most)
                return std::unexpected(std::format("its entities expand past {} bytes", most));
            at = semicolon + 1;
        }
        return {};
    };
    // The body run by run: text as written, and each reference's replacement in its place.
    std::size_t at = after + 1;
    while (at < text.size()) {
        const std::size_t amp = text.find('&', at);
        const std::size_t semicolon = amp == std::string_view::npos ? amp : text.find(';', amp);
        const auto found = semicolon == std::string_view::npos
                               ? entities.end()
                               : entities.find(text.substr(amp + 1, semicolon - amp - 1));
        const std::size_t plain_end =
            found == entities.end() ? (amp == std::string_view::npos ? text.size() : amp + 1) : amp;
        out.text.append(text.substr(at, plain_end - at));
        at = plain_end;
        if (found == entities.end())
            continue;
        out.runs.push_back({out.text.size(), amp, true});
        if (const auto added = append(found->second, 1); !added)
            return std::unexpected(added.error());
        at = semicolon + 1;
        out.runs.push_back({out.text.size(), at, false});
    }
    return out;
}

constexpr std::string_view svg_namespace = "http://www.w3.org/2000/svg";

// The namespace an element's prefix (or none) is bound to, from it and its ancestors; nothing
// when no declaration binds it.
std::optional<std::string_view> namespace_of(pugi::xml_node node) {
    const std::string_view name = node.name();
    const std::size_t colon = name.find(':');
    const std::string wanted =
        colon == std::string_view::npos ? "xmlns" : "xmlns:" + std::string(name.substr(0, colon));
    for (pugi::xml_node up = node; up && up.type() == pugi::node_element; up = up.parent())
        if (const pugi::xml_attribute bound = up.attribute(wanted.c_str()))
            return std::string_view(bound.value());
    return std::nullopt;
}

// An SVG element's name without its prefix; one in another namespace keeps its name as written
// (and is of no SVG kind). A document with no namespace declared at all is taken as SVG.
std::string_view local_name(pugi::xml_node node, bool& in_svg) {
    const std::string_view name = node.name();
    const auto bound = namespace_of(node);
    const std::size_t colon = name.find(':');
    in_svg = bound ? *bound == svg_namespace : colon == std::string_view::npos;
    return in_svg && colon != std::string_view::npos ? name.substr(colon + 1) : name;
}

struct Reader {
    std::string_view text;
    Lines lines;
    const Limits& limits;
    Document& document;
    std::vector<Problem> fatal;
    // Elements with character data, their content in order before the children have indices.
    std::vector<std::pair<std::size_t, std::vector<std::pair<bool, std::string>>>> content_order;

    void fill_content() {
        for (auto& [at, order] : content_order) {
            std::size_t next_child = 0;
            for (auto& [is_child, characters] : order) {
                Element::Content piece;
                if (is_child)
                    piece.child = document.elements[at].children[next_child++];
                else
                    piece.characters = std::move(characters);
                document.elements[at].content.push_back(std::move(piece));
            }
        }
    }

    void problem(Where where, std::string message) {
        document.problems.push_back({document.file, where, std::move(message)});
    }

    // What the rendering tree would hold (drawn() walks alike): a few hundred <use>s of one another
    // are more than any memory, so the document is refused before anything draws it. False: refused.
    bool within_limits() {
        struct Step {
            std::size_t at = 0, depth = 0;
            bool leaves = false;  // the <use> expanded last
        };
        std::vector<Step> steps{{}};  // the next one last
        std::vector<std::size_t> instancing;
        for (std::size_t drawn = 0; !steps.empty();) {
            const Step step = steps.back();
            steps.pop_back();
            if (step.leaves) {
                instancing.pop_back();
                continue;
            }
            const Element& element = document.elements[step.at];
            if (++drawn > limits.elements || step.depth > limits.depth) {
                const std::size_t said = instancing.empty() ? step.at : instancing.front();
                fatal.push_back(
                    {document.file, document.elements[said].where,
                     step.depth > limits.depth
                         ? std::format("its <use>s nested deeper than {}", limits.depth)
                         : std::format("its <use>s draw more than {} elements", limits.elements)});
                return false;
            }
            if (element.kind == Kind::use) {
                const auto placed = document.use(step.at);
                if (!placed || std::ranges::contains(instancing, step.at))
                    continue;
                instancing.push_back(step.at);
                steps.push_back({.leaves = true});
                steps.push_back({.at = placed->target, .depth = step.depth + 1});
            } else if (element.kind == Kind::svg || element.kind == Kind::g ||
                       element.kind == Kind::a || element.kind == Kind::symbol) {
                for (const std::size_t child : element.children | std::views::reverse)
                    if (document.elements[child].kind != Kind::symbol)
                        steps.push_back({.at = child, .depth = step.depth + 1});
            }
        }
        return true;
    }

    // The element at `node` and its children, in document order (depth first, one stack).
    void walk(pugi::xml_node root) {
        struct Pending {
            pugi::xml_node node;
            std::size_t parent;
            std::size_t depth;
        };
        std::vector<Pending> stack{{root, none, 0}};
        while (!stack.empty() && fatal.empty()) {
            const Pending pending = stack.back();
            stack.pop_back();
            if (document.elements.size() >= limits.elements) {
                fatal.push_back({document.file, lines.element(text, pending.node.offset_debug()),
                                 std::format("more than {} elements", limits.elements)});
                return;
            }
            if (pending.depth > limits.depth) {
                fatal.push_back({document.file, lines.element(text, pending.node.offset_debug()),
                                 std::format("nested deeper than {}", limits.depth)});
                return;
            }
            const std::size_t index = document.elements.size();
            document.elements.emplace_back();
            Element& element = document.elements.back();
            bool in_svg = true;
            element.name = std::string(local_name(pending.node, in_svg));
            element.kind = in_svg ? kind_of(element.name) : Kind::other;
            element.parent = pending.parent;
            element.where = lines.element(text, pending.node.offset_debug());
            for (const pugi::xml_attribute attribute : pending.node.attributes())
                element.attributes.emplace_back(attribute.name(), attribute.value());
            if (pending.parent != none)
                document.elements[pending.parent].children.push_back(index);
            if (const auto id = element.attribute("id"); id && !id->empty()) {
                element.id = std::string(*id);
                if (!document.ids.contains(element.id))
                    document.ids.emplace(element.id, index);
                else
                    problem(element.where,
                            std::format("the id \"{}\" is taken already: the first keeps it",
                                        element.id));
            }
            if (const auto transform = element.attribute("transform")) {
                if (const auto parsed = parse_transform(*transform))
                    document.elements[index].transform = *parsed;
                else
                    problem(document.elements[index].where,
                            std::format("<{}>: \"{}\" is not a transform list: none is applied",
                                        document.elements[index].name, *transform));
            }
            // Character data directly inside, in order; children pushed last first, so that popping
            // them gives document order (each parent before its children).
            std::vector<pugi::xml_node> children;
            // The mixed content in order; a child's index is known only once the walk takes it,
            // so the pieces are kept here and joined to the indices at the end.
            std::vector<std::pair<bool, std::string>> order;  // (is a child, characters)
            for (const pugi::xml_node child : pending.node.children()) {
                if (child.type() == pugi::node_element) {
                    children.push_back(child);
                    order.emplace_back(true, std::string());
                } else if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata) {
                    document.elements[index].text += child.value();
                    order.emplace_back(false, child.value());
                }
            }
            if (std::ranges::any_of(order, [](const auto& piece) { return !piece.first; }))
                content_order.emplace_back(index, std::move(order));
            for (auto child = children.rbegin(); child != children.rend(); ++child)
                stack.push_back({*child, index, pending.depth + 1});
        }
    }

    void check_lengths(std::size_t at) {
        const Element& element = document.elements[at];
        const auto length = [&](std::string_view name, bool positive) {
            const auto written = element.attribute(name);
            if (!written)
                return;
            const auto parsed = parse_length(*written);
            if (!parsed) {
                problem(element.where, std::format("<{}>: {}=\"{}\" is not a length", element.name,
                                                   name, *written));
                return;
            }
            if (positive && parsed->value < 0)
                problem(element.where, std::format("<{}>: a negative {} ({}): not drawn",
                                                   element.name, name, *written));
        };
        switch (element.kind) {
            case Kind::rect:
                for (const auto name : {"x", "y"})
                    length(name, false);
                for (const auto name : {"width", "height", "rx", "ry"})
                    length(name, true);
                break;
            case Kind::circle:
                length("cx", false), length("cy", false), length("r", true);
                break;
            case Kind::ellipse:
                length("cx", false), length("cy", false), length("rx", true), length("ry", true);
                break;
            case Kind::line:
                for (const auto name : {"x1", "y1", "x2", "y2"})
                    length(name, false);
                break;
            case Kind::svg:
            case Kind::image:
            case Kind::use:
                length("x", false), length("y", false), length("width", true),
                    length("height", true);
                break;
            case Kind::path:
                if (const auto data = element.attribute("d"))
                    if (const auto parsed = geom::parse_path_data(*data); !parsed)
                        problem(element.where,
                                std::format("<path>: its data breaks at byte {} ({}): drawn up "
                                            "to there",
                                            parsed.error().offset, parsed.error().message));
                break;
            case Kind::polyline:
            case Kind::polygon:
                {
                    std::string_view points = element.attribute("points").value_or("");
                    std::size_t count = 0;
                    while (true) {
                        while (!points.empty() &&
                               (points.front() == ' ' || points.front() == ',' ||
                                points.front() == '\n' || points.front() == '\t' ||
                                points.front() == '\r'))
                            points.remove_prefix(1);
                        if (points.empty() || !take_number(points))
                            break;
                        ++count;
                    }
                    if (!points.empty())
                        problem(element.where,
                                std::format("<{}>: its points break at \"{}\": drawn up to there",
                                            element.name, points.substr(0, 20)));
                    else if (count % 2 == 1)
                        problem(element.where,
                                std::format("<{}>: an odd count of coordinates ({}): the last is "
                                            "left out",
                                            element.name, count));
                    break;
                }
            default:
                break;
        }
    }

    void root_viewport() {
        Element& root = document.elements.front();
        if (const auto box = root.attribute("viewBox")) {
            std::string_view text = *box;
            std::array<double, 4> values{};
            bool whole = true;
            for (double& value : values) {
                while (!text.empty() &&
                       (text.front() == ' ' || text.front() == ',' || text.front() == '\t' ||
                        text.front() == '\n' || text.front() == '\r'))
                    text.remove_prefix(1);
                const auto read = take_number(text);
                whole = whole && read.has_value();
                value = read.value_or(0);
            }
            if (!whole)
                problem(root.where, std::format("viewBox=\"{}\" is not four numbers", *box));
            else if (values[2] <= 0 || values[3] <= 0)
                problem(root.where,
                        std::format("viewBox=\"{}\": a width or height not above zero", *box));
            else
                document.view_box = ViewBox{values[0], values[1], values[2], values[3]};
        }
        if (const auto ratio = root.attribute("preserveAspectRatio")) {
            if (const auto parsed = parse_aspect_ratio(*ratio))
                document.aspect_ratio = *parsed;
            else
                problem(root.where,
                        std::format("preserveAspectRatio=\"{}\" is not one SVG knows", *ratio));
        }
        // The root's size: as written; a percentage, or none, takes the viewBox's (or 100).
        const auto size = [&](std::string_view name, double from_box) {
            const auto written = root.attribute(name);
            const auto length = written ? parse_length(*written) : std::nullopt;
            if (!length || length->unit == Length::Unit::percent)
                return document.view_box ? from_box * (length ? length->value / 100 : 1) : 100.0;
            return document.user_units(*length, 0, name == "width" ? 'x' : 'y');
        };
        document.width = size("width", document.view_box ? document.view_box->width : 100);
        document.height = size("height", document.view_box ? document.view_box->height : 100);
    }
};

}  // namespace

std::expected<Document, std::vector<Problem>> read(std::string_view text, std::string_view file,
                                                   const Limits& limits) {
    Document document;
    document.file = std::string(file);
    auto expanded = expand_entities(text, std::max<std::size_t>(text.size() * 16, 1u << 24));
    if (!expanded)
        return std::unexpected(std::vector<Problem>{{document.file, {1, 1}, expanded.error()}});
    const std::string_view read_text = *expanded ? std::string_view((*expanded)->text) : text;
    Reader reader{read_text,
                  Lines(text, *expanded ? std::move((*expanded)->runs) : std::vector<Run>{}),
                  limits,
                  document,
                  {},
                  {}};
    pugi::xml_document xml;
    const pugi::xml_parse_result parsed =
        xml.load_buffer(read_text.data(), read_text.size(),
                        pugi::parse_default | pugi::parse_ws_pcdata);
    if (parsed.status != pugi::status_ok)
        return std::unexpected(
            std::vector<Problem>{{document.file, reader.lines.at(parsed.offset),
                                  std::format("not XML: {}", parsed.description())}});
    const pugi::xml_node root = xml.document_element();
    bool in_svg = false;
    if (!root || local_name(root, in_svg) != "svg" || !in_svg)
        return std::unexpected(std::vector<Problem>{
            {document.file, reader.lines.element(read_text, root ? root.offset_debug() : 0),
             std::format("the root is <{}>, not <svg>", root ? root.name() : "")}});
    reader.walk(root);
    if (!reader.fatal.empty())
        return std::unexpected(std::move(reader.fatal));
    reader.fill_content();
    reader.root_viewport();
    cascade(document);
    check_references(document);
    if (!reader.within_limits())
        return std::unexpected(std::move(reader.fatal));
    for (std::size_t at = 0; at < document.elements.size(); ++at)
        reader.check_lengths(at);
    return document;
}

}  // namespace mlibs::svg
