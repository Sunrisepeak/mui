// The subject `part` as a design (meng.agent.design@1): its parts, their parameters, steps, elements, constraints and
// faces as nodes, each property typed and written by a request of the catalog; an outline's picture; another state of its
// files read as one.
module mstudio.part;

import std;
import meng.agent;
import mlibs.geom;
import mlibs.shape;
import nlohmann.json;
import :state;

namespace mstudio::part {

namespace {

namespace geom = mlibs::geom;
using Json = nlohmann::ordered_json;
using meng::agent::DesignNode;
using meng::agent::DesignProperty;
using meng::agent::ValueType;

constexpr std::array<std::string_view, 4> kind_names{"point", "line", "arc", "circle"};

std::vector<std::string> words_of(std::string_view address) {
    std::vector<std::string> out;
    if (address.empty()) return out;
    for (const auto each : std::views::split(address, '/')) out.emplace_back(each.begin(), each.end());
    return out;
}
std::uint32_t number_of(std::string_view text) {
    std::uint32_t out = 0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), out);
    return read.ec == std::errc{} && read.ptr == text.data() + text.size() ? out : 0;
}
std::string element_label(const shape::Element& element) {
    const std::string kind(kind_names[static_cast<std::size_t>(element.kind)]);
    return element.name.empty() ? std::format("{} {}", kind, element.id) : std::format("{} {} \"{}\"", kind, element.id, element.name);
}
std::string constraint_label(const shape::Constraint& constraint) {
    std::string out = std::format("{} {}", shape::name_of(constraint.relation), constraint.id);
    if (!constraint.value.parameter.empty()) out += " = " + constraint.value.parameter;
    else if (constraint.value.number != 0) out += std::format(" = {}", constraint.value.number);
    return out;
}
std::string face_of(const shape::Step& step, const shape::Element& element) {
    std::string name = element.name.empty() ? std::format("{}-{}", kind_names[static_cast<std::size_t>(element.kind)], element.id) : element.name;
    return step.name.empty() ? name : step.name + "." + name;
}
std::vector<std::string> faces_listed(const Loaded& part) {
    std::vector<std::string> out;
    if (!part.made || part.made->region.contours.empty()) return out;
    out = {"top", "bottom"};
    out.insert(out.end(), part.made->region.parts.begin(), part.made->region.parts.end());
    return out;
}

const Json value_place{{"$value", Json::object()}};
// A number as the document writes it: whole, with no point.
Json json_number(double value) {
    if (value == std::trunc(value) && std::abs(value) < 9007199254740992.0) return Json(static_cast<std::int64_t>(value));
    return Json(value);
}
std::string write_request(Json request) { return request.dump(); }

DesignProperty property(std::string name, ValueType type, const Json& value, std::string write = {}) {
    DesignProperty out;
    out.name = std::move(name), out.type = type, out.value = value.dump(), out.write = std::move(write);
    return out;
}
DesignProperty measured(std::string name, double value, std::string unit) {
    DesignProperty out = property(std::move(name), ValueType::number, json_number(value));
    out.unit = std::move(unit);
    return out;
}

}  // namespace

meng::agent::Facets Parts::facets() const noexcept { return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .diff = true}; }

std::optional<meng::agent::Design::Place> Parts::place_of(const meng::agent::Request& request) const {
    const std::string name(request["part"].text().value_or(""));
    const std::int64_t step = request["step"].integer().value_or(0);
    const auto at_step = [&](std::int64_t element) { return std::format("{}/steps/{}/{}", name, step, element); };
    if (request.op == "part.edit") {
        std::string changed = request["name"] ? "name" : request["clockwise"] ? "clockwise" : "at";
        return Place{at_step(request["element"].integer().value_or(0)), changed, {}};
    }
    if (request.op == "part.set") return Place{std::format("{}/parameters/{}", name, request["parameter"].text().value_or("")), "value", {}};
    if (request.op == "part.constrain" && request["constraint"]) return Place{at_step(request["constraint"].integer().value_or(0)), "value", {}};
    if (request.op == "part.thickness") return Place{name, "thickness", {}};
    if (request.op == "part.step") return Place{std::format("{}/steps/{}", name, step), {}, {}};
    if (request.op == "part.draw") return Place{name + "/steps", {}, {}};
    if (request.op == "part.make" || request.op == "part.put") return Place{name, {}, {}};
    if (request.op == "part.remove") return Place{std::string(request["at"].text().value_or("")), {}, {}};
    return std::nullopt;
}

