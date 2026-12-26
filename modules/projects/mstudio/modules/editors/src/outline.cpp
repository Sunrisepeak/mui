// mstudio.editors: the outline (editors.cppm) — the project as a tree (D-447): each designed subject that has something, its
// documents and what is inside them, each with the icon of its kind and the others who are at it; read as it is opened, so
// a large project costs what is seen of it. Pressed, a node is chosen; twice, its document is shown. A node whose kind
// moves is dragged to another place (with the others chosen), and the menu makes copies (structure.cpp).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;

namespace mstudio::editors {
namespace {

using mlibs::quote::json;

// The nodes an outline shows, each after the one it is in; a subject whole is one of address "".
struct Nodes {
    struct One {
        std::string name, key, subject, address, inside, label, kind;  // `key`: its row's; `inside`: the name of the one it is in ("" none shown)
        std::size_t children = 0;
        bool drag = false, into = false;  // its kind moves; its kind has others put in it
        bool operator==(const One&) const = default;
    };
    std::string why;  // why there is none
    std::vector<One> all;
    std::vector<std::string> open;  // by name
    bool operator==(const Nodes&) const = default;

    [[nodiscard]] const One* of(std::string_view key) const {
        for (const One& one : all)
            if (one.key == key) return &one;
        return nullptr;
    }
};

// How many rows an outline opens by itself, no one having opened any: what is taken in at a glance.
constexpr std::size_t opened_first = 28;
// How many a search lists.
constexpr std::size_t found_most = 200;

// What a node is called here: its address, that of another subject than the project's first after its name.
std::string name_of(std::string_view first, std::string_view subject, std::string_view address) {
    return subject == first && !address.empty() ? std::string(address) : std::format("{}:{}", subject, address);
}

std::vector<Nodes::One> nodes_of(Studio& studio, std::string_view first, std::string_view subject, std::string_view at, std::string_view inside, std::string_view query, std::string* why = nullptr) {
    const std::string how = query.empty() ? std::string(R"("depth":1,"limit":1000,"kinds":true)") : std::format(R"("depth":32,"limit":{},"q":{})", found_most, json(query));
    const auto reply = studio.ask(std::format(R"({{"op":"tree","subject":{},"at":{},{}}})", json(subject), json(at), how));
    std::vector<Nodes::One> out;
    const auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "tree");
    if (!reply.done || !parsed) {
        if (why) *why = reply.text.empty() ? words("outline.error") : reply.text;
        return out;
    }
    // What is done to a node is its kind's to say.
    std::map<std::string, std::array<bool, 2>, std::less<>> kinds;  // whether it moves, whether it takes others
    for (const auto& kind : parsed->root()["kinds"].items()) kinds[kind["kind"].text().value_or("")] = {kind["move"].is_object(), kind["insert"].is_object()};
    for (const auto& node : parsed->root()["nodes"].items()) {
        const std::string address = node["address"].text().value_or(""), name = name_of(first, subject, address), kind = node["kind"].text().value_or("");
        const std::array<bool, 2> can = kinds.contains(kind) ? kinds.find(kind)->second : std::array<bool, 2>{};
        out.push_back({.name = name, .key = id_of(name), .subject = std::string(subject), .address = address, .inside = std::string(inside), .label = node["label"].text().value_or(""),
                       .kind = kind, .children = static_cast<std::size_t>(std::max<std::int64_t>(0, node["children"].integer().value_or(0))), .drag = can[0], .into = can[1]});
    }
    return out;
}

// The nodes shown: `kept` open, or, where no one opened any, level by level as many as fit a glance.
Nodes read_nodes(Studio& studio, const Area& area, const std::string& query, const std::optional<std::vector<std::string>>& kept) {
    Nodes out;
    const std::vector<std::string> every = studio.designs();
    if (every.empty()) {
        out.why = words("outline.none");
        return out;
    }
    const std::string& first = every.front();
    // Of one thing, that; of nothing in particular, the whole project: a subject with nothing in it is left out.
    const std::vector<std::string> subjects = area.subject.empty() && area.of.empty() ? every : std::vector<std::string>{studio.domain(area)};
    std::vector<std::vector<Nodes::One>> tops;
    for (const std::string& subject : subjects) {
        const bool several = subjects.size() > 1;
        tops.push_back(nodes_of(studio, first, subject, area.of, query.empty() && several ? name_of(first, subject, {}) : std::string(), query, several ? nullptr : &out.why));
    }
    const bool grouped = query.empty() && std::ranges::count_if(tops, [](const auto& top) { return !top.empty(); }) > 1;
    for (std::size_t index = 0; index < tops.size(); ++index) {
        if (tops[index].empty()) continue;
        if (!grouped) {
            for (Nodes::One& one : tops[index]) one.inside.clear();
            std::ranges::move(std::exchange(tops[index], {}), std::back_inserter(out.all));
            continue;
        }
        const std::string name = name_of(first, subjects[index], {});
        out.all.push_back({.name = name, .key = id_of(name), .subject = subjects[index], .address = {}, .inside = {}, .label = subject_name(subjects[index]), .kind = subjects[index],
                           .children = tops[index].size(), .drag = false, .into = true});  // dropped on it: at its top
    }
    if (out.all.empty() && out.why.empty())
        out.why = query.empty() ? words("outline.empty", omui::Value{}.set("domain", subjects.front()).set("at", area.of)) : words("outline.unmatched", omui::Value{}.set("query", query));
    if (!query.empty()) return out;
    // Breadth first: a node's inside is put after what is shown already, and the tree sorts by parent.
    for (std::size_t index = 0; index < out.all.size(); ++index) {
        const Nodes::One node = out.all[index];
        if (node.children == 0) continue;
        // (Records of work stay closed: what was done, not what is worked on.)
        const bool open = kept ? std::ranges::contains(*kept, node.name) : node.subject != "work" && out.all.size() + node.children <= opened_first;
        if (!open) continue;
        out.open.push_back(node.name);
        if (node.address.empty()) std::ranges::move(std::exchange(tops[static_cast<std::size_t>(std::ranges::find(subjects, node.subject) - subjects.begin())], {}), std::back_inserter(out.all));
        else std::ranges::move(nodes_of(studio, first, node.subject, node.address, node.name, {}), std::back_inserter(out.all));
    }
    return out;
}

// The nodes as the tree's rows: a key each, its parent's, what it is, who else is at it — one that is closed, who is
// anywhere inside it.
omui::Value rows_of(Studio& studio, const Nodes& nodes, bool found) {
    omui::Value::List rows;
    rows.reserve(nodes.all.size());
    // A node's kind is written where nothing else says it: not where it is its name (`cues`), nor beside each of a group
    // that is of one kind (every animation a `document`). Its icon says it in any case.
    std::map<std::string, std::set<std::string>, std::less<>> beside;  // the kinds in each
    for (const Nodes::One& node : nodes.all) beside[node.inside].insert(node.kind);
    const auto note = [&](const Nodes::One& node) {
        return node.address.empty() || node.kind == node.label || (!found && beside[node.inside].size() == 1) ? std::string() : node.kind;
    };
    for (const Nodes::One& node : nodes.all) {
        omui::Value row;
        row.set("key", node.key).set("label", node.label).set("icon", node.address.empty() ? subject_icon(node.subject) : kind_icon(node.kind)).set("note", note(node));
        // A search lists what it found; else each under the one it is in, saying what it has inside before it is opened.
        if (!found) row.set("parent", node.inside.empty() ? std::string() : id_of(node.inside)).set("children", static_cast<std::int64_t>(node.children));
        // Dragged in the tree (a list of what was found has no places to drop to); a subject's row is its top, beside nothing.
        if (!found) row.set("drag", node.drag).set("into", node.into).set("beside", !node.address.empty());
        std::vector<omui::ParticipantMark> marks = node.address.empty() ? std::vector<omui::ParticipantMark>{} : studio.presence_at(node.address, node.subject);
        if (node.children > 0 && !std::ranges::contains(nodes.open, node.name))
            for (omui::ParticipantMark& mark : studio.presence_in(node.address, node.subject))
                if (!std::ranges::contains(marks, mark)) marks.push_back(std::move(mark));
        std::string said;
        omui::Value::List dots;
        for (const omui::ParticipantMark& mark : marks) {
            if (!std::ranges::contains(dots, omui::Value(static_cast<double>(mark.hue)))) dots.emplace_back(static_cast<double>(mark.hue));
            said += std::format("{}{}", said.empty() ? "" : "; ", omui::mark_said(mark));
        }
        if (!dots.empty()) row.set("dots", omui::Value(std::move(dots)));
        row.set("doc", found ? node.address : said);
        rows.push_back(std::move(row));
    }
    return omui::Value(std::move(rows));
}

// What is done with what is chosen, asked for where it is shown: a right press on a row chooses it first.
omui::Element menu_of(Studio& studio, const std::string& base, omui::Signal<bool> open) {
    // Read as the menu opens: what can be done is the design's to say.
    const omui::Computed<std::array<bool, 6>> can([&studio, open]() -> std::array<bool, 6> {
        if (!open.get()) return {};
        (void)studio.selection.get();
        return omui::untracked([&] {
            const Structural now = structure_of(studio);
            return std::array{!now.insert.empty(), !now.remove.empty(), !now.up.empty(), !now.down.empty(), now.duplicate, now.paste};
        });
    });
    const auto item = [&](std::string_view name, std::size_t which, Structure what) {
        return omui::menu_item({.id = std::format("{}.menu.{}", base, name), .disabled = omui::derive([can, which] { return !can.get()[which]; }), .text = spoken(std::format("command.{}", name)),
                                .on_activated = [&studio, open, what]() mutable {
                                    open.set(false);
                                    if (const Studio::Reply reply = restructure(studio, what); !reply.done) studio.say(reply.text);
                                }});
    };
    return omui::context_menu({.id = base + ".menu", .label = words("outline.menu"), .open = open},
                              {omui::menu_item({.id = base + ".menu.show", .text = spoken("command.show"),
                                                .on_activated =
                                                    [&studio, open]() mutable {
                                                        open.set(false);
                                                        if (const std::vector<std::string> chosen = studio.selection.peek(); !chosen.empty())
                                                            if (const Studio::Reply reply = studio.show(studio.domain(), chosen.back()); !reply.done) studio.say(reply.text);
                                                    }}),
                               item("insert", 0, Structure::insert), item("duplicate", 4, Structure::duplicate), item("copy", 4, Structure::copy), item("paste", 5, Structure::paste),
                               item("up", 2, Structure::up), item("down", 3, Structure::down), item("remove", 1, Structure::remove)});
}

// What an outline is searched for: kept while its area is.
struct Searched {
    omui::Signal<std::string> query = omui::signal<std::string>("");
};

}  // namespace

