// mstudio.editors: the outline (editors.cppm) — a designed domain's nodes as a tree, each with the icon of its kind and
// the others who are at it; read as it is opened, so a large project costs what is seen of it.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;

namespace mstudio::editors {
namespace {

// The nodes an outline shows, each after the one it is in.
struct Nodes {
    struct One {
        std::string address, parent, label, kind;
        std::size_t children = 0;
        bool operator==(const One&) const = default;
    };
    std::string domain, why;  // why there is none
    std::vector<One> all;
    std::vector<std::string> open;
    bool operator==(const Nodes&) const = default;
};

// How many rows an outline opens by itself, no one having opened any: what is taken in at a glance.
constexpr std::size_t opened_first = 28;
// How many a search lists.
constexpr std::size_t found_most = 200;

std::vector<Nodes::One> nodes_of(Studio& studio, std::string_view domain, std::string_view at, std::string_view query, std::string* why = nullptr) {
    const std::string how = query.empty() ? std::string(R"("depth":1,"limit":1000)") : std::format(R"("depth":32,"limit":{},"q":{})", found_most, mlibs::quote::json(query));
    const auto reply = studio.ask(std::format(R"({{"op":"tree","subject":{},"at":{},{}}})", mlibs::quote::json(domain), mlibs::quote::json(at), how));
    std::vector<Nodes::One> out;
    const auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "tree");
    if (!reply.done || !parsed) {
        if (why) *why = reply.text.empty() ? words("outline.error") : reply.text;
        return out;
    }
    for (const auto& node : parsed->root()["nodes"].items())
        out.push_back({.address = node["address"].text().value_or(""), .parent = std::string(at), .label = node["label"].text().value_or(""), .kind = node["kind"].text().value_or(""),
                       .children = static_cast<std::size_t>(std::max<std::int64_t>(0, node["children"].integer().value_or(0)))});
    return out;
}

// The nodes shown: `kept` open, or, where no one opened any, level by level as many as fit a glance.
Nodes read_nodes(Studio& studio, const std::string& of, const std::string& query, const std::optional<std::vector<std::string>>& kept) {
    Nodes out{.domain = studio.domain(), .why = {}, .all = {}, .open = {}};
    if (out.domain.empty()) {
        out.why = words("outline.none");
        return out;
    }
    out.all = nodes_of(studio, out.domain, of, query, &out.why);
    if (out.all.empty() && out.why.empty())
        out.why = query.empty() ? words("outline.empty", omui::Value{}.set("domain", out.domain).set("at", of)) : words("outline.unmatched", omui::Value{}.set("query", query));
    if (!query.empty()) return out;
    // Breadth first: a node's inside is put after what is shown already, and the tree sorts by parent.
    for (std::size_t index = 0; index < out.all.size(); ++index) {
        const Nodes::One node = out.all[index];
        if (node.children == 0) continue;
        const bool open = kept ? std::ranges::contains(*kept, node.address) : out.all.size() + node.children <= opened_first;
        if (!open) continue;
        out.open.push_back(node.address);
        std::ranges::move(nodes_of(studio, out.domain, node.address, {}), std::back_inserter(out.all));
    }
    return out;
}

// The nodes as the tree's rows: a key each, its parent's, what it is, who else is at it.
omui::Value rows_of(Studio& studio, std::string_view of, const Nodes& nodes, bool found) {
    omui::Value::List rows;
    rows.reserve(nodes.all.size());
    for (const Nodes::One& node : nodes.all) {
        omui::Value row;
        row.set("key", id_of(node.address)).set("label", node.label).set("icon", kind_icon(node.kind)).set("note", node.kind);
        // A search lists what it found; else each under the one it is in, saying what it has inside before it is opened.
        if (!found) row.set("parent", node.parent == of ? std::string() : id_of(node.parent)).set("children", static_cast<std::int64_t>(node.children));
        std::string said;
        omui::Value::List dots;
        for (const omui::ParticipantMark& mark : studio.presence_at(node.address)) {
            if (!std::ranges::contains(dots, omui::Value(static_cast<double>(mark.hue)))) dots.emplace_back(static_cast<double>(mark.hue));
            said += std::format("{}{}", said.empty() ? "" : "; ", omui::mark_said(mark));
        }
        if (!dots.empty()) row.set("dots", omui::Value(std::move(dots)));
        row.set("doc", found ? node.address : said);
        rows.push_back(std::move(row));
    }
    return omui::Value(std::move(rows));
}

}  // namespace

