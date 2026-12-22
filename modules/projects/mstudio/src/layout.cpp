// mstudio:layout (layout.cppm): a layout read from its snapshot and written back, one person's laid over a project's.
module mstudio;

import std;
import meng.agent;
import mlibs.json;
import mlibs.names;
import mlibs.xdef;
import mcpplibs.os;

namespace mstudio {

namespace {

using meng::agent::json_text;

constexpr std::array layout_fields = std::to_array<std::string_view>({"home", "windows", "canvas"});
constexpr std::array window_fields = std::to_array<std::string_view>({"id", "title", "root"});
constexpr std::array node_fields = std::to_array<std::string_view>({"split", "sizes", "children", "tabs", "active", "area", "editor", "of", "state"});
constexpr std::array canvas_fields = std::to_array<std::string_view>({"cards", "x", "y", "zoom"});
constexpr std::array card_fields = std::to_array<std::string_view>({"id", "editor", "of", "state", "x", "y", "w", "h"});

bool word(std::string_view id) {
    return !id.empty() && std::ranges::all_of(id, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_' || letter == '.'; });
}

struct Reader {
    const mlibs::json::Document& document;
    std::vector<Problem> problems;
    std::set<std::string> ids;

    void add(const mlibs::json::Node& at, std::string text, std::string hint = {}) {
        const auto said = document.problem(at, std::move(text), std::move(hint));
        problems.push_back({.pointer = said.at, .text = said.message, .hint = said.hint, .line = said.line, .column = said.column});
    }
    void fields(const mlibs::json::Node& object, std::span<const std::string_view> known, std::string_view what) {
        if (!object.is_object()) return add(object, std::format("{} is an object", what));
        for (const auto& [key, value] : object.members())
            if (!std::ranges::contains(known, key)) add(value, std::format("no field of {}", what), mlibs::names::nearest(key, known));
    }
    std::string text(const mlibs::json::Node& at, std::string_view what, bool required) {
        if (!at) {
            if (required) add(at, std::format("{} is missing", what));
            return {};
        }
        if (!at.is_string()) {
            add(at, std::format("{} is text", what));
            return {};
        }
        return *at.text();
    }
    double number(const mlibs::json::Node& at, double otherwise, std::string_view what) {
        if (!at) return otherwise;
        if (!at.is_number()) {
            add(at, std::format("{} is a number", what));
            return otherwise;
        }
        return *at.number();
    }
    // An area's or a card's id: a word, once in the whole layout.
    std::string id(const mlibs::json::Node& at, std::string_view what) {
        std::string out = text(at, what, true);
        if (out.empty()) return out;
        if (!word(out)) add(at, "an id is a word: letters, digits, '-', '_', '.'");
        else if (!ids.insert(out).second) add(at, std::format("the id `{}` is taken: an area or a card is addressed by it, once", out));
        return out;
    }
    std::string state(const mlibs::json::Node& at) { return at ? at.dump() : std::string(); }

    Area area(const mlibs::json::Node& at) {
        return {.id = id(at["area"], "an area's id"), .editor = text(at["editor"], "an area's editor", true), .of = text(at["of"], "what it shows", false), .state = state(at["state"])};
    }

    LayoutNode node(const mlibs::json::Node& at, int depth) {
        LayoutNode out;
        fields(at, node_fields, "a node of the layout");
        if (depth > 32) {
            add(at, "the layout nests more than 32 deep");
            return out;
        }
        if (const auto split = at["split"]) {
            out.kind = LayoutNode::Kind::split;
            const std::string direction = text(split, "a split's direction", true);
            if (direction != "row" && direction != "column") add(split, "a split is a row or a column");
            out.row = direction != "column";
            const auto children = at["children"].items();
            if (children.size() < 2) add(at["children"], "a split has two children or more");
            for (const auto& child : children) out.children.push_back(node(child, depth + 1));
            if (const auto sizes = at["sizes"]) {
                if (!sizes.is_array() || sizes.size() != children.size()) add(sizes, "a split's sizes are a share for each child");
                for (const auto& size : sizes.items()) {
                    const double share = number(size, 1, "a share");
                    if (!(share > 0)) add(size, "a share is more than 0");
                    out.sizes.push_back(share);
                }
            }
            if (out.sizes.size() != out.children.size()) out.sizes.assign(out.children.size(), 1.0);
            return out;
        }
        if (const auto tabs = at["tabs"]) {
            out.kind = LayoutNode::Kind::tabs;
            if (!tabs.is_array() || tabs.size() == 0) add(tabs, "a tab group has an area or more");
            for (const auto& tab : tabs.items()) {
                fields(tab, std::to_array<std::string_view>({"area", "editor", "of", "state"}), "a tab");
                LayoutNode child;
                child.area = area(tab);
                out.children.push_back(std::move(child));
            }
            const double active = number(at["active"], 0, "the active tab");
            if (active < 0 || active >= static_cast<double>(std::max<std::size_t>(out.children.size(), 1)) || active != std::floor(active))
                add(at["active"], "the active tab is the index of one of them");
            else out.active = static_cast<std::size_t>(active);
            return out;
        }
        if (!at["area"]) {
            add(at, "a node is a split, a tab group or an area", "{ area: \"outline\", editor: \"outline\" }");
            return out;
        }
        out.area = area(at);
        return out;
    }

    Card card(const mlibs::json::Node& at) {
        fields(at, card_fields, "a card");
        Card out{.id = id(at["id"], "a card's id"), .editor = text(at["editor"], "a card's editor", true), .of = text(at["of"], "what it shows", false), .state = state(at["state"])};
        out.x = number(at["x"], 0, "x");
        out.y = number(at["y"], 0, "y");
        out.w = number(at["w"], out.w, "its width");
        out.h = number(at["h"], out.h, "its height");
        if (!(out.w > 0 && out.h > 0)) add(at, "a card's width and height are more than 0");
        return out;
    }
};

void areas_in(const LayoutNode& node, std::vector<const Area*>& out) {
    if (node.kind == LayoutNode::Kind::area) {
        out.push_back(&node.area);
        return;
    }
    if (node.kind == LayoutNode::Kind::tabs)
        for (const LayoutNode& child : node.children) out.push_back(&child.area);
    else
        for (const LayoutNode& child : node.children) areas_in(child, out);
}

std::string number_text(double value) { return std::format("{}", value); }

std::string area_members(const Area& area, std::string_view key) {
    std::string out = std::format("\"{}\":{},\"editor\":{}", key, json_text(area.id), json_text(area.editor));
    if (!area.of.empty()) out += std::format(",\"of\":{}", json_text(area.of));
    if (!area.state.empty()) out += std::format(",\"state\":{}", area.state);
    return out;
}

std::string node_text(const LayoutNode& node) {
    switch (node.kind) {
        case LayoutNode::Kind::area: return std::format("{{{}}}", area_members(node.area, "area"));
        case LayoutNode::Kind::tabs: {
            std::string out = "{\"tabs\":[";
            for (std::size_t index = 0; index < node.children.size(); ++index) out += std::format("{}{{{}}}", index ? "," : "", area_members(node.children[index].area, "area"));
            return out + std::format("],\"active\":{}}}", node.active);
        }
        case LayoutNode::Kind::split: {
            std::string out = std::format("{{\"split\":{},\"sizes\":[", node.row ? "\"row\"" : "\"column\"");
            for (std::size_t index = 0; index < node.sizes.size(); ++index) out += std::format("{}{}", index ? "," : "", number_text(node.sizes[index]));
            out += "],\"children\":[";
            for (std::size_t index = 0; index < node.children.size(); ++index) out += std::format("{}{}", index ? "," : "", node_text(node.children[index]));
            return out + "]}";
        }
    }
    return "{}";
}

void set_states(LayoutNode& node, const std::map<std::string, std::string>& states) {
    if (const auto found = states.find(node.area.id); !node.area.id.empty() && found != states.end()) node.area.state = found->second;
    for (LayoutNode& child : node.children) set_states(child, states);
}

Area* find_in(LayoutNode& node, std::string_view id) {
    if (node.kind != LayoutNode::Kind::split && node.kind != LayoutNode::Kind::tabs && node.area.id == id) return &node.area;
    for (LayoutNode& child : node.children) {
        if (child.area.id == id && node.kind == LayoutNode::Kind::tabs) return &child.area;
        if (Area* found = find_in(child, id)) return found;
    }
    return nullptr;
}

std::string windows_text(const std::vector<Window>& windows) {
    std::string out = "[";
    for (std::size_t index = 0; index < windows.size(); ++index) {
        const Window& window = windows[index];
        out += std::format("{}{{\"id\":{}{},\"root\":{}}}", index ? "," : "", json_text(window.id), window.title.empty() ? std::string() : std::format(",\"title\":{}", json_text(window.title)),
                           node_text(window.root));
    }
    return out + "]";
}

std::string canvas_text(const Canvas& canvas) {
    std::string out = "{\"cards\":[";
    for (std::size_t index = 0; index < canvas.cards.size(); ++index) {
        const Card& card = canvas.cards[index];
        out += std::format("{}{{\"id\":{},\"editor\":{}{}{},\"x\":{},\"y\":{},\"w\":{},\"h\":{}}}", index ? "," : "", json_text(card.id), json_text(card.editor),
                           card.of.empty() ? std::string() : std::format(",\"of\":{}", json_text(card.of)), card.state.empty() ? std::string() : std::format(",\"state\":{}", card.state),
                           number_text(card.x), number_text(card.y), number_text(card.w), number_text(card.h));
    }
    return out + std::format("],\"x\":{},\"y\":{},\"zoom\":{}}}", number_text(canvas.x), number_text(canvas.y), number_text(canvas.zoom));
}

void clear_states(LayoutNode& node) {
    node.area.state.clear();
    for (LayoutNode& child : node.children) clear_states(child);
}

}  // namespace

std::vector<const Area*> areas_of(const Layout& layout) {
    std::vector<const Area*> out;
    for (const Window& window : layout.windows) areas_in(window.root, out);
    return out;
}

Area* find_area(Layout& layout, std::string_view id) {
    for (Window& window : layout.windows)
        if (Area* found = find_in(window.root, id)) return found;
    return nullptr;
}

std::expected<Layout, std::vector<Problem>> read_layout(std::string_view snapshot, std::string_view file) {
    auto document = mlibs::json::Document::parse(snapshot, std::string(file));
    if (!document) {
        const auto& failure = document.error();
        return std::unexpected(std::vector<Problem>{{.pointer = failure.at, .text = failure.message, .hint = failure.hint, .line = failure.line, .column = failure.column}});
    }
    Reader reader{*document, {}, {}};
    const auto root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "workbench", 1)) {
        reader.add(root, *wrong, "export default defineWorkbench({ … }) from \"mstudio/define\"");
        return std::unexpected(std::move(reader.problems));
    }
    const auto layout = root["workbench"];
    reader.fields(layout, layout_fields, "a layout");
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    Layout out;
    if (layout["home"]) out.home = reader.text(layout["home"], "its home", false);
    std::set<std::string> windows;
    for (const auto& window : layout["windows"].items()) {
        reader.fields(window, window_fields, "a window");
        Window made{.id = reader.text(window["id"], "a window's id", true), .title = reader.text(window["title"], "its title", false), .root = {}};
        if (!made.id.empty() && !windows.insert(made.id).second) reader.add(window["id"], std::format("the window `{}` is there twice", made.id));
        if (!window["root"]) reader.add(window, "a window has a root: a split, a tab group or an area");
        else made.root = reader.node(window["root"], 0);
        out.windows.push_back(std::move(made));
    }
    if (const auto canvas = layout["canvas"]) {
        reader.fields(canvas, canvas_fields, "the canvas");
        for (const auto& card : canvas["cards"].items()) out.canvas.cards.push_back(reader.card(card));
        out.canvas.x = reader.number(canvas["x"], 0, "the view's x");
        out.canvas.y = reader.number(canvas["y"], 0, "the view's y");
        out.canvas.zoom = reader.number(canvas["zoom"], 1, "the zoom");
        if (!(out.canvas.zoom > 0)) reader.add(canvas["zoom"], "the zoom is more than 0");
    }
    if (out.home != "canvas" && !reader.ids.contains(out.home))
        reader.add(layout["home"], "home is the canvas or an area's id", mlibs::names::nearest(out.home, std::vector<std::string_view>(reader.ids.begin(), reader.ids.end())));
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return out;
}

