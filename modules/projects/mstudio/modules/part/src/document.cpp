// mstudio.part:document — part@1 read with every problem at its pointer, and written in one form.
module mstudio.part;

import std;
import mlibs.geom;
import mlibs.json;
import mlibs.math;
import mlibs.shape;
import mlibs.xdef;
import nlohmann.json;

namespace mstudio::part {

namespace {

namespace shape = mlibs::shape;
namespace geom = mlibs::geom;
using Node = mlibs::json::Node;
using Json = nlohmann::ordered_json;

constexpr std::array<std::string_view, 4> kind_names{"point", "line", "arc", "circle"};

// Reading: each problem noted where it is, and reading goes on.
struct Reader {
    const mlibs::json::Document&      document;
    std::vector<mlibs::json::Problem> problems;

    void wrong(const Node& at, std::string message, std::string hint = {}) { problems.push_back(document.problem(at, std::move(message), std::move(hint))); }
    // An object with no member it may not have.
    bool object(const Node& at, std::initializer_list<std::string_view> members, std::string_view what) {
        if (!at.is_object()) {
            wrong(at, std::format("{} is an object", what));
            return false;
        }
        for (const auto& [key, value] : at.members())
            if (std::ranges::find(members, key) == members.end()) {
                std::string allowed;
                for (const std::string_view each : members) allowed += std::format("{}{}", allowed.empty() ? "" : ", ", each);
                wrong(value, std::format("`{}` is no member of {}", key, what), std::format("it has {}", allowed));
            }
        return true;
    }
    std::optional<double> number(const Node& at, std::string_view what) {
        const auto value = at.number();
        if (value && std::isfinite(*value)) return value;
        wrong(at, std::format("{} is a finite number", what));
        return std::nullopt;
    }
    std::optional<shape::Id> id(const Node& at, std::string_view what) {
        const auto value = at.integer();
        if (value && *value > 0 && *value <= std::numeric_limits<shape::Id>::max()) return static_cast<shape::Id>(*value);
        wrong(at, std::format("{} is a whole number above 0", what));
        return std::nullopt;
    }
    std::optional<mlibs::math::Vec2d> place(const Node& at) {
        const auto items = at.items();
        if (items.size() == 2 && items[0].number() && items[1].number() && std::isfinite(*items[0].number()) && std::isfinite(*items[1].number()))
            return mlibs::math::Vec2d{*items[0].number(), *items[1].number()};
        wrong(at, "a place is [x, y]");
        return std::nullopt;
    }
    std::vector<shape::Parameter> parameters(const Node& at) {
        std::vector<shape::Parameter> out;
        if (!at) return out;
        if (!at.is_object()) {
            wrong(at, "`parameters` is an object: a name and its number each");
            return out;
        }
        for (const auto& [name, value] : at.members()) {
            if (name.empty()) wrong(value, "a parameter has a name");
            if (const auto read = number(value, std::format("the parameter `{}`", name))) out.push_back({name, *read});
        }
        return out;
    }
    std::optional<shape::Value> value(const Node& at, std::string_view what) {
        if (at.is_string() && !at.text()->empty()) return shape::Value(*at.text());
        if (at.number() && std::isfinite(*at.number())) return shape::Value(*at.number());
        wrong(at, std::format("{} is a number, or a parameter's name", what));
        return std::nullopt;
    }