omui::Element outline(Studio& studio, const Area& area) {
    const std::string area_id = area.id, base = "outline." + id_of(area.id);
    const auto query = studio.kept<Searched>(area)->query;
    // What the area keeps open ("expanded", by name): none kept, the outline opens what a glance takes in.
    using Open = std::optional<std::vector<std::string>>;
    const omui::Computed<Open> kept([&studio, area_id]() -> Open {
        const auto& states = studio.states.get();
        const auto found = states.find(area_id);
        const auto state = mlibs::json::Document::parse(found == states.end() || found->second.empty() ? std::string_view("{}") : std::string_view(found->second), "state");
        if (!state || !state->root()["expanded"].is_array()) return std::nullopt;
        std::vector<std::string> out;
        for (const auto& name : state->root()["expanded"].items())
            if (auto text = name.text()) out.push_back(*text);
        return out;
    });
    const omui::Computed<Nodes> nodes([&studio, area, query, kept] {
        (void)studio.domains.get();
        omui::languages().track();
        return read_nodes(studio, area, query.get(), kept.get());
    });
    // What is open is the area's to keep.
    const auto keep = [&studio, area_id](const std::vector<std::string>& open) {
        std::string listed;
        for (const std::string& each : open) listed += std::format("{}{}", listed.empty() ? "" : ",", json(each));
        (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{{"expanded":[{}]}}}})", json(area_id), listed));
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
        const std::string& subject = studio.designing.get();
        omui::untracked([&] {
            const std::vector<std::string> every = studio.designs();
            const auto called = [&](std::string_view address) { return name_of(every.empty() ? std::string_view() : std::string_view(every.front()), subject, address); };
            std::vector<std::string> keys;
            for (const std::string& address : selected) keys.push_back(id_of(called(address)));
            held->last.set(keys.empty() ? std::string() : keys.back());
            held->chosen.set(std::move(keys));
            if (!std::exchange(held->armed, true) || selected.empty()) return;
            const std::string& address = selected.back();
            const Nodes& now = nodes.peek();
            if (std::ranges::contains(now.all, called(address), &Nodes::One::name)) return;
            // Not read yet: a place in an address names a node that holds it, and all are in their subject.
            std::vector<std::string> open = now.open;
            const auto add = [&](std::string name) {
                if (!std::ranges::contains(open, name)) open.push_back(std::move(name));
            };
            if (std::ranges::contains(now.all, called({}), &Nodes::One::name)) add(called({}));
            for (std::size_t at = address.find_first_of("/#"); at != std::string::npos; at = address.find_first_of("/#", at + 1)) add(called(std::string_view(address).substr(0, at)));
            if (open.size() != now.open.size()) keep(open);
        });
    });
    auto menu = omui::signal(false);
    omui::Element tree = omui::tree_view(
        {.id = base,
         .expanded = omui::derive([nodes] {
             std::vector<std::string> keys;
             for (const std::string& name : nodes.get().open) keys.push_back(id_of(name));
             return keys;
         }),
         .label = words("outline.label"),
         .multiple = true,
         .rows = omui::derive([&studio, nodes, query] {
             (void)studio.presence.get();
             return rows_of(studio, nodes.get(), !query.get().empty());
         }),
         .selected = held->chosen,
         .value = held->last,
         // Twice: its document shown.
         .on_activated =
             [&studio, nodes](std::string key) {
                 const Nodes::One* const one = nodes.peek().of(key);
                 if (!one || one->address.empty()) return;
                 if (const Studio::Reply reply = studio.show(std::string(one->subject), std::string(one->address)); !reply.done) studio.say(reply.text);
             },
         // A choice is the request an agent would send: the nodes of one subject, the one chosen last's.
         .on_changed =
             [&studio, held, nodes](std::string last) {
                 const Nodes::One* const at = nodes.peek().of(last);
                 if (!at && !last.empty()) return;
                 std::string addresses;
                 for (const std::string& key : held->chosen.peek())
                     if (const Nodes::One* one = nodes.peek().of(key); at && one && !one->address.empty() && one->subject == at->subject)
                         addresses += std::format("{}{}", addresses.empty() ? "" : ",", json(one->address));
                 (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", json(at ? at->subject : studio.domain()), addresses));
             },
         // Dragged: the node, and with a chosen one the others chosen, put where the line or the outline showed.
         .on_dropped =
             [&studio, held, nodes](std::string key, std::string onto, std::string where) {
                 const Nodes& now = nodes.peek();
                 const Nodes::One* const from = now.of(key);
                 const Nodes::One* const to = onto.empty() ? nullptr : now.of(onto);
                 if (!from || from->address.empty() || (!onto.empty() && !to)) return;
                 if (to && to->subject != from->subject) return studio.say(words("structure.another_subject", omui::Value{}.set("subject", subject_name(from->subject))));
                 std::vector<std::string> addresses;
                 if (const std::vector<std::string>& chosen = held->chosen.peek(); std::ranges::contains(chosen, key)) {
                     for (const std::string& each : chosen)
                         if (const Nodes::One* one = now.of(each); one && one->subject == from->subject && !one->address.empty()) addresses.push_back(one->address);
                 } else {
                     addresses.push_back(from->address);
                 }
                 const Where place = where == "before" ? Where::before : where == "after" ? Where::after : Where::into;
                 if (const Studio::Reply reply = move_to(studio, std::string(from->subject), addresses, to ? std::string(to->address) : std::string(), place); !reply.done && !reply.later)
                     studio.say(reply.text);
             },
         // The row under the pointer is where the person points, for the others to see.
         .on_hovered =
             [&studio, nodes](std::string key) {
                 const Nodes::One* const one = nodes.peek().of(key);
                 (void)studio.ask(!one || one->address.empty() ? std::string(R"({"op":"point"})") : std::format(R"({{"op":"point","subject":{},"at":{}}})", json(one->subject), json(one->address)));
             },
         .on_toggled =
             [nodes, keep](std::string key, bool open) {
                 const Nodes::One* const one = nodes.peek().of(key);
                 std::vector<std::string> now = nodes.peek().open;
                 if (!one || std::ranges::contains(now, one->name) == open) return;
                 if (open) now.push_back(one->name);
                 else std::erase(now, one->name);
                 keep(now);
             },
         .grow = 1});
    // Where a node is shown: its row, while it is in sight.
    tree.shows = [&studio](const omui::Showing& asked) -> std::optional<omui::Rect> {
        const std::vector<std::string> every = studio.designs();
        if (asked.target.at.empty() || !std::ranges::contains(every, asked.target.subject)) return std::nullopt;
        const auto item = asked.services.virtual_item(asked.node, id_of(name_of(every.front(), asked.target.subject, asked.target.at)));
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
                         std::move(tree), menu_of(studio, base, menu)});
}

}  // namespace mstudio::editors
