// omui.viewdoc.design: the kinds of node with the requests that change the structure, and each node's properties —
// an element's from its component's contract, the runtime's own, and what else it has.
module omui.viewdoc.design;

import std;
import meng.agent;
import meng.agent.documents;
import mlibs.json;
import omui.view;

namespace omui::viewdoc::design {

namespace {

namespace documents = meng::agent::documents;
using meng::agent::DesignProperty;
using meng::agent::json_text;
using meng::agent::NodeKind;
using meng::agent::ValueType;
using mlibs::json::escape;
using mlibs::json::Node;

// ── kinds ──

constexpr std::string_view remove_request = R"({"op":"view.remove","node":{"$address":{}}})";
constexpr std::string_view move_request = R"({"op":"view.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})";
constexpr std::string_view copy_request = R"({"op":"view.insert","node":{"$parent":{}},"index":{"$index":{}},"from":{"$address":{}}})";
constexpr std::string_view element_request = R"({"op":"view.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"type":"text"}})";

NodeKind structural_kind(std::string_view kind, std::string_view summary, std::string_view insert, bool removed, bool moved) {
    NodeKind out{.kind = std::string(kind), .summary = std::string(summary), .insert = std::string(insert), .remove = {}, .move = {}, .duplicate = {}};
    if (removed) out.remove = remove_request, out.duplicate = copy_request;
    if (moved) out.move = move_request;
    return out;
}

// ── properties ──

bool fits(ValueType type, const Node& value) {
    switch (type) {
        case ValueType::number:  return value.is_number();
        case ValueType::integer: return value.is_integer();
        case ValueType::boolean: return value.is_boolean();
        case ValueType::text:
        case ValueType::path:
        case ValueType::choice:  return value.is_string();
        case ValueType::color:   return value.is_string() && value.text().value_or("").starts_with('#');
        case ValueType::list:    return value.is_array();
        default:                 return true;
    }
}

ValueType inferred(const Node& value) {
    if (value.is_number()) return ValueType::number;
    if (value.is_boolean()) return ValueType::boolean;
    if (value.is_string()) return value.text().value_or("").starts_with('#') ? ValueType::color : ValueType::text;
    return ValueType::json;
}

std::string json_of(const spec::DefaultValue& value) {
    using Kind = spec::DefaultValue::Kind;
    switch (value.kind) {
        case Kind::none:    return {};
        case Kind::boolean: return value.b ? "true" : "false";
        case Kind::integer: return std::to_string(value.i);
        case Kind::real:    return std::format("{}", value.d);
        case Kind::text:    return json_text(value.s);
        case Kind::list:    {
            std::string out = "[";
            for (const std::string_view one : value.list) out += (out.size() > 1 ? "," : "") + json_text(one);
            return out + "]";
        }
    }
    return {};
}

std::string words(std::span<const std::string_view> all) {
    std::string out;
    for (const std::string_view one : all) out += (out.empty() ? "" : " ") + std::string(one);
    return out;
}

// The words a choice has, or a property's type with no choices.
struct Shape {
    ValueType type = ValueType::json;
    std::string values;
    std::string fallback;  // JSON; empty: not said
};

// The properties of one node, gathered.
struct Gathered {
    const documents::Files& files;
    std::string_view address;
    std::vector<DesignProperty> out;

    bool has(std::string_view name) const { return std::ranges::contains(out, name, &DesignProperty::name); }
    // A constant (or none) of a shape.
    DesignProperty& add(std::string_view name, const Shape& shape, const Node& value, bool optional) {
        ValueType type = shape.type;
        std::string values = shape.values;
        const bool choice_missed = type == ValueType::choice && value && !std::ranges::contains(std::views::split(values, ' ') | std::ranges::to<std::vector<std::string>>(),
                                                                                              value.text().value_or(""));
        if ((value && !fits(type, value)) || choice_missed) type = inferred(value), values.clear();
        // A colour is one written as one; a theme's token is its name.
        if (!value && type == ValueType::color && !shape.fallback.starts_with("\"#")) type = ValueType::text;
        DesignProperty property = files.property(address, name, type, value, optional, std::move(values));
        if (!value && !shape.fallback.empty()) {
            const auto read = mlibs::json::Document::parse(shape.fallback, "fallback");
            if (read && fits(type, read->root())) property.fallback = shape.fallback;
        }
        out.push_back(std::move(property));
        return out.back();
    }
    // A property as an element gives it: a constant, or an expression, a binding or a message, shown by its text.
    void add_given(std::string_view name, const Shape& shape, const Node& value) {
        if (value.is_object())
            for (const std::string_view key : {"expr", "bind", "tr"})
                if (const Node text = value[key]) {
                    add(name, {ValueType::text, {}, {}}, text, true).unit = key;
                    return;
                }
        add(name, shape, value.is_object() && value["value"] ? value["value"] : value, true);
    }
    void read_only(std::string_view name, ValueType type, std::string value) {
        out.push_back({.name = std::string(name), .type = type, .value = std::move(value), .values = {}, .unit = {}, .write = {}, .computed = {}});
    }
};