    shape::Sketch sketch(const Node& at) {
        shape::Sketch out;
        if (!object(at, {"elements", "constraints", "parameters"}, "a sketch")) return out;
        std::set<shape::Id> ids;
        const auto unique = [&](const Node& number_at, shape::Id number_given) {
            if (!ids.insert(number_given).second) wrong(number_at, std::format("{} is the number of another element or constraint", number_given), "each has its own");
        };
        if (!at["elements"].is_array()) wrong(at["elements"], "`elements` is a list");
        for (const Node& each : at["elements"].items()) {
            if (!object(each, {"id", "kind", "of", "at", "radius", "clockwise", "name"}, "an element")) continue;
            shape::Element element;
            const std::string kind = each["kind"].text().value_or("");
            const auto found = std::ranges::find(kind_names, kind);
            if (found == kind_names.end()) {
                wrong(each["kind"], std::format("`{}` is no kind of element", kind), "point, line, arc or circle");
                continue;
            }
            element.kind = static_cast<shape::Kind>(found - kind_names.begin());
            const auto number_given = id(each["id"], "`id`");
            if (!number_given) continue;
            element.id = *number_given;
            unique(each["id"], element.id);
            if (const Node name = each["name"]) {
                element.name = name.text().value_or("");
                if (element.name.empty() || element.name.contains('/') || element.name == "top" || element.name == "bottom")
                    wrong(name, "a name is a word, not `top` or `bottom` (a plate's faces) and with no `/`");
            }
            const std::size_t ends = element.kind == shape::Kind::line ? 2 : element.kind == shape::Kind::arc ? 3 : element.kind == shape::Kind::circle ? 1 : 0;
            if (ends) {
                const auto items = each["of"].items();
                if (items.size() != ends) wrong(each["of"], std::format("`of` names its {} point{}", ends, ends > 1 ? "s" : ""), element.kind == shape::Kind::arc ? "[middle, start, end]" : "");
                for (std::size_t which = 0; which < std::min(items.size(), ends); ++which)
                    if (const auto point = id(items[which], "a point's number")) element.of[which] = *point;
            }
            if (element.kind == shape::Kind::point)
                if (const auto where = place(each["at"])) element.at = *where;
            if (element.kind == shape::Kind::circle)
                if (const auto radius = number(each["radius"], "`radius`")) {
                    element.radius = *radius;
                    if (!(*radius > 0)) wrong(each["radius"], "a circle's radius is above 0");
                }
            if (const Node clockwise = each["clockwise"]) {
                if (element.kind != shape::Kind::arc || !clockwise.boolean()) wrong(clockwise, "`clockwise` is true or false, an arc's");
                else element.clockwise = *clockwise.boolean();
            }
            out.elements.push_back(std::move(element));
        }
        // What an element is made of is a point of this sketch.
        for (const Node& each : at["elements"].items()) {
            const Node of = each["of"];
            for (const Node& point : of.items())
                if (const auto number_given = point.integer())
                    if (const shape::Element* there = out.element(static_cast<shape::Id>(*number_given)); !there || there->kind != shape::Kind::point)
                        wrong(point, std::format("{} is not a point of this sketch", *number_given));
        }
        if (const Node constraints = at["constraints"]) {
            if (!constraints.is_array()) wrong(constraints, "`constraints` is a list");
            for (const Node& each : constraints.items()) {
                if (!object(each, {"id", "relation", "of", "value"}, "a constraint")) continue;
                shape::Constraint constraint;
                const std::string relation = each["relation"].text().value_or("");
                std::optional<shape::Relation> found;
                for (int at_relation = 0; at_relation <= static_cast<int>(shape::Relation::fixed); ++at_relation)
                    if (shape::name_of(static_cast<shape::Relation>(at_relation)) == relation) found = static_cast<shape::Relation>(at_relation);
                if (!found) {
                    wrong(each["relation"], std::format("`{}` is no relation", relation), "coincident, horizontal, vertical, parallel, equal, tangent, distance, radius, angle or fixed");
                    continue;
                }
                constraint.relation = *found;
                const auto number_given = id(each["id"], "`id`");
                if (!number_given) continue;
                constraint.id = *number_given;
                unique(each["id"], constraint.id);
                const auto items = each["of"].items();
                if (items.empty() || items.size() > 2) wrong(each["of"], "`of` names one or two elements");
                for (std::size_t at_item = 0; at_item < std::min<std::size_t>(items.size(), 2); ++at_item)
                    if (const auto element = id(items[at_item], "an element's number")) {
                        constraint.of[at_item] = *element;
                        if (!out.element(*element)) wrong(items[at_item], std::format("there is no element {}", *element));
                    }
                const bool valued = constraint.relation == shape::Relation::distance || constraint.relation == shape::Relation::radius || constraint.relation == shape::Relation::angle;
                if (valued) {
                    if (const auto read = value(each["value"], std::format("`value` of a {}", relation))) constraint.value = *read;
                } else if (each["value"]) {
                    wrong(each["value"], std::format("a {} takes no value", relation), "leave it out");
                }
                out.constraints.push_back(std::move(constraint));
            }
        }
        out.parameters = parameters(at["parameters"]);
        return out;
    }