std::vector<meng::agent::NodeKind> Parts::kinds() const {
    const std::string gone = Json{{"op", "part.remove"}, {"at", {{"$address", Json::object()}}}}.dump();
    return {{"part", "a part: a file of steps", {}, gone, {}},
            {"parameters", "the part's parameters", {}, {}, {}},
            {"parameter", "a number dimensions name", {}, gone, {}},
            {"steps", "the part's steps", {}, {}, {}},
            {"step", "a sketch or a region, combined with what came before", {}, gone, {}},
            {"point", "a point of a sketch", {}, gone, {}},
            {"line", "a line between two points", {}, gone, {}},
            {"arc", "an arc about a point, from one to another", {}, gone, {}},
            {"circle", "a circle about a point", {}, gone, {}},
            {"constraint", "what holds a sketch's elements", {}, gone, {}},
            {"faces", "the plate's faces", {}, {}, {}},
            {"face", "a face: top, bottom, or a wall named by what drew it", {}, {}, {}}};
}

std::expected<std::vector<DesignNode>, std::string> Parts::children(std::string_view address) {
    refresh_for_reading();
    std::vector<DesignNode> out;
    const std::vector<std::string> words = words_of(address);
    const auto no_node = [&] { return std::unexpected(std::format("no node `{}`: a part, `<part>/parameters`, `<part>/steps`, `<part>/steps/<n>`, `<part>/faces`", address)); };
    if (words.empty()) {
        for (const auto& [name, part] : state_->parts) out.push_back({name, "part", name, part.steps ? 3u : 0u});
        return out;
    }
    const auto found = state_->parts.find(words[0]);
    if (found == state_->parts.end()) return no_node();
    const Loaded& part = found->second;
    if (!part.steps) return words.size() == 1 ? std::expected<std::vector<DesignNode>, std::string>(out) : no_node();
    const std::vector<std::string> faces = faces_listed(part);
    if (words.size() == 1) {
        out.push_back({words[0] + "/parameters", "parameters", "parameters", part.steps->parameters.size()});
        out.push_back({words[0] + "/steps", "steps", "steps", part.steps->steps.size()});
        out.push_back({words[0] + "/faces", "faces", "faces", faces.size()});
        return out;
    }
    if (words.size() == 2 && words[1] == "parameters") {
        for (const shape::Parameter& parameter : part.steps->parameters)
            out.push_back({std::format("{}/parameters/{}", words[0], parameter.name), "parameter", std::format("{} = {}", parameter.name, parameter.value), 0});
        return out;
    }
    if (words.size() == 2 && words[1] == "steps") {
        for (std::size_t at = 0; at < part.steps->steps.size(); ++at) {
            const shape::Step& step = part.steps->steps[at];
            const auto* sketch = std::get_if<shape::Sketch>(&step.drawn);
            const std::size_t inside = sketch ? sketch->elements.size() + sketch->constraints.size() : 0;
            out.push_back({std::format("{}/steps/{}", words[0], at + 1), "step",
                           std::format("{} {}{}{}", at + 1, sketch ? "sketch" : "region", at ? std::format(" ({})", geom::name_of(step.how)) : std::string{}, step.name.empty() ? "" : " " + step.name), inside});
        }
        return out;
    }
    if (words.size() == 3 && words[1] == "steps") {
        const std::uint32_t number = number_of(words[2]);
        if (number < 1 || number > part.steps->steps.size()) return no_node();
        if (const auto* sketch = std::get_if<shape::Sketch>(&part.steps->steps[number - 1].drawn)) {
            for (const shape::Element& element : sketch->elements)
                out.push_back({std::format("{}/{}", address, element.id), std::string(kind_names[static_cast<std::size_t>(element.kind)]), element_label(element), 0});
            for (const shape::Constraint& constraint : sketch->constraints) out.push_back({std::format("{}/{}", address, constraint.id), "constraint", constraint_label(constraint), 0});
        }
        return out;
    }
    if (words.size() == 2 && words[1] == "faces") {
        for (const std::string& face : faces) out.push_back({std::format("{}/faces/{}", words[0], face), "face", face, 0});
        return out;
    }
    // A leaf has none inside.
    if (auto there = properties(address); !there) return no_node();
    return out;
}

