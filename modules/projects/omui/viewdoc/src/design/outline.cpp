// omui.viewdoc.design: the tree of a document's nodes (see outline.cppm).
module omui.viewdoc.design;

import std;
import mlibs.json;
import omui.viewdoc;

namespace omui::viewdoc::design {

namespace {

using mlibs::json::escape;
using mlibs::json::Node;

std::string shown(const Node& value) {
    if (const auto text = value.text()) return std::format("\"{}\"", *text);
    if (value.is_object()) {
        if (const auto expr = value["expr"].text()) return "= " + *expr;
        if (const auto bind = value["bind"].text()) return "bind " + *bind;
        if (const auto key = value["tr"].text()) return "tr " + *key;
        if (const Node constant = value["value"]) return shown(constant);
    }
    return value.dump();
}

// An element by its name here — its id without its holder's before it — and the words written in it; one without an id
// by its kind and what it shows.
std::string element_label(const Node& node, std::string_view type, std::string_view holder) {
    std::string id = node["id"].text().value_or("");
    if (!holder.empty() && id.size() > holder.size() + 1 && id.starts_with(holder) && id[holder.size()] == '.') id.erase(0, holder.size() + 1);
    const Node props = node["props"];
    for (const std::string_view each : {"text", "label", "title", "placeholder"}) {
        const Node value = props[each];
        if (!value) continue;
        if (id.empty()) return std::format("{} {}", type, shown(value));
        if (const auto words = value.text(); words && *words != id) return std::format("{} \"{}\"", id, *words);
        break;
    }
    return id.empty() ? std::string(type) : id;
}

Item element(const Node& node, std::string pointer, std::string word, std::string_view holder);

// The elements of an array, each a word: its id where it has one that no one else's place is, else its place.
std::vector<Item> elements(const Node& list, const std::string& pointer, bool top, std::string_view holder) {
    std::vector<Node> nodes;
    if (list.is_array()) nodes = list.items();
    else if (list) nodes = {list};
    std::vector<std::string> ids;
    for (const Node& one : nodes) ids.emplace_back(one["id"].text().value_or(""));
    std::vector<std::string> words = place_words(ids, top);
    std::vector<Item> out;
    for (std::size_t index = 0; index < nodes.size(); ++index)
        out.push_back(element(nodes[index], list.is_array() ? std::format("{}/{}", pointer, index) : pointer, std::move(words[index]), holder));
    return out;
}

// `holder`: the id of the nearest element it is in.
Item element(const Node& node, std::string pointer, std::string word, std::string_view holder) {
    Item out{.word = std::move(word), .kind = {}, .label = {}, .pointer = pointer, .inside = std::nullopt, .items = {}};
    if (const Node condition = node["if"]) {
        out.kind = "if";
        out.label = "if " + condition.text().value_or(condition.dump());
        for (const std::string_view branch : {"then", "else"}) {
            const std::string at = std::format("{}/{}", pointer, branch);
            Item one{.word = std::string(branch), .kind = std::string(branch), .label = std::string(branch), .pointer = at, .inside = at, .items = {}};
            one.items = elements(node[branch], at, false, holder);
            out.items.push_back(std::move(one));
        }
        return out;
    }
    if (const Node variable = node["for"]) {
        out.kind = "for";
        out.label = std::format("for {} in {}", variable.text().value_or("?"), node["in"].text().value_or("?"));
        out.items = elements(node["body"], pointer + "/body", false, holder);
        return out;
    }
    if (const Node slot = node["slot"]) {
        out.kind = "slot";
        out.label = "slot " + slot.text().value_or("");
        return out;
    }
    out.kind = node["type"].text().value_or("box");
    out.label = element_label(node, out.kind, holder);
    out.inside = pointer + "/children";
    const std::string id = node["id"].text().value_or(std::string(holder));
    out.items = elements(node["children"], pointer + "/children", false, id);
    return out;
}

// A section: the members of an object, a node each.
Item section(std::string_view name, std::string_view kind, const Node& value, std::string pointer) {
    Item out{.word = std::string(name), .kind = std::string(name), .label = std::string(name), .pointer = pointer, .inside = pointer, .items = {}};
    if (!value.is_object()) return out;
    for (const auto& [key, one] : value.members()) {
        std::string label = key;
        if (kind == "model") {
            const auto row = one.text() ? one.text() : one["type"].text();
            if (row) label += ": " + *row;
        } else {
            if (const auto type = one["type"].text()) label += ": " + *type;
            if (one["provided"].boolean().value_or(false)) label += " (provided)";
        }
        out.items.push_back(
            {.word = key, .kind = std::string(kind), .label = std::move(label), .pointer = std::format("{}/{}", pointer, escape(key)), .inside = std::nullopt, .items = {}});
    }
    return out;
}

}  // namespace

Item outline(const Node& root, std::string_view stem) {
    const bool component = static_cast<bool>(root["component"]);
    const std::string body = component ? "/component" : "/view";
    const Node document = root.at(body);
    Item out{.word = std::string(stem), .kind = "document", .label = {}, .pointer = body, .inside = std::nullopt, .items = {}};
    out.label = document["name"].text().value_or(std::string(stem));
    if (const Node first = document["root"]) out.items = elements(first, body + "/root", true, {});
    out.items.push_back(section("signals", "signal", document["signals"], body + "/signals"));
    out.items.push_back(section("models", "model", document["models"], body + "/models"));
    if (component) out.items.push_back(section("props", "prop", document["interface"]["props"], body + "/interface/props"));
    return out;
}

std::pair<const Item*, const Item*> find_held(const Item& document, std::span<const std::string> inside) {
    const Item* holder = nullptr;
    const Item* at = &document;
    for (const std::string& word : inside) {
        const auto found = std::ranges::find(at->items, word, &Item::word);
        if (found == at->items.end()) return {nullptr, nullptr};
        holder = at;
        at = &*found;
    }
    return {at, holder};
}

const Item* find(const Item& document, std::span<const std::string> inside) { return find_held(document, inside).first; }

bool structural(std::string_view kind) noexcept {
    constexpr std::array<std::string_view, 12> names{"document", "signals", "signal", "models", "model", "props", "prop", "if", "then", "else", "for", "slot"};
    return std::ranges::contains(names, kind);
}

bool is_element(std::string_view kind) noexcept { return !structural(kind); }

}  // namespace omui::viewdoc::design