Shape shape_of(const spec::PropInfo& prop) {
    Shape out{ValueType::json, {}, json_of(prop.default_value)};
    switch (prop.type) {
        case spec::PropType::boolean:     out.type = ValueType::boolean; break;
        case spec::PropType::i32:
        case spec::PropType::i64:         out.type = ValueType::integer; break;
        case spec::PropType::f64:         out.type = ValueType::number; break;
        case spec::PropType::string:      out.type = ValueType::text; break;
        case spec::PropType::color:       out.type = ValueType::color; break;
        case spec::PropType::path:        out.type = ValueType::path; break;
        case spec::PropType::choice:      out.type = ValueType::choice, out.values = words(prop.values); break;
        case spec::PropType::string_list: out.type = ValueType::list, out.values = "text"; break;
        case spec::PropType::any:         out.type = ValueType::json; break;
    }
    return out;
}

// What the runtime gives every element, offered whether it is set or not: the ones a layout and a look begin with.
struct Offered {
    std::string_view name;
    ValueType type;
    bool container;  // of a node that holds others
};
constexpr std::array<Offered, 9> offered{{
    {"label", ValueType::text, false},
    {"width", ValueType::number, false},
    {"height", ValueType::number, false},
    {"grow", ValueType::number, false},
    {"gap", ValueType::number, true},
    {"padding", ValueType::number, true},
    {"align", ValueType::text, true},
    {"justify", ValueType::text, true},
    {"background", ValueType::text, true},
}};

Shape shape_of_runtime(std::string_view name, ValueType type) {
    for (const ClosedSet& set : runtime_closed_sets())
        if (set.property == name) return {ValueType::choice, words(set.words), {}};
    return {type, {}, {}};
}

void element_properties(Gathered& gathered, const Item& item, const Node& node) {
    std::string types;
    for (const ComponentType* one : registered_types())
        if (one->name != "root") types += (types.empty() ? "" : " ") + std::string(one->name);
    const ComponentType* component = find_type(item.kind);
    gathered.add("type", {ValueType::choice, std::move(types), {}}, node["type"], false);
    gathered.add("id", {ValueType::text, {}, {}}, node["id"], true);
    const Node props = node["props"];
    if (component && component->contract)
        for (const spec::PropInfo& prop : component->contract->props)
            if (!gathered.has(prop.name)) gathered.add_given(prop.name, shape_of(prop), props[prop.name]);
    const bool container = !item.items.empty() || (component && (component->role == Role::group || component->role == Role::generic) && item.kind != "text");
    for (const Offered& one : offered)
        if ((!one.container || container) && !gathered.has(one.name)) gathered.add_given(one.name, shape_of_runtime(one.name, one.type), props[one.name]);
    if (props.is_object())
        for (const auto& [name, value] : props.members())
            if (!gathered.has(name)) gathered.add_given(name, shape_of_runtime(name, inferred(value)), value);
    const Node on = node["on"];
    std::vector<std::string> events;
    if (component && component->contract)
        for (const spec::EventInfo& event : component->contract->events) events.emplace_back(event.name);
    if (on.is_object())
        for (const auto& [name, value] : on.members())
            if (!std::ranges::contains(events, name)) events.push_back(name);
    for (const std::string& event : events) gathered.add("on." + event, {ValueType::json, {}, {}}, on[event], true);
}