std::expected<Layout, std::vector<Problem>> load_layout(const std::filesystem::path& file) {
    auto snapshot = declared_snapshot(file, "workbench");
    if (!snapshot) return std::unexpected(std::move(snapshot.error()));
    return read_layout(*snapshot, mcpplibs::os::fs::generic_utf8(file));
}

std::string write_layout(const Layout& layout) {
    return std::format("{{\"$format\":\"workbench@1\",\"workbench\":{{\"home\":{},\"windows\":{},\"canvas\":{}}}}}\n", json_text(layout.home), windows_text(layout.windows),
                       canvas_text(layout.canvas));
}

Layout overlay(Layout project, const Personal& personal) {
    const std::string home = project.home;
    if (personal.home) project.home = *personal.home;
    if (personal.windows) project.windows = *personal.windows;
    if (personal.canvas) project.canvas = *personal.canvas;
    for (Window& window : project.windows) set_states(window.root, personal.states);
    for (Card& card : project.canvas.cards)
        if (const auto found = personal.states.find(card.id); found != personal.states.end()) card.state = found->second;
    if (project.home != "canvas" && !find_area(project, project.home)) project.home = find_area(project, home) ? home : "canvas";
    return project;
}

Personal personal_of(const Layout& project, const Layout& layout) {
    const auto bare = [](Layout of) {
        for (Window& window : of.windows) clear_states(window.root);
        for (Card& card : of.canvas.cards) card.state.clear();
        return of;
    };
    Personal out;
    const Layout was = bare(project), is = bare(layout);
    if (layout.home != project.home) out.home = layout.home;
    if (windows_text(was.windows) != windows_text(is.windows)) {
        out.windows = layout.windows;
    } else {
        const auto before = areas_of(project), now = areas_of(layout);
        for (std::size_t index = 0; index < now.size(); ++index)
            if (now[index]->state != before[index]->state) out.states[now[index]->id] = now[index]->state;
    }
    if (canvas_text(was.canvas) != canvas_text(is.canvas)) {
        out.canvas = layout.canvas;
    } else {
        for (std::size_t index = 0; index < layout.canvas.cards.size(); ++index)
            if (const Card& card = layout.canvas.cards[index]; card.state != project.canvas.cards[index].state) out.states[card.id] = card.state;
    }
    return out;
}