omui::Element outline(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of, base = "outline." + id_of(area.id);
    const auto query = omui::signal<std::string>("");
    // What the area keeps open ("expanded", by address): none kept, the outline opens what a glance takes in.
    using Open = std::optional<std::vector<std::string>>;
    const omui::Computed<Open> kept([&studio, area_id]() -> Open {
        const auto& states = studio.states.get();
        const auto found = states.find(area_id);
        const auto state = mlibs::json::Document::parse(found == states.end() || found->second.empty() ? std::string_view("{}") : std::string_view(found->second), "state");
        if (!state || !state->root()["expanded"].is_array()) return std::nullopt;
        std::vector<std::string> out;
        for (const auto& address : state->root()["expanded"].items())
            if (auto text = address.text()) out.push_back(*text);
        return out;
    });
    const omui::Computed<Nodes> nodes([&studio, of, query, kept] {
        (void)studio.state.get();
        omui::languages().track();
        return read_nodes(studio, of, query.get(), kept.get());
    });
    // What is open is the area's to keep.
    const auto keep = [&studio, area_id](const std::vector<std::string>& open) {
        std::string listed;
        for (const std::string& each : open) listed += std::format("{}{}", listed.empty() ? "" : ",", mlibs::quote::json(each));
        (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{{"expanded":[{}]}}}})", mlibs::quote::json(area_id), listed));
    };
    // The person's selection is the tree's choice, whoever changed it: a node chosen in the picture is shown here, what
    // it is inside of opened.
    struct Held {
        omui::Watch follows;
        omui::Signal<std::vector<std::string>> chosen = omui::signal<std::vector<std::string>>({});
        omui::Signal<std::string> last = omui::signal<std::string>("");
        bool armed = false;
    };
    auto held = std::make_shared<Held>();
    held->follows = omui::Watch([&studio, nodes, keep, held = held.get()] {
        const std::vector<std::string>& selected = studio.selection.get();
        omui::untracked([&] {
            std::vector<std::string> keys;
            for (const std::string& address : selected) keys.push_back(id_of(address));
            held->last.set(keys.empty() ? std::string() : keys.back());
            held->chosen.set(std::move(keys));
            if (!std::exchange(held->armed, true) || selected.empty()) return;
            const std::string& address = selected.back();
            const Nodes& now = nodes.peek();
            if (std::ranges::contains(now.all, address, &Nodes::One::address)) return;
            // Not read yet: a place in an address names a node that holds it.
            std::vector<std::string> open = now.open;
            for (std::size_t at = address.find_first_of("/#"); at != std::string::npos; at = address.find_first_of("/#", at + 1))
                if (const std::string holder = address.substr(0, at); !std::ranges::contains(open, holder)) open.push_back(holder);
            if (open.size() != now.open.size()) keep(open);
        });
    });
    const auto address_of = [nodes](std::string_view key) {
        for (const Nodes::One& node : nodes.peek().all)
            if (id_of(node.address) == key) return node.address;
        return std::string();
    };
    omui::Element tree = omui::tree_view(
        {.id = base,
         .expanded = omui::derive([nodes] {
             std::vector<std::string> keys;
             for (const std::string& address : nodes.get().open) keys.push_back(id_of(address));
             return keys;
         }),
         .label = words("outline.label"),
         .multiple = true,
         .rows = omui::derive([&studio, of, nodes, query] {
             (void)studio.presence.get();
             return rows_of(studio, of, nodes.get(), !query.get().empty());
         }),
         .selected = held->chosen,
         .value = held->last,
         // A choice is the request an agent would send.
         .on_changed =
             [&studio, held, address_of](std::string) {
                 std::string at;
                 for (const std::string& key : held->chosen.peek())
                     if (const std::string address = address_of(key); !address.empty()) at += std::format("{}{}", at.empty() ? "" : ",", mlibs::quote::json(address));
                 (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(studio.domain()), at));
             },
         // The row under the pointer is where the person points, for the others to see.
         .on_hovered =
             [&studio, address_of](std::string key) {
                 const std::string address = address_of(key);
                 (void)studio.ask(address.empty() ? std::string(R"({"op":"point"})")
                                                  : std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::quote::json(studio.domain()), mlibs::quote::json(address)));
             },
         .on_toggled =
             [nodes, address_of, keep](std::string key, bool open) {
                 std::vector<std::string> now = nodes.peek().open;
                 const std::string address = address_of(key);
                 if (address.empty() || std::ranges::contains(now, address) == open) return;
                 if (open) now.push_back(address);
                 else std::erase(now, address);
                 keep(now);
             },
         .grow = 1});
    // Where a node is shown: its row, while it is in sight.
    tree.shows = [&studio](const omui::Showing& asked) -> std::optional<omui::Rect> {
        if (asked.target.subject != studio.domain() || asked.target.at.empty()) return std::nullopt;
        const auto item = asked.services.virtual_item(asked.node, id_of(asked.target.at));
        if (!item || !item->bounds || item->states.has(omui::State::offscreen)) return std::nullopt;
        return omui::Rect{item->bounds->x, item->bounds->y, item->bounds->width, item->bounds->height};
    };
    return omui::column({.min_height = 0, .grow = 1},
                        {omui::column({.padding = omui::Edges(measures::gap)}, {omui::search_box({.id = base + ".search", .label = spoken("outline.search"), .placeholder = spoken("outline.search"), .value = query})}),
                         omui::when([nodes] { return !nodes.get().why.empty(); },
                                    [nodes, base] {
                                        return omui::box({.padding = omui::Edges(measures::gap, 2 * measures::gap)},
                                                         {omui::text({.id = base + ".none", .text = omui::derive([nodes] { return nodes.get().why; }), .style = "caption", .color = "text_muted"})});
                                    }),
                         std::move(tree)});
}

}  // namespace mstudio::editors