std::expected<std::vector<DesignProperty>, std::string> Parts::properties(std::string_view address) {
    refresh_for_reading();
    std::vector<DesignProperty> out;
    const std::vector<std::string> words = words_of(address);
    const auto no_node = [&] { return std::unexpected(std::format("no node `{}`", address)); };
    if (words.empty()) return out;
    const auto found = state_->parts.find(words[0]);
    if (found == state_->parts.end()) return words.size() == 1 && words[0] == name() ? std::expected<std::vector<DesignProperty>, std::string>(out) : no_node();
    const Loaded& part = found->second;
    const std::string& called = words[0];
    if (words.size() == 1) {
        out.push_back(property("file", ValueType::text, part.file));
        if (!part.steps) {
            out.push_back(property("problems", ValueType::text, part.wrong));
            return out;
        }
        const auto written = write_request({{"op", "part.thickness"}, {"part", called}, {"thickness", value_place}});
        DesignProperty thickness = part.steps->thickness.parameter.empty() ? property("thickness", ValueType::number, json_number(part.steps->thickness.number), written)
                                                                            : property("thickness", ValueType::text, part.steps->thickness.parameter, written);
        thickness.unit = "mm";
        if (thickness.type == ValueType::number) thickness.minimum = 0.0;
        out.push_back(std::move(thickness));
        if (part.made) {
            out.push_back(measured("area", shape::area(*part.made), "mm²"));
            out.push_back(measured("volume", shape::volume(*part.made), "mm³"));
        } else {
            out.push_back(property("incomplete", ValueType::text, part.incomplete));
        }
        std::size_t freedom = 0;
        for (const auto& solved : part.sketches)
            if (solved) freedom += solved->freedom;
        out.push_back(property("freedom", ValueType::integer, freedom));
        return out;
    }
    if (!part.steps) return no_node();
    if (words.size() == 2 && (words[1] == "parameters" || words[1] == "steps" || words[1] == "faces")) return out;
    if (words.size() == 3 && words[1] == "parameters") {
        const auto parameter = std::ranges::find(part.steps->parameters, words[2], &shape::Parameter::name);
        if (parameter == part.steps->parameters.end()) return no_node();
        DesignProperty value = property("value", ValueType::number, json_number(parameter->value), write_request({{"op", "part.set"}, {"part", called}, {"parameter", words[2]}, {"value", value_place}}));
        value.unit = "mm";
        out.push_back(std::move(value));
        return out;
    }
    if (words.size() == 3 && words[1] == "faces") {
        const std::vector<std::string> faces = faces_listed(part);
        if (!std::ranges::contains(faces, words[2])) return no_node();
        const std::string& face = words[2];
        out.push_back(property("name", ValueType::text, face));
        DesignProperty role = property("role", ValueType::choice, face == "top" || face == "bottom" ? face : std::string("wall"));
        role.values = "top bottom wall";
        out.push_back(std::move(role));
        if (face == "top" || face == "bottom") {
            out.push_back(measured("area", shape::area(*part.made), "mm²"));
        } else {
            double length = 0;
            for (const geom::Contour& contour : part.made->region.contours)
                for (std::size_t edge = 0; edge < contour.edges.size(); ++edge)
                    if (part.made->region.parts[contour.edges[edge].part] == face) length += geom::length(contour, edge);
            out.push_back(measured("length", length, "mm"));
            if (const auto radius = shape::radius(*part.made, face)) out.push_back(measured("radius", *radius, "mm"));
        }
        return out;
    }
    if (words.size() < 3 || words[1] != "steps") return no_node();
    const std::uint32_t number = number_of(words[2]);
    if (number < 1 || number > part.steps->steps.size()) return no_node();
    const shape::Step& step = part.steps->steps[number - 1];
    if (words.size() == 3) {
        DesignProperty how = property("how", ValueType::choice, std::string(geom::name_of(number > 1 ? step.how : geom::Combine::unite)),
                                      write_request({{"op", "part.step"}, {"part", called}, {"step", number}, {"how", value_place}}));
        how.values = "unite subtract intersect exclude";
        out.push_back(std::move(how));
        DesignProperty name = property("name", ValueType::text, step.name.empty() ? Json(nullptr) : Json(step.name),
                                       write_request({{"op", "part.step"}, {"part", called}, {"step", number}, {"name", value_place}}));
        name.optional = true;
        out.push_back(std::move(name));
        if (const auto* region = std::get_if<geom::Region>(&step.drawn)) {
            out.push_back(property("path", ValueType::path, geom::text_of(*region)));
            DesignProperty parts = property("parts", ValueType::list, geom::names_of(*region));
            parts.values = "text";
            out.push_back(std::move(parts));
        }
        return out;
    }
    const auto* sketch = std::get_if<shape::Sketch>(&step.drawn);
    if (!sketch || words.size() != 4) return no_node();
    const shape::Id id = number_of(words[3]);
    const auto edit = [&](std::string_view member) { return write_request({{"op", "part.edit"}, {"part", called}, {"step", number}, {"element", id}, {std::string(member), value_place}}); };
    const auto at_step = [&](shape::Id element) { return std::format("{}/steps/{}/{}", called, number, element); };
    const shape::Sketch& solved = number - 1 < part.sketches.size() && part.sketches[number - 1] ? part.sketches[number - 1]->sketch : *sketch;
    if (const shape::Element* element = solved.element(id)) {
        if (element->kind == shape::Kind::point) {
            DesignProperty at = property("at", ValueType::vector, Json::array({json_number(element->at.x), json_number(element->at.y)}), edit("to"));
            at.unit = "mm";
            out.push_back(std::move(at));
        } else {
            DesignProperty name = property("name", ValueType::text, element->name.empty() ? Json(nullptr) : Json(element->name), edit("name"));
            name.optional = true;
            out.push_back(std::move(name));
        }
        if (element->kind == shape::Kind::line) {
            for (std::size_t end = 0; end < 2; ++end) out.push_back(property(end ? "to" : "from", ValueType::reference, at_step(element->of[end])));
            const shape::Element *from = solved.element(element->of[0]), *to = solved.element(element->of[1]);
            if (from && to) out.push_back(measured("length", std::hypot(to->at.x - from->at.x, to->at.y - from->at.y), "mm"));
        }
        if (element->kind == shape::Kind::arc) {
            out.push_back(property("clockwise", ValueType::boolean, element->clockwise, edit("clockwise")));
            out.push_back(property("middle", ValueType::reference, at_step(element->of[0])));
        }
        if (element->kind == shape::Kind::circle) {
            DesignProperty radius = property("radius", ValueType::number, json_number(element->radius), edit("to"));
            radius.unit = "mm", radius.minimum = 0.0;
            out.push_back(std::move(radius));
            out.push_back(property("middle", ValueType::reference, at_step(element->of[0])));
        }
        return out;
    }
    const auto constraint = std::ranges::find(sketch->constraints, id, &shape::Constraint::id);
    if (constraint == sketch->constraints.end()) return no_node();
    out.push_back(property("relation", ValueType::text, std::string(shape::name_of(constraint->relation))));
    Json of = Json::array();
    for (const shape::Id element : constraint->of)
        if (element) of.push_back(at_step(element));
    DesignProperty listed = property("of", ValueType::list, of);
    listed.values = "reference";
    out.push_back(std::move(listed));
    const bool valued = constraint->relation == shape::Relation::distance || constraint->relation == shape::Relation::radius || constraint->relation == shape::Relation::angle;
    if (valued) {
        const auto written = write_request({{"op", "part.constrain"}, {"part", called}, {"step", number}, {"constraint", id}, {"value", value_place}});
        DesignProperty value = constraint->value.parameter.empty() ? property("value", ValueType::number, json_number(constraint->value.number), written)
                                                                   : property("value", ValueType::text, constraint->value.parameter, written);
        value.unit = constraint->relation == shape::Relation::angle ? "deg" : "mm";
        out.push_back(std::move(value));
    }
    return out;
}

