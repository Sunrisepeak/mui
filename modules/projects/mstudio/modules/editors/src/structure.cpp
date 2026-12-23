// mstudio.editors: the structure of a design changed by hand (editors.cppm) — one put in, what is chosen taken out, one
// put a place up or down, dragged to another place, copied — by the requests its kinds give (`NodeKind`), so every
// domain's design and every plugin's is changed alike, and each change is the request an agent sends.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;

namespace mstudio::editors {
namespace {

using mlibs::quote::json;

// Where a node is in its design: its place in each list on the way down.
using Way = std::vector<std::size_t>;

// A node among those beside it.
struct Placed {
    std::string address, kind;
    std::size_t index = 0, children = 0;
};
// The requests a kind of node is changed by, by its name.
struct Changes {
    std::string insert, remove, move, duplicate;
};
using Kinds = std::map<std::string, Changes, std::less<>>;

// A subject's tree, read where it is asked for.
struct Tree {
    Studio& studio;
    std::string subject;
    Kinds kinds{};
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
                kinds.insert_or_assign(std::string(kind["kind"].text().value_or("")),
                                       Changes{.insert = request("insert"), .remove = request("remove"), .move = request("move"), .duplicate = request("duplicate")});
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
    // The node at a way; none where the design has none there.
    std::optional<Placed> at(const Way& way) {
        std::optional<Placed> out;
        std::string in;
        for (const std::size_t index : way) {
            const std::vector<Placed>& list = inside(in);
            if (index >= list.size()) return std::nullopt;
            out = list[index];
            in = out->address;
        }
        return out;
    }
    [[nodiscard]] const Changes* of(std::string_view kind) const {
        const auto found = kinds.find(kind);
        return found == kinds.end() ? nullptr : &found->second;
    }
};

std::string filled(const std::string& request, const meng::agent::Filled& with) { return request.empty() ? std::string() : meng::agent::fill(request, with).value_or(std::string()); }

// Whether a node is named by its place (`…/transitions/2`): its address is another once those before it change.
bool numbered(std::string_view address) {
    const std::string_view last = address.substr(address.rfind('/') + 1);
    return !last.empty() && std::ranges::all_of(last, [](char letter) { return letter >= '0' && letter <= '9'; });
}

// A node followed through changes to the design: by its name, or by its way where it is named by its place.
struct Followed {
    std::string address, kind;  // the top: both empty
    Way way;
};
Followed followed(std::span<const Placed> way) {
    Followed out;
    for (const Placed& each : way) out.way.push_back(each.index);
    if (!way.empty()) out.address = way.back().address, out.kind = way.back().kind;
    return out;
}
std::string address_of(Tree& tree, const Followed& one) {
    if (!numbered(one.address)) return one.address;
    const auto now = tree.at(one.way);
    return now ? now->address : one.address;
}
// A way after the node at `out` is taken from its list, and after one is put before `index` of the list of `parent`.
void taken(Way& way, const Way& out) {
    const std::size_t level = out.size() - 1;
    if (way.size() > level && std::equal(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(level), way.begin()) && way[level] > out[level]) --way[level];
}
void put(Way& way, const Way& parent, std::size_t index) {
    const std::size_t level = parent.size();
    if (way.size() > level && std::equal(parent.begin(), parent.end(), way.begin()) && way[level] >= index) ++way[level];
}

// What a node is put into, or copied beside: the nearest around the person's choice that takes one — into it at its end
// where its kind takes one, else beside it — and with nothing chosen the top.
struct Taking {
    Followed parent;
    std::size_t index = 0;
};
std::optional<Taking> taking(Tree& tree, std::vector<Placed> way) {
    std::size_t index = way.empty() ? tree.inside({}).size() : way.back().children;
    for (;;) {
        const Changes* const kind = tree.of(way.empty() ? std::string_view() : std::string_view(way.back().kind));
        if (kind && !kind->insert.empty()) return Taking{.parent = followed(way), .index = index};
        if (way.empty()) return std::nullopt;
        index = way.back().index + 1;
        way.pop_back();
    }
}

// The chosen that are in no other chosen, each with the way to it, in the design's order.
std::vector<std::vector<Placed>> outermost(Tree& tree, std::span<const std::string> addresses) {
    std::vector<std::vector<Placed>> found, out;
    for (const std::string& address : addresses)
        if (auto way = tree.way_to(address); !way.empty()) found.push_back(std::move(way));
    for (const std::vector<Placed>& one : found)
        if (!std::ranges::any_of(found, [&](const std::vector<Placed>& other) { return other.back().address != one.back().address && holds(other.back().address, one.back().address); }))
            out.push_back(one);
    const auto order = [](const std::vector<Placed>& one) { return one | std::views::transform(&Placed::index); };
    std::ranges::sort(out, [&](const auto& one, const auto& other) { return std::ranges::lexicographical_compare(order(one), order(other)); });
    return out;
}

Studio::Reply refused(std::string_view why, const omui::Value& with = {}) { return {.done = false, .text = words(std::format("structure.{}", why), with)}; }

// One way of putting nodes elsewhere: moved, or a copy of each put in.
struct Placing {
    bool copy = false;
    bool beside = false;  // each copy after its original; else all into `parent` from `index` on, in order
    std::vector<Followed> sources;
    Followed parent;
    std::size_t index = 0;
};

// Done as one edit, by the requests the kinds give, each filled with the design as the ones before it left it: places
// named by number are followed. Refused: nothing of it is left. What was put where is chosen then.
Studio::Reply placed(Studio& studio, const std::string& subject, Kinds kinds, Placing placing) {
    const bool several = placing.sources.size() > 1;
    if (several)
        if (Studio::Reply begun = studio.ask(R"({"op":"begin"})"); !begun.done) return begun;
    // (Why it was refused is said again: the discard has something of its own to tell the bar.)
    const auto give_up = [&](Studio::Reply reply) {
        if (several) {
            (void)studio.ask(R"({"op":"discard"})");
            if (!reply.text.empty()) studio.say(reply.text);
        }
        return reply;
    };
    std::vector<Followed> results;
    Studio::Reply last{.done = true}, values;  // `values`: the answer of a copy put in as its values
    for (std::size_t number = 0; number < placing.sources.size(); ++number) {
        Tree tree{.studio = studio, .subject = subject, .kinds = kinds};
        const Followed source = placing.sources[number];
        const std::string at = address_of(tree, source);
        const Way source_parent(source.way.begin(), source.way.end() - 1);
        Followed parent = placing.parent;
        std::size_t index = placing.index;
        if (placing.beside) {
            std::vector<Placed> way = tree.way_to(at);
            if (way.empty()) return give_up(refused("gone"));
            way.pop_back();
            parent = followed(way);
            index = source.way.back() + 1;
        }
        const bool same = parent.way == source_parent;
        if (!placing.copy && same && (index == source.way.back() || index == source.way.back() + 1)) {
            results.push_back(source);  // it is there already
            placing.index = source.way.back() + 1;
            continue;
        }
        const std::string into = address_of(tree, parent);
        const std::vector<Placed> before = tree.inside(into);  // (which reads the kinds too)
        const Changes* const kind = tree.of(source.kind);
        const std::string request = kind ? (placing.copy ? kind->duplicate : kind->move) : std::string();
        if (request.empty() || (!placing.copy && !same && !request.contains("\"$parent\""))) return give_up(refused(placing.copy ? "not_copied" : "stays"));
        last = studio.ask(filled(request, {.value = {}, .parent = into, .address = at, .index = static_cast<std::int64_t>(index)}));
        if (!last.done && !last.later) return give_up(last);
        if (last.data.contains("\"copied_as_values\"")) values = last;
        // Where it is now: the ways of all that are followed, as the change leaves them.
        const std::size_t place = !placing.copy && same && index > source.way.back() ? index - 1 : index;
        if (!placing.copy) taken(parent.way, source.way);
        const auto follow = [&](Followed& one) {
            if (!placing.copy) taken(one.way, source.way);
            put(one.way, parent.way, place);
        };
        for (std::size_t other = number + 1; other < placing.sources.size(); ++other) follow(placing.sources[other]);
        for (Followed& one : results) follow(one);
        // Its name there: the one new among what the parent holds, where nodes are named; else the one at its place.
        Tree after{.studio = studio, .subject = subject, .kinds = tree.kinds};
        const std::vector<Placed>& now = after.inside(address_of(after, parent));
        std::vector<std::string> fresh;
        for (const Placed& one : now)
            if (!std::ranges::contains(before, one.address, &Placed::address)) fresh.push_back(one.address);
        Followed result{.address = {}, .kind = source.kind, .way = parent.way};
        result.way.push_back(place);
        if (fresh.size() == 1 && !numbered(fresh.front())) result.address = fresh.front();
        else if (place < now.size()) result.address = now[place].address;
        else result.address = at;
        results.push_back(std::move(result));
        placing.parent = parent;
        placing.index = place + 1;
        kinds = after.kinds;
    }
    if (several)
        if (Studio::Reply ended = studio.ask(R"({"op":"commit"})"); !ended.done && !ended.later) return give_up(ended);
    Tree tree{.studio = studio, .subject = subject, .kinds = kinds};
    std::string chosen;
    for (const Followed& one : results)
        if (const std::string at = address_of(tree, one); !at.empty()) chosen += std::format("{}{}", chosen.empty() ? "" : ",", json(at));
    (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", json(subject), chosen));
    if (values.done) studio.tell(told_of(values));
    return last;
}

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
    if (const auto where = taking(tree, chosen.empty() ? std::vector<Placed>{} : chosen.back())) {
        const Changes* const kind = tree.of(where->parent.kind);
        out.insert = filled(kind->insert, {.value = {}, .parent = where->parent.address, .address = {}, .index = static_cast<std::int64_t>(where->index)});
        out.paste = studio.copied && studio.copied->subject == tree.subject;
    }
    if (chosen.empty()) return out;
    out.duplicate = std::ranges::all_of(chosen, [&](const std::vector<Placed>& one) {
        const Changes* const kind = tree.of(one.back().kind);
        return kind && !kind->duplicate.empty();
    });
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
        out.remove.push_back({.address = node.address, .request = std::move(request)});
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
    const std::string subject = studio.domain();
    const std::vector<std::string> selection = studio.selection.peek();
    if (what == Structure::copy || what == Structure::duplicate || what == Structure::paste) {
        Tree tree{.studio = studio, .subject = subject};
        if (what == Structure::paste) {
            if (!studio.copied) return refused("empty_clipboard");
            if (studio.copied->subject != subject) return refused("other_subject", omui::Value{}.set("subject", subject_name(studio.copied->subject)));
            Placing placing{.copy = true, .beside = false, .sources = {}, .parent = {}, .index = 0};
            for (const std::vector<Placed>& way : outermost(tree, studio.copied->addresses)) placing.sources.push_back(followed(way));
            if (placing.sources.empty()) return refused("gone");
            std::vector<Placed> chosen;
            if (!selection.empty())
                if (chosen = tree.way_to(selection.back()); chosen.empty()) return refused("takes_none");
            const auto where = taking(tree, std::move(chosen));
            if (!where) return refused("takes_none");
            placing.parent = where->parent, placing.index = where->index;
            return placed(studio, subject, tree.kinds, std::move(placing));
        }
        const std::vector<std::vector<Placed>> chosen = outermost(tree, selection);
        if (chosen.empty()) return refused("nothing");
        for (const std::vector<Placed>& way : chosen)
            if (const Changes* const kind = tree.of(way.back().kind); !kind || kind->duplicate.empty()) return refused("not_copied");
        if (what == Structure::copy) {
            Studio::Copied copied{.subject = subject, .addresses = {}};
            for (const std::vector<Placed>& way : chosen) copied.addresses.push_back(way.back().address);
            studio.copied = std::move(copied);
            return {.done = true};
        }
        Placing placing{.copy = true, .beside = true, .sources = {}, .parent = {}, .index = 0};
        for (const std::vector<Placed>& way : chosen) placing.sources.push_back(followed(way));
        return placed(studio, subject, tree.kinds, std::move(placing));
    }
    const Structural can = structure_of(studio);
    if (what == Structure::remove) {
        if (can.remove.empty()) return refused(selection.empty() ? "nothing" : "stays");
        const std::uint64_t before = studio.changes_seen();
        std::vector<std::string> requests;
        for (const Structural::Removal& one : can.remove) requests.push_back(one.request);
        // One of them that went with another before it (a line with the point it ends on) is gone when its turn comes.
        const Studio::Reply reply = together(studio, requests, [&](std::size_t index) { return !Tree{.studio = studio, .subject = subject}.way_to(can.remove[index].address).empty(); });
        if (!reply.done) return reply;
        (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[]}})", json(subject)));
        // What stood on what was taken out went with it, as the change told: said, so that nothing goes unseen.
        std::vector<std::string> others;
        if (const auto& changes = studio.workbench().governance().changes)
            for (const meng::agent::Delta& change : changes->read({.since = before, .subject = subject, .at = {}, .limit = 1000}))
                if (change.kind == "remove" && change.property.empty() && !std::ranges::contains(selection, change.address)) others.push_back(change.address);
        if (!others.empty()) {
            constexpr std::size_t named = 8;
            std::string which;
            for (const std::string& each : others | std::views::take(named)) which += (which.empty() ? "" : "\n") + each;
            if (others.size() > named) which += "\n…";
            studio.tell({.text = words("structure.also_gone", omui::Value{}.set("count", static_cast<double>(others.size()))), .more = std::move(which), .refused = false});
        }
        return reply;
    }
    const std::string& request = what == Structure::insert ? can.insert : what == Structure::up ? can.up : can.down;
    if (request.empty()) return refused(what == Structure::insert ? "takes_none" : selection.empty() ? "nothing" : "no_place");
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

Studio::Reply move_to(Studio& studio, std::string_view subject, std::span<const std::string> addresses, std::string_view onto, Where where) {
    Tree tree{.studio = studio, .subject = std::string(subject)};
    const std::vector<std::vector<Placed>> chosen = outermost(tree, addresses);
    if (chosen.empty()) return refused("nothing");
    std::vector<Placed> target = onto.empty() ? std::vector<Placed>{} : tree.way_to(onto);
    if (!onto.empty() && target.empty()) return refused("gone");
    for (const std::vector<Placed>& way : chosen)
        if (holds(way.back().address, onto)) return refused("into_self");
    Placing placing{.copy = false, .beside = false, .sources = {}, .parent = {}, .index = 0};
    for (const std::vector<Placed>& way : chosen) placing.sources.push_back(followed(way));
    if (where == Where::into || target.empty()) {
        placing.index = target.empty() ? tree.inside({}).size() : target.back().children;
        placing.parent = followed(target);
    } else {
        placing.index = target.back().index + (where == Where::after ? 1 : 0);
        target.pop_back();
        placing.parent = followed(target);
    }
    return placed(studio, std::string(subject), tree.kinds, std::move(placing));
}

}  // namespace mstudio::editors