std::string write_personal(const Personal& personal) {
    std::string out;
    const auto member = [&](std::string_view name, const std::string& value) { out += std::format("{}\"{}\":{}", out.empty() ? "" : ",", name, value); };
    const auto object = [](const std::map<std::string, std::string>& values) {
        std::string text;
        for (const auto& [name, value] : values) text += std::format("{}{}:{}", text.empty() ? "" : ",", json_text(name), value.empty() ? "null" : value);
        return std::format("{{{}}}", text);
    };
    if (personal.home) member("home", json_text(*personal.home));
    if (personal.windows) member("windows", windows_text(*personal.windows));
    if (personal.canvas) member("canvas", canvas_text(*personal.canvas));
    if (!personal.states.empty()) member("states", object(personal.states));
    if (!personal.settings.empty()) member("settings", object(personal.settings));
    return out.empty() ? out : std::format("{{{}}}\n", out);
}

std::expected<Personal, std::string> read_personal(std::string_view text, std::string_view file) {
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document) return std::unexpected(document.error().text());
    const auto root = document->root();
    // Its windows and canvas read as a layout's are.
    const auto windows = root["windows"], canvas = root["canvas"];
    auto layout = read_layout(std::format(R"({{"$format":"workbench@1","workbench":{{"windows":{},"canvas":{}}}}})", windows ? windows.dump() : "[]", canvas ? canvas.dump() : R"({"cards":[]})"), file);
    if (!layout) return std::unexpected(to_text(layout.error()));
    Personal out;
    out.home = root["home"].text();
    if (windows) out.windows = std::move(layout->windows);
    if (canvas) out.canvas = std::move(layout->canvas);
    for (const auto& [id, state] : root["states"].members()) out.states[std::string(id)] = state.is_null() ? std::string() : state.dump();
    for (const auto& [name, value] : root["settings"].members()) out.settings[std::string(name)] = value.dump();
    return out;
}

std::vector<Problem> check_editors(const Layout& layout, std::span<const std::string> editors) {
    std::vector<Problem> out;
    std::vector<std::string_view> known(editors.begin(), editors.end());
    const auto check = [&](std::string_view id, std::string_view editor, std::string_view where) {
        if (!std::ranges::contains(editors, editor))
            out.push_back({.pointer = std::string(where), .text = std::format("`{}`'s editor `{}` is no editor type here (a plugin that contributes it may be disabled)", id, editor),
                           .hint = mlibs::names::nearest(editor, known)});
    };
    for (const Area* area : areas_of(layout)) check(area->id, area->editor, std::format("area {}", area->id));
    for (const Card& card : layout.canvas.cards) check(card.id, card.editor, std::format("card {}", card.id));
    return out;
}

}  // namespace mstudio
