// mstudio.editors: the structure of a design changed by hand (editors.cppm) — one put in, what is chosen taken out, one
// put a place up or down — by the requests its kinds give (`NodeKind`), so every domain's design and every plugin's is
// changed alike, and each change is the request an agent sends.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;

namespace mstudio::editors {
namespace {

using mlibs::quote::json;

// A node among those beside it.
struct Placed {
    std::string address, kind;
    std::size_t index = 0, children = 0;
};
// The requests a kind of node is changed by, by its name.
struct Changes {
    std::string insert, remove, move;
};

// A subject's tree, read where it is asked for.
struct Tree {
    Studio& studio;
    std::string subject;
    std::map<std::string, Changes, std::less<>> kinds{};
    std::map<std::string, std::vector<Placed>, std::less<>> read{};

    const std::vector<Placed>& inside(const std::string& at) {
        if (const auto found = read.find(at); found != read.end()) return found->second;
        std::vector<Placed>& out = read[at];
        for (std::int64_t from = 0; from >= 0;) {
            const auto reply = studio.ask(std::format(R"({{"op":"tree","subject":{},"at":{},"depth":1,"limit":1000,"cursor":{}{}}})", json(subject), json(at), from,
                                                      kinds.empty() ? R"(,"kinds":true)" : ""));
            const auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "tree");
            if (!reply.done || !parsed) break;
            const auto root = parsed->root();
            for (const auto& node : root["nodes"].items())
                out.push_back({.address = node["address"].text().value_or(""), .kind = node["kind"].text().value_or(""), .index = out.size(),
                               .children = static_cast<std::size_t>(std::max<std::int64_t>(0, node["children"].integer().value_or(0)))});
            for (const auto& kind : root["kinds"].items()) {
                const auto request = [&](std::string_view name) { return kind[name].is_object() ? kind[name].dump() : std::string(); };
                kinds.insert_or_assign(std::string(kind["kind"].text().value_or("")), Changes{.insert = request("insert"), .remove = request("remove"), .move = request("move")});
            }
            from = root["cursor"].integer().value_or(-1);
        }
        return out;
    }
    // The nodes from the top down to `address`, it last; empty: it is not here.
    std::vector<Placed> way_to(std::string_view address) {
        std::vector<Placed> out;
        for (std::string at;;) {
            const Placed* next = nullptr;
            for (const Placed& one : inside(at))
                if (holds(one.address, address) && (!next || one.address.size() > next->address.size())) next = &one;
            if (!next) return {};
            out.push_back(*next);
            if (next->address == address) return out;
            at = next->address;
        }
    }
    [[nodiscard]] const Changes* of(std::string_view kind) const {
        const auto found = kinds.find(kind);
        return found == kinds.end() ? nullptr : &found->second;
    }
};

std::string filled(const std::string& request, const meng::agent::Filled& with) { return request.empty() ? std::string() : meng::agent::fill(request, with).value_or(std::string()); }

}  // namespace

Structural structure_of(Studio& studio) {
    Structural out;
    Tree tree{.studio = studio, .subject = studio.domain()};
    if (tree.subject.empty()) return out;
    std::vector<std::vector<Placed>> chosen;
    for (const std::string& address : studio.selection.peek())
        if (auto way = tree.way_to(address); !way.empty()) chosen.push_back(std::move(way));
    // One put in: into what is chosen where its kind takes one, at its end; else beside it, in the nearest around it that
    // takes one; with nothing chosen, at the top.
    if (!studio.selection.peek().empty() && chosen.empty()) return out;
    std::vector<Placed> way = chosen.empty() ? std::vector<Placed>{} : chosen.back();
    std::size_t index = way.empty() ? tree.inside({}).size() : way.back().children;
    for (;;) {
        const Changes* const kind = tree.of(way.empty() ? std::string_view() : std::string_view(way.back().kind));
        if (kind && !kind->insert.empty()) {
            out.insert = filled(kind->insert, {.value = {}, .parent = way.empty() ? std::string() : way.back().address, .address = {}, .index = static_cast<std::int64_t>(index)});
            break;
        }
        if (way.empty()) break;
        index = way.back().index + 1;
        way.pop_back();
    }
    if (chosen.empty()) return out;
    // Taken out: each that is in no other that goes too, the last in the design first, so that places counted by number stay
    // what they were for those still to go. All of them, or none.
    const auto order = [](const std::vector<Placed>& one) { return one | std::views::transform(&Placed::index); };
    std::ranges::sort(chosen, [&](const auto& one, const auto& other) { return std::ranges::lexicographical_compare(order(other), order(one)); });
    for (const std::vector<Placed>& one : chosen) {
        const Placed& node = one.back();
        if (std::ranges::any_of(chosen, [&](const std::vector<Placed>& other) { return other.back().address != node.address && holds(other.back().address, node.address); })) continue;
        const Changes* const kind = tree.of(node.kind);
        std::string request = kind ? filled(kind->remove, {.value = {}, .parent = {}, .address = node.address, .index = {}}) : std::string();
        if (request.empty()) {
            out.remove.clear();
            break;
        }
        out.remove.push_back(std::move(request));
    }
    // One place up or down: before the one above it, or before the one after the next (an index is a place as it is before
    // the move).
    if (chosen.size() == 1) {
        const std::vector<Placed>& one = chosen.front();
        const Placed& node = one.back();
        const std::string parent = one.size() > 1 ? one[one.size() - 2].address : std::string();
        if (const Changes* const kind = tree.of(node.kind); kind && !kind->move.empty()) {
            const auto to = [&](std::size_t place) { return filled(kind->move, {.value = {}, .parent = parent, .address = node.address, .index = static_cast<std::int64_t>(place)}); };
            if (node.index > 0) out.up = to(node.index - 1);
            if (node.index + 1 < tree.inside(parent).size()) out.down = to(node.index + 2);
        }
    }
    return out;
}

Studio::Reply restructure(Studio& studio, Structure what) {
    const Structural can = structure_of(studio);
    const auto refused = [](std::string_view why) { return Studio::Reply{.done = false, .text = words(std::format("structure.{}", why))}; };
    const std::string subject = studio.domain();
    if (what == Structure::remove) {
        if (can.remove.empty()) return refused(studio.selection.peek().empty() ? "nothing" : "stays");
        const Studio::Reply reply = together(studio, can.remove);
        if (reply.done) (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[]}})", json(subject)));
        return reply;
    }
    const std::string& request = what == Structure::insert ? can.insert : what == Structure::up ? can.up : can.down;
    if (request.empty()) return refused(what == Structure::insert ? "takes_none" : studio.selection.peek().empty() ? "nothing" : "no_place");
    const std::uint64_t before = studio.changes_seen();
    const Studio::Reply reply = studio.ask(request);
    const auto& changes = studio.workbench().governance().changes;
    if (!reply.done || !changes) return reply;
    // What was put in, or where what moved is now, is what is chosen.
    for (const meng::agent::Delta& change : changes->read({.since = before, .subject = subject, .at = {}, .limit = 64}))
        if (change.property.empty() && change.kind != "remove") {
            // A move says where the node was, and its value where it is now, where that is another address.
            std::string now = change.address;
            if (change.kind == "move" && !change.value.empty())
                if (const auto to = mlibs::json::Document::parse(change.value, "move"); to && to->root().text()) now = *to->root().text();
            (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", json(subject), json(now)));
            break;
        }
    return reply;
}

}  // namespace mstudio::editors