Shape signal_value(std::string_view type) {
    if (type == "bool") return {ValueType::boolean, {}, {}};
    if (type == "int") return {ValueType::integer, {}, {}};
    if (type == "double") return {ValueType::number, {}, {}};
    if (type == "string") return {ValueType::text, {}, {}};
    return {ValueType::json, {}, {}};
}

constexpr std::string_view signal_types = "any bool double int list map string";
constexpr std::string_view interface_types = "any bool color enum f64 i32 i64 list<string> path string";

}  // namespace

std::vector<NodeKind> node_kinds(const std::set<std::string, std::less<>>& containers) {
    std::vector<NodeKind> out{
        structural_kind("document", "A view document", "", false, false),
        structural_kind("signals", "The document's signals", R"({"op":"view.insert","node":{"$parent":{}},"value":{"type":"string"}})", false, false),
        structural_kind("signal", "A value the view reads and writes", "", true, false),
        structural_kind("models", "The document's models", R"({"op":"view.insert","node":{"$parent":{}},"value":{"type":"row"}})", false, false),
        structural_kind("model", "Rows a list or a for shows", "", true, false),
        structural_kind("props", "A component's properties", R"({"op":"view.insert","node":{"$parent":{}},"value":{"type":"string"}})", false, false),
        structural_kind("prop", "A property of the component", "", true, false),
        structural_kind("if", "What is shown while a condition holds", "", true, true),
        structural_kind("then", "Shown while the condition holds", element_request, false, false),
        structural_kind("else", "Shown while it does not", element_request, false, false),
        structural_kind("for", "One element a row of a model", "", true, true),
        structural_kind("slot", "A place code fills", "", true, true),
    };
    // An else may be taken out, and not copied.
    out[9].remove = remove_request;
    for (const ComponentType* type : registered_types()) {
        if (type->name == "root") continue;
        std::string summary = type->contract && !type->contract->doc.empty() ? std::string(type->contract->doc) : std::format("A {}", type->name);
        out.push_back(structural_kind(type->name, summary, containers.contains(type->name) ? element_request : std::string_view(), true, true));
    }
    return out;
}

std::vector<DesignProperty> node_properties(const documents::Files& files, std::string_view address, const Item& document, const Item& item, const Node& root) {
    Gathered gathered{files, address, {}};
    const Node node = root.at(item.pointer);
    const auto member = [&](std::string_view name, const Shape& shape, bool optional) -> DesignProperty& { return gathered.add(name, shape, node[name], optional); };
    if (is_element(item.kind)) {
        element_properties(gathered, item, node);
    } else if (item.kind == "document") {
        member("name", {ValueType::text, {}, {}}, true);
        member("notes", {ValueType::text, {}, {}}, true);
    } else if (item.kind == "signal") {
        member("type", {ValueType::choice, std::string(signal_types), {}}, false);
        member("value", signal_value(node["type"].text().value_or("")), true);
        member("provided", {ValueType::boolean, {}, "false"}, true);
    } else if (item.kind == "model") {
        gathered.add("type", {ValueType::text, {}, {}}, node.is_string() ? node : node["type"], false);
    } else if (item.kind == "prop") {
        member("type", {ValueType::choice, std::string(interface_types), {}}, false);
        member("default", {ValueType::json, {}, {}}, true);
        member("bindable", {ValueType::boolean, {}, "false"}, true);
        member("values", {ValueType::list, "text", {}}, true);
        member("doc", {ValueType::text, {}, {}}, true);
    } else if (item.kind == "if") {
        member("if", {ValueType::text, {}, {}}, false).unit = "expr";
    } else if (item.kind == "for") {
        member("for", {ValueType::text, {}, {}}, false);
        std::string models;
        for (const Item& section : document.items)
            if (section.kind == "models")
                for (const Item& one : section.items) models += (models.empty() ? "" : " ") + one.word;
        member("in", {ValueType::choice, std::move(models), {}}, false);
        member("where", {ValueType::text, {}, {}}, true).unit = "expr";
    } else if (item.kind == "slot") {
        member("slot", {ValueType::text, {}, {}}, false);
    }
    return std::move(gathered.out);
}

}  // namespace omui::viewdoc::design