std::expected<meng::agent::Picture, std::string> Parts::preview(const meng::agent::PreviewAsk& ask) {
    refresh_for_reading();
    if (!ask.asset.empty()) return std::unexpected("a part has no assets");
    if (!ask.format.empty() && ask.format != "image/svg+xml") return std::unexpected(std::format("`{}`: a part draws image/svg+xml", ask.format));
    const std::string called = ask.at.empty() ? (state_->parts.empty() ? std::string{} : state_->parts.begin()->first) : words_of(ask.at).front();
    const auto found = state_->parts.find(called);
    if (found == state_->parts.end()) return std::unexpected(std::format("no part `{}`", called));
    if (!found->second.made) return std::unexpected(std::format("`{}` has no outline yet: {}", called, found->second.incomplete));
    const auto view = found->second.made->shape();
    const auto box = view->bounds();
    return meng::agent::Picture{.format = "image/svg+xml", .width = static_cast<std::uint32_t>(std::ceil(box.high.x - box.low.x)),
                                .height = static_cast<std::uint32_t>(std::ceil(box.high.y - box.low.y)), .bytes = shape::svg(found->second.made->region)};
}

std::expected<std::vector<std::string>, std::string> Parts::at(std::string_view of, double x, double y, double) {
    refresh_for_reading();
    const std::string called = of.empty() ? (state_->parts.empty() ? std::string{} : state_->parts.begin()->first) : words_of(of).front();
    const auto found = state_->parts.find(called);
    if (found == state_->parts.end() || !found->second.made) return std::vector<std::string>{};
    const geom::Region& region = found->second.made->region;
    if (region.contours.empty()) return std::vector<std::string>{};
    const auto box = found->second.made->shape()->bounds();
    // The picture's pixel as a place of the drawing: +Y turned up.
    const mlibs::shape::Vec2d place{box.low.x + x, box.high.y - y};
    double nearest = 1.0;  // a wall within a millimetre of the pixel
    std::string wall;
    for (const geom::Contour& contour : region.contours) {
        mlibs::shape::Vec2d from = contour.from;
        for (const geom::Edge& edge : contour.edges) {
            const double far = geom::distance_between(from, edge, place, {.kind = geom::Edge::Kind::line, .to = place}).length;
            if (far < nearest) nearest = far, wall = region.parts[edge.part];
            from = edge.to;
        }
    }
    if (!wall.empty()) return std::vector<std::string>{std::format("{}/faces/{}", called, wall)};
    if (geom::holds(region, place)) return std::vector<std::string>{std::format("{}/faces/top", called)};
    return std::vector<std::string>{};
}

}  // namespace mstudio::part
