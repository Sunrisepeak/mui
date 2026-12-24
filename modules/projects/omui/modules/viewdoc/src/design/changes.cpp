// omui.viewdoc.design: a designed change — by a node's address — as changes at JSON pointers, which
// meng.agent.documents splices into the document's text.
module omui.viewdoc.design;

import std;
import meng.agent;
import meng.agent.documents;
import mlibs.json;
import omui.view;

namespace omui::viewdoc::design {

namespace {

namespace documents = meng::agent::documents;
using meng::agent::json_text;
using mlibs::json::escape;
using mlibs::json::Node;

using Steps = std::expected<std::vector<std::string>, std::string>;

std::string set_request(const std::string& file, const std::string& pointer, std::string_view value) {
    return std::format(R"({{"op":"view.set","file":{},"pointer":{},"value":{}}})", json_text(file), json_text(pointer), value);
}

// Where `set` of a property of an element writes: its id and type, a handler, else a property.
Steps set_element(const std::string& file, const std::string& at, const Node& root, std::string_view property, const Node& value) {
    const std::string written = value.dump();
    if (property == "id" || property == "type") return std::vector{set_request(file, std::format("{}/{}", at, property), written)};
    const bool handler = property.starts_with("on.");
    const std::string_view name = handler ? property.substr(3) : property;
    const std::string holder = at + (handler ? "/on" : "/props");
    const Node all = root.at(holder);
    // The object is made with its first member; nothing to take out of one that is not there.
    if (!all)
        return std::vector{set_request(file, holder, value.is_null() ? std::string("null") : std::format("{{{}:{}}}", json_text(name), written))};
    std::string pointer = std::format("{}/{}", holder, escape(name));
    const Node now = handler ? Node{} : all[name];
    if (now.is_object()) {
        // A new text of an expression, a binding or a message is written inside it, as its author wrote it.
        if (value.is_string())
            for (const std::string_view key : {"expr", "bind", "tr"})
                if (now[key]) return std::vector{set_request(file, std::format("{}/{}", pointer, key), written)};
        if (now["value"] && !value.is_object() && !value.is_null()) pointer += "/value";
    }
    return std::vector{set_request(file, pointer, written)};
}

Steps set(const std::string& file, const Item& item, const Node& asked, const Node& root) {
    const auto property = asked["property"].text();
    const Node value = asked["value"];
    if (!property || property->empty() || !value) return std::vector<std::string>{};  // refused as asked
    const std::string_view name = *property;
    if (is_element(item.kind)) return set_element(file, item.pointer, root, name, value);
    const auto one = [&](std::string_view member) { return std::vector{set_request(file, std::format("{}/{}", item.pointer, member), value.dump())}; };
    const auto among = [&](std::initializer_list<std::string_view> names) { return std::ranges::contains(names, name); };
    if (item.kind == "model" && name == "type")
        return root.at(item.pointer).is_string() ? std::vector{set_request(file, item.pointer, value.dump())} : one("type");
    if ((item.kind == "document" && among({"name", "notes"})) || (item.kind == "if" && among({"if"})) || (item.kind == "for" && among({"for", "in", "where"})) ||
        (item.kind == "slot" && among({"slot"})) || (item.kind == "signal" && among({"type", "value", "provided"})) ||
        (item.kind == "prop" && among({"type", "default", "bindable", "values", "doc"})))
        return one(name);
    return std::unexpected(std::format("a {} has no property `{}` to set (ask `props`)", item.kind, name));
}

// A name no member of `section` has yet: `wanted`, else with a number after it.
std::string free_name(const Node& section, const std::string& wanted) {
    std::string name = wanted;
    for (int counter = 2; section[name]; ++counter) name = std::format("{}-{}", wanted, counter);
    return name;
}

// A signal, model or property into its section: members of an object, by name.
Steps insert_member(const std::string& file, const Item& section, const Node& asked, const Node& root, const Item& document) {
    const Node from_value = asked["value"];
    Node value = from_value;
    std::string wanted = section.kind == "models" ? "rows" : "value";
    if (const auto from = asked["from"].text()) {
        const documents::Address source = documents::split(*from);
        const Item* item = find(document, source.inside);
        if (source.stem != document.word || !item || std::format("{}s", item->kind) != section.kind)
            return std::unexpected(std::format("`{}` is no {} of this document: it is not copied", *from, section.kind.substr(0, section.kind.size() - 1)));
        value = root.at(item->pointer);
        wanted = item->word;
    } else if (const auto name = value["name"].text()) {
        wanted = *name;
    }
    if (!value) return std::unexpected(std::format("`view.insert` needs `value` (or `from`)"));
    std::string body = value.dump();
    if (value.is_object()) {
        body = "{";
        for (const auto& [key, member] : value.members())
            if (key != "name") body += std::format("{}{}:{}", body.size() > 1 ? "," : "", json_text(key), member.dump());
        body += "}";
    }
    const Node all = root.at(section.pointer);
    const std::string name = free_name(all, wanted);
    if (!all) return std::vector{set_request(file, section.pointer, std::format("{{{}:{}}}", json_text(name), body))};
    return std::vector{set_request(file, std::format("{}/{}", section.pointer, escape(name)), body)};
}

// A component's name as a person reads it: "text_box" → "Text box".
std::string title(std::string_view type) {
    std::string out(type);
    std::ranges::replace(out, '_', ' ');
    if (!out.empty() && out[0] >= 'a' && out[0] <= 'z') out[0] = static_cast<char>(out[0] - 'a' + 'A');
    return out;
}

// What a new element that says nothing of its content shows, so that it is seen: a text its word, a button its name.
std::optional<std::pair<std::string, std::string>> content(std::string_view type) {
    if (type == "text") return std::pair<std::string, std::string>{"text", "Text"};
    const ComponentType* component = find_type(type);
    if (!component || !component->contract) return std::nullopt;
    for (const std::string_view name : {"label", "text"})
        if (const auto* prop = component->contract->prop(name); prop && prop->type == spec::PropType::string)
            return std::pair{std::string(name), title(type)};
    return std::nullopt;
}

using Ids = std::set<std::string, std::less<>>;

// The ids there are below a node, each an element's.
void ids_below(const Node& node, Ids& out) {
    if (node.is_array())
        for (const Node& each : node.items()) ids_below(each, out);
    if (!node.is_object()) return;
    if (const auto id = node["id"].text(); id && node["type"].text()) out.insert(*id);
    for (const std::string_view held : {"children", "then", "else", "body"}) ids_below(node[held], out);
}

// What is put in, every element of it with an id: the one it was given, else its kind — below another, that one's id
// before it (`bar.undo.icon`) — with a number after it where that is taken. So each has an address of its own, whoever
// puts something beside it. What a `for` repeats has none: a row is named by its key.
std::string with_ids(const Node& value, std::string_view holder, Ids& taken, bool row = false) {
    if (value.is_array()) {
        std::string out = "[";
        for (const Node& each : value.items()) out += (out.size() > 1 ? "," : "") + with_ids(each, holder, taken, row);
        return out + "]";
    }
    if (!value.is_object()) return value.dump();
    std::string out = "{", id;
    const auto put = [&out](std::string_view key, std::string_view json) { out += std::format("{}{}:{}", out.size() > 1 ? "," : "", json_text(key), json); };
    if (const auto type = value["type"].text()) {
        id = value["id"].text().value_or("");
        if (id.empty() && row) id = std::format("{}.{}", holder, *type);  // what is in it is named below it
        else if (id.empty()) {
            std::string kind = *type;
            std::ranges::replace(kind, '_', '-');
            const std::string wanted = holder.empty() ? kind : std::format("{}.{}", holder, kind);
            id = wanted;
            for (int counter = 2; taken.contains(id); ++counter) id = std::format("{}-{}", wanted, counter);
        }
        taken.insert(id);
        put("type", json_text(*type));
        if (!row) put("id", json_text(id));
    }
    for (const auto& [key, member] : value.members()) {
        if (key == "type" || key == "id") continue;
        const bool holds = key == "children" || key == "then" || key == "else" || key == "body";
        put(key, holds ? with_ids(member, id.empty() ? holder : std::string_view(id), taken, key == "body") : member.dump());
    }
    return out + "}";
}

// A new element with content where it says none, and an id for all of it.
std::string completed(const Node& value, const Node& root) {
    Ids taken;
    for (const std::string_view body : {"view", "component"}) ids_below(root[body]["root"], taken);
    std::string out = with_ids(value, {}, taken);
    if (value["props"] || value["children"]) return out;
    if (const auto shown = content(value["type"].text().value_or(""))) out.insert(out.size() - 1, std::format(R"(,"props":{{{}:{}}})", json_text(shown->first), json_text(shown->second)));
    return out;
}

Steps insert(const std::string& file, const std::string& address, const Item& item, const Item& document, const Node& asked, const Node& root) {
    if (item.kind == "if") return std::unexpected(std::format("`{0}` is an if: insert into `{0}/then` or `{0}/else`", address));
    if (item.kind == "for") return std::unexpected(std::format("`{}` is a for: it has one element, insert into that one", address));
    if (item.kind == "signals" || item.kind == "models" || item.kind == "props") return insert_member(file, item, asked, root, document);
    if (!item.inside) return std::unexpected(std::format("`{}` takes nothing inside it: insert into an element, a then, an else or a section", address));
    auto place = asked["index"].integer();
    if (const auto before = asked["before"].text()) {
        const std::string_view word = std::string_view(*before).substr(before->rfind('/') + 1);
        const auto found = std::ranges::find(item.items, word, &Item::word);
        if (found == item.items.end()) return std::unexpected(std::format("`{}` holds no `{}` to go before (ask `tree`)", address, word));
        place = found - item.items.begin();
    }
    const std::string index = place ? std::format(R"("index":{},)", *place) : std::string();
    if (const auto from = asked["from"].text())  // a copy, as it is written
        return asked["before"] ? Steps(std::vector{std::format(R"({{"op":"view.insert","node":{},{}"from":{}}})", json_text(address), index, json_text(*from))}) : Steps(std::vector<std::string>{});
    const Node value = asked["value"];
    if (!value) return std::vector<std::string>{};  // refused as asked
    const std::string written = value.is_object() ? completed(value, root) : value.dump();
    return std::vector{std::format(R"({{"op":"view.insert","file":{},"pointer":{},{}"value":{}}})", json_text(file), json_text(*item.inside), index, written)};
}

// Why a node may not be taken from where it is (none: it may).
std::optional<std::string> fixed_place(const std::string& address, const Item& item, const Item* holder) {
    if (item.kind == "document") return std::format("`{}` is the document itself", address);
    if (item.kind == "signals" || item.kind == "models" || item.kind == "props") return std::format("`{}` is a section of its document", address);
    if (item.kind == "then") return std::format("`{}` is what an if shows: remove the if", address);
    if (holder && holder->kind == "document") return std::format("`{}` is the root of the view: there is one", address);
    if (holder && holder->kind == "for") return std::format("`{}` is what a for repeats: it has one", address);
    return std::nullopt;
}

}  // namespace

Steps steps(std::string_view verb, const Node& asked, const Node& root, std::string_view suffix) {
    if (verb == "rename") return std::unexpected(std::string("a view's names are not renamed here: set the `id`, or edit the source"));
    const auto node = asked["node"].text();
    if (!node) return std::vector<std::string>{};  // by file and pointer: as it is
    const documents::Address address = documents::split(*node);
    const Item document = outline(root, address.stem);
    const auto [item, holder] = find_held(document, address.inside);
    if (!item) return std::vector<std::string>{};  // refused as asked: not there
    const std::string file = address.stem + std::string(suffix);
    if (verb == "set") return set(file, *item, asked, root);
    if (verb == "insert") return insert(file, *node, *item, document, asked, root);
    if (verb == "remove") {
        if (const auto why = fixed_place(*node, *item, holder)) return std::unexpected(*why);
        return std::vector<std::string>{};
    }
    if (const auto why = fixed_place(*node, *item, holder)) return std::unexpected(*why);
    if (!is_element(item->kind) && item->kind != "if" && item->kind != "for" && item->kind != "slot")
        return std::unexpected(std::format("a {} has no place to move to", item->kind));
    if (const auto into = asked["into"].text()) {
        if (*into == *node || into->starts_with(*node + "/")) return std::unexpected(std::format("`{}` cannot go into itself", *node));
        const documents::Address target = documents::split(*into);
        const Item* held = target.stem == address.stem ? find(document, target.inside) : nullptr;
        if (held && !is_element(held->kind) && held->kind != "then" && held->kind != "else")
            return std::unexpected(std::format("`{}` is a {}: an element moves into an element, a then or an else", *into, held->kind));
    }
    return std::vector<std::string>{};
}

}  // namespace omui::viewdoc::design
