// The document read with pugixml (mwrap's collection): its elements in order, their attributes as
// written, their own transforms; the root's viewport and viewBox; what each value that cannot be
// taken leaves as a problem at its line and column.
module mlibs.svg;

import std;
import mcpplibs.mwrap.pugixml;
import mlibs.geom;

namespace mlibs::svg {

namespace {

// Byte offsets to lines and columns.
class Lines {
public:
    explicit Lines(std::string_view text) {
        starts_.push_back(0);
        for (std::size_t at = 0; at < text.size(); ++at)
            if (text[at] == '\n')
                starts_.push_back(at + 1);
    }
    // An element's place: pugixml gives its name's offset; the column is its `<`'s.
    [[nodiscard]] Where element(std::string_view text, std::ptrdiff_t offset) const {
        if (offset > 0 && static_cast<std::size_t>(offset) <= text.size() &&
            text[offset - 1] == '<')
            --offset;
        return at(offset);
    }
    [[nodiscard]] Where at(std::ptrdiff_t offset) const {
        const auto position = static_cast<std::size_t>(std::max<std::ptrdiff_t>(offset, 0));
        const auto line = std::upper_bound(starts_.begin(), starts_.end(), position) - 1;
        return {static_cast<std::size_t>(line - starts_.begin()) + 1, position - *line + 1};
    }
private:
    std::vector<std::size_t> starts_;
};

std::string_view local_name(std::string_view name) {
    const std::size_t colon = name.find(':');
    // `svg:rect` in a document that binds the prefix to SVG; xml:space and xlink:href stay whole.
    if (colon != std::string_view::npos && name.substr(0, colon) == "svg")
        return name.substr(colon + 1);
    return name;
}

struct Reader {
    std::string_view text;
    Lines lines;
    const Limits& limits;
    Document& document;
    std::vector<Problem> fatal;

    void problem(Where where, std::string message) {
        document.problems.push_back({document.file, where, std::move(message)});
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
            element.name = std::string(local_name(pending.node.name()));
            element.kind = kind_of(element.name);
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
            for (const pugi::xml_node child : pending.node.children()) {
                if (child.type() == pugi::node_element)
                    children.push_back(child);
                else if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata)
                    document.elements[index].text += child.value();
            }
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
            std::string_view text = *ratio;
            using Align = AspectRatio::Align;
            constexpr std::array<std::pair<std::string_view, Align>, 10> aligns{{
                {"none", Align::none},
                {"xMinYMin", Align::x_min_y_min},
                {"xMidYMin", Align::x_mid_y_min},
                {"xMaxYMin", Align::x_max_y_min},
                {"xMinYMid", Align::x_min_y_mid},
                {"xMidYMid", Align::x_mid_y_mid},
                {"xMaxYMid", Align::x_max_y_mid},
                {"xMinYMax", Align::x_min_y_max},
                {"xMidYMax", Align::x_mid_y_max},
                {"xMaxYMax", Align::x_max_y_max},
            }};
            const std::size_t gap = text.find(' ');
            const std::string_view align = text.substr(0, gap);
            bool known = false;
            for (const auto& [written, value] : aligns)
                if (written == align) {
                    document.aspect_ratio.align = value;
                    known = true;
                }
            if (gap != std::string_view::npos)
                document.aspect_ratio.slice = text.substr(gap + 1) == "slice";
            if (!known)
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
    Reader reader{text, Lines(text), limits, document, {}};
    pugi::xml_document xml;
    const pugi::xml_parse_result parsed =
        xml.load_buffer(text.data(), text.size(), pugi::parse_default | pugi::parse_ws_pcdata);
    if (parsed.status != pugi::status_ok)
        return std::unexpected(
            std::vector<Problem>{{document.file, reader.lines.at(parsed.offset),
                                  std::format("not XML: {}", parsed.description())}});
    const pugi::xml_node root = xml.document_element();
    if (!root || local_name(root.name()) != "svg")
        return std::unexpected(std::vector<Problem>{
            {document.file, reader.lines.element(text, root ? root.offset_debug() : 0),
             std::format("the root is <{}>, not <svg>", root ? root.name() : "")}});
    reader.walk(root);
    if (!reader.fatal.empty())
        return std::unexpected(std::move(reader.fatal));
    reader.root_viewport();
    cascade(document);
    for (std::size_t at = 0; at < document.elements.size(); ++at)
        reader.check_lengths(at);
    return document;
}

}  // namespace mlibs::svg