    geom::Region region(const Node& at) {
        if (!object(at, {"path", "parts"}, "a region")) return {};
        const auto path = at["path"].text();
        if (!path) {
            wrong(at["path"], "`path` is SVG path data");
            return {};
        }
        std::vector<std::string> names;
        if (const Node parts = at["parts"]) {
            if (!parts.is_array()) wrong(parts, "`parts` is a list: a name for each edge the path draws");
            for (const Node& each : parts.items()) {
                if (!each.text() || each.text()->contains('/')) wrong(each, "a part's name, with no `/`");
                names.push_back(each.text().value_or(""));
            }
        }
        auto read = geom::region_of(*path, names);
        if (!read) {
            wrong(at["path"], read.error());
            return {};
        }
        return std::move(*read);
    }

    shape::Steps steps(const Node& root) {
        shape::Steps out;
        if (!object(root, {"$format", "thickness", "parameters", "steps"}, "a part")) return out;
        if (const auto format = mlibs::xdef::format_problem(root["$format"].text(), "part", 1)) wrong(root["$format"], *format, "\"$format\": \"part@1\"");
        if (const Node thickness = root["thickness"]) {
            if (const auto read = value(thickness, "`thickness`")) out.thickness = *read;
            if (thickness.number() && *thickness.number() < 0) wrong(thickness, "a thickness is 0 (flat) or more");
        }
        out.parameters = parameters(root["parameters"]);
        if (!root["steps"].is_array()) wrong(root["steps"], "`steps` is a list");
        for (const Node& each : root["steps"].items()) {
            if (!object(each, {"name", "how", "sketch", "region"}, "a step")) continue;
            shape::Step step;
            if (const Node name = each["name"]) {
                step.name = name.text().value_or("");
                if (step.name.empty() || step.name.contains('/') || step.name.contains('.')) wrong(name, "a step's name is a word with no `/` and no `.`");
            }
            if (const Node how = each["how"]) {
                const auto found = geom::combine_named(how.text().value_or(""));
                if (found) step.how = *found;
                else wrong(how, std::format("`{}` is no way of combining", how.text().value_or("")), "unite, subtract, intersect or exclude");
            }
            const Node sketch_at = each["sketch"], region_at = each["region"];
            if (static_cast<bool>(sketch_at) == static_cast<bool>(region_at)) {
                wrong(each, "a step draws a `sketch` or a `region`, one of them");
                continue;
            }
            if (sketch_at) step.drawn = sketch(sketch_at);
            else step.drawn = region(region_at);
            out.steps.push_back(std::move(step));
        }
        // A dimension's or the thickness's parameter is one of the part's or its sketch's.
        std::size_t at_step = 0;
        for (const Node& each : root["steps"].items()) {
            if (at_step >= out.steps.size()) break;
            const auto* drawn = std::get_if<shape::Sketch>(&out.steps[at_step].drawn);
            ++at_step;
            if (!drawn) continue;
            const Node constraints = each["sketch"]["constraints"];
            for (const Node& constraint : constraints.items()) {
                const Node value_at = constraint["value"];
                const auto name = value_at.text();
                if (!name) continue;
                const auto named = [&](const shape::Parameter& parameter) { return parameter.name == *name; };
                if (!std::ranges::any_of(out.parameters, named) && !std::ranges::any_of(drawn->parameters, named))
                    wrong(value_at, std::format("there is no parameter `{}`", *name), "name one of `parameters`, or a number");
            }
        }
        if (const auto name = root["thickness"].text(); name && !std::ranges::any_of(out.parameters, [&](const shape::Parameter& parameter) { return parameter.name == *name; }))
            wrong(root["thickness"], std::format("there is no parameter `{}`", *name), "name one of `parameters`, or a number");
        return out;
    }
};

// A number as it is written: a whole one with no point (the same number read back).
Json number(double value) {
    if (value == 0) return Json(0);
    if (value == std::trunc(value) && std::abs(value) < 9007199254740992.0) return Json(static_cast<std::int64_t>(value));
    return Json(value);
}
Json value_of(const shape::Value& value) { return value.parameter.empty() ? number(value.number) : Json(value.parameter); }
std::string parameters_text(const std::vector<shape::Parameter>& parameters) {
    std::string out = "{";
    for (const shape::Parameter& parameter : parameters) out += std::format("{}{}: {}", out.size() > 1 ? ", " : "", Json(parameter.name).dump(), number(parameter.value).dump());
    return out + "}";
}
// An object on one line, its members spaced.
std::string line_of(const Json& object) {
    std::string out = "{";
    for (const auto& item : object.items()) {
        const Json& value = item.value();
        std::string written = value.dump();
        if (value.is_array()) {
            written = "[";
            for (std::size_t at = 0; at < value.size(); ++at) written += (at ? ", " : "") + value[at].dump();
            written += "]";
        }
        out += std::format("{}\"{}\": {}", out.size() > 1 ? ", " : "", item.key(), written);
    }
    return out + "}";
}
// A list, a line each, at `indent`.
std::string list_of(const std::vector<Json>& items, std::string_view indent) {
    if (items.empty()) return "[]";
    std::string out = "[\n";
    for (std::size_t at = 0; at < items.size(); ++at) out += std::format("{}  {}{}\n", indent, line_of(items[at]), at + 1 < items.size() ? "," : "");
    return out + std::string(indent) + "]";
}

std::string step_text(const shape::Step& step, std::size_t at) {
    std::string head;
    if (!step.name.empty()) head += std::format("\"name\": {}, ", Json(step.name).dump());
    if (step.how != geom::Combine::unite && at) head += std::format("\"how\": \"{}\", ", geom::name_of(step.how));
    if (const auto* region = std::get_if<geom::Region>(&step.drawn)) {
        const std::vector<std::string> names = geom::names_of(*region);
        std::string parts = "[";
        for (std::size_t each = 0; each < names.size(); ++each) parts += (each ? ", " : "") + Json(names[each]).dump();
        return std::format("    {{{}\"region\": {{\"path\": {}, \"parts\": {}]}}}}", head, Json(geom::text_of(*region)).dump(), parts);
    }
    const shape::Sketch& sketch = std::get<shape::Sketch>(step.drawn);
    std::vector<Json> elements, constraints;
    for (const shape::Element& element : sketch.elements) {
        Json one{{"id", element.id}, {"kind", kind_names[static_cast<std::size_t>(element.kind)]}};
        const std::size_t ends = element.kind == shape::Kind::line ? 2 : element.kind == shape::Kind::arc ? 3 : element.kind == shape::Kind::circle ? 1 : 0;
        if (element.kind == shape::Kind::point) one["at"] = Json::array({number(element.at.x), number(element.at.y)});
        if (ends) one["of"] = Json(std::vector<shape::Id>(element.of.begin(), element.of.begin() + static_cast<std::ptrdiff_t>(ends)));
        if (element.kind == shape::Kind::circle) one["radius"] = number(element.radius);
        if (element.clockwise) one["clockwise"] = true;
        if (!element.name.empty()) one["name"] = element.name;
        elements.push_back(std::move(one));
    }
    for (const shape::Constraint& constraint : sketch.constraints) {
        Json one{{"id", constraint.id}, {"relation", shape::name_of(constraint.relation)}};
        one["of"] = constraint.of[1] ? Json::array({constraint.of[0], constraint.of[1]}) : Json::array({constraint.of[0]});
        if (constraint.relation == shape::Relation::distance || constraint.relation == shape::Relation::radius || constraint.relation == shape::Relation::angle) one["value"] = value_of(constraint.value);
        constraints.push_back(std::move(one));
    }
    std::string own = sketch.parameters.empty() ? std::string() : std::format(",\n      \"parameters\": {}", parameters_text(sketch.parameters));
    return std::format("    {{{}\"sketch\": {{\n      \"elements\": {},\n      \"constraints\": {}{}\n    }}}}", head, list_of(elements, "      "), list_of(constraints, "      "), own);
}

}  // namespace

std::expected<shape::Steps, std::vector<mlibs::json::Problem>> read_part(std::string_view text, std::string file) {
    auto document = mlibs::json::Document::parse(text, std::move(file));
    if (!document) return std::unexpected(std::vector{document.error()});
    Reader reader{*document, {}};
    shape::Steps out = reader.steps(document->root());
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return out;
}

std::string write_part(const shape::Steps& steps) {
    std::string out = std::format("{{\n  \"$format\": \"part@1\",\n  \"thickness\": {},\n  \"parameters\": {},\n  \"steps\": [", value_of(steps.thickness).dump(), parameters_text(steps.parameters));
    for (std::size_t at = 0; at < steps.steps.size(); ++at) out += std::format("{}\n{}", at ? "," : "", step_text(steps.steps[at], at));
    out += steps.steps.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return out;
}

}  // namespace mstudio::part
