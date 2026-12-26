// The design service's contract (meng.agent.design@1): a designed subject's facets, read through a session as an
// agent and a generic editor read them, and its writes made as requests of its own catalog.
module meng.agent.cts;

import std;
import openas;
import meng.agent.control;
import mlibs.json;

namespace meng::agent::cts {

namespace {

using mlibs::cts::Check;
using mlibs::cts::Level;

// What one request was answered: its data (the first data record's `data`, as JSON) or its error's code.
struct Reply {
    std::string data, code, text;
    bool done = false;
    std::uint64_t fact = 0;
};

Reply ask(Session& session, std::string_view line) {
    // Held by the answer too: one given up here may still come.
    struct Coming {
        Reply out;
        bool ended = false;
    };
    const auto coming = std::make_shared<Coming>();
    bool& ended = coming->ended;
    session.request(line, [coming](std::string_view record) {
        auto& [out, ended] = *coming;
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed || !parsed->root().is_object()) return;
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["message"].text().value_or(root["text"].text().value_or(""));
        }
        if (kind == "result") {
            out.done = root["exitCode"].integer().value_or(-1) == 0;
            out.fact = static_cast<std::uint64_t>(root["fact"].integer().value_or(0));
            ended = true;
        }
    });
    // A subject reached elsewhere may answer later: the session pumped until it does.
    for (const auto began = std::chrono::steady_clock::now(); !ended && std::chrono::steady_clock::now() - began < std::chrono::seconds(30);) {
        session.poll();
        if (!ended) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return coming->out;
}

std::optional<mlibs::json::Document> parse(std::string_view text) {
    auto parsed = mlibs::json::Document::parse(text, "data");
    if (!parsed) return std::nullopt;
    return std::move(*parsed);
}

// Every node of the subject, depth first: `tree` asked once, as deep and as many as it goes.
struct Walked {
    std::vector<std::string> addresses, kinds, parents;
    std::vector<std::size_t> children;
    bool whole = true;
};
Walked walk(Session& session, std::string_view subject) {
    Walked out;
    const Reply reply = ask(session, std::format(R"({{"op":"tree","subject":{},"depth":32,"limit":1000}})", json_text(subject)));
    auto data = parse(reply.data);
    if (!reply.done || !data) {
        out.whole = false;
        return out;
    }
    for (const auto& node : data->root()["nodes"].items()) {
        out.addresses.push_back(node["address"].text().value_or(""));
        out.kinds.push_back(node["kind"].text().value_or(""));
        out.parents.push_back(node["parent"].text().value_or(""));
        out.children.push_back(static_cast<std::size_t>(node["children"].integer().value_or(0)));
    }
    out.whole = data->root()["cursor"].is_null();
    return out;
}

// Whether a JSON value is of a property's type.
bool of_type(ValueType type, mlibs::json::Node value, std::string_view values) {
    const auto numbers = [&](std::size_t least, std::size_t most) {
        if (!value.is_array() || value.size() < least || value.size() > most) return false;
        return std::ranges::all_of(value.items(), [](const mlibs::json::Node& item) { return item.is_number(); });
    };
    switch (type) {
        case ValueType::number: return value.is_number();
        case ValueType::integer: return value.is_integer();
        case ValueType::boolean: return value.is_boolean();
        case ValueType::text: return value.is_string();
        case ValueType::vector: return numbers(2, 4);
        case ValueType::color: {
            const std::string text = value.text().value_or("");
            return (text.size() == 7 || text.size() == 9) && text.front() == '#';
        }
        case ValueType::duration: return value.is_number() && *value.number() >= 0;
        case ValueType::ease: return value.is_string() || numbers(4, 4);
        case ValueType::choice: {
            const std::string word = value.text().value_or("\x01");
            return std::format(" {} ", values).contains(std::format(" {} ", word));
        }
        case ValueType::reference: return value.is_string() || value.is_null();
        case ValueType::rotation: return numbers(4, 4);
        case ValueType::list: return value.is_array();
        case ValueType::json: return true;
        case ValueType::path: return value.is_string();
        case ValueType::keys: {
            // Each key [seconds, value] or [seconds, value, ease], the times in order.
            if (!value.is_array()) return false;
            double last = -std::numeric_limits<double>::infinity();
            for (const auto& key : value.items()) {
                const auto parts = key.items();
                if (!key.is_array() || parts.size() < 2 || parts.size() > 3 || !parts[0].is_number() || !parts[1].is_number()) return false;
                if (parts.size() == 3 && !parts[2].is_string()) return false;
                if (*parts[0].number() < last) return false;
                last = *parts[0].number();
            }
            return true;
        }
    }
    return false;
}

// How many places `{"$<name>":{}}` a written request has.
std::size_t places(mlibs::json::Node value, std::string_view name) {
    if (value.is_object()) {
        const auto members = value.members();
        if (members.size() == 1 && members.front().first == name) return 1;
        std::size_t count = 0;
        for (const auto& [key, member] : members) count += places(member, name);
        return count;
    }
    std::size_t count = 0;
    if (value.is_array())
        for (const auto& item : value.items()) count += places(item, name);
    return count;
}

const meng::agent::control::CatalogEntry* entry_of(Subject& subject, std::string_view operation) {
    for (const auto& entry : subject.operations())
        if (entry.operation.name == operation) return &entry;
    return nullptr;
}

// A written request is the subject's own: an operation of its catalog that changes something.
void owns(Check& check, Subject& subject, std::string_view request, std::string_view what) {
    const std::string operation = operation_of(request);
    const auto* entry = entry_of(subject, operation);
    if (!check.that(entry != nullptr, std::format("{}: `{}` is an operation of `{}`'s catalog", what, operation, subject.name()))) return;
    check.that(entry->operation.effect != openas::Effect::read, std::format("{}: `{}` changes something (its effect is not `read`)", what, operation));
}

// The property `name` of a node as `props` answers it: its value (JSON) and its write.
struct Read {
    std::string value, write;
    bool found = false;
};
Read read_property(Session& session, std::string_view subject, std::string_view address, std::string_view name) {
    Read out;
    const Reply reply = ask(session, std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(subject), json_text(address)));
    auto data = parse(reply.data);
    if (!data) return out;
    for (const auto& property : data->root()["properties"].items())
        if (property["name"].text() == name) {
            out.value = property["value"].dump();
            out.write = property["write"].is_null() ? std::string() : property["write"].dump();
            out.found = true;
        }
    return out;
}

// Its sources' texts as a JSON object by path: what `diff` takes as a state.
std::string texts_json(Design& design) {
    std::string out = "{";
    if (Sources* sources = design.sources())
        for (const auto& [path, text] : sources->texts()) out += std::format("{}{}:{}", out.size() > 1 ? "," : "", json_text(path), json_text(text));
    return out + "}";
}

// A reach as a claim's members, apart from `reach` in time and space: after its stretch, beyond its area.
std::string apart_from(const Reach& reach) {
    Reach apart;
    if (reach.span) apart.span = std::array{(*reach.span)[1] + 1, (*reach.span)[1] + 2};
    if (reach.region) apart.region = std::array{(*reach.region)[0] + (*reach.region)[2] + 1, (*reach.region)[1] + (*reach.region)[3] + 1, 1.0, 1.0};
    return reach_members(apart);
}

std::string texts_of(Design& design) {
    std::string out;
    if (Sources* sources = design.sources())
        for (const auto& [path, text] : sources->texts()) out += std::format("{}\n{}\n", path, text);
    return out;
}

}  // namespace

void declare_design(const DesignProbe& probe, mlibs::cts::Against who, std::source_location at) {
    // What the subject has: its facets, by their names.
    const Facets facets = probe.make()->facets();
    // A probe that names no world leaves the world's case unsupported (a subject of several documents, some without).
    who.has = [facets, world = !probe.world.empty()](std::string_view facet) { return (facet != "world" || world) && std::ranges::contains(facet_names(facets), facet); };
    if (who.subject.empty()) who.subject = std::string(probe.make()->name());
    mlibs::cts::against(
        std::move(who),
        [&probe, at] {
            const std::string of(design_contract);
            mlibs::cts::declare({.id = "design.describe", .contract = of, .level = Level::semantic, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Reply here = ask(session, R"({"op":"subjects"})");
                                     auto data = parse(here.data);
                                     if (!check.that(data.has_value(), "`subjects` answers")) return;
                                     const auto listed = data->root()["subjects"][0]["design"];
                                     check.equal(listed["protocol"].text().value_or(""), std::string(design_protocol), "the protocol `subjects` gives");
                                     std::vector<std::string> named;
                                     for (const auto& facet : listed["facets"].items()) named.push_back(facet.text().value_or(""));
                                     std::vector<std::string> has;
                                     for (const auto name : facet_names(subject->facets())) has.emplace_back(name);
                                     check.that(named == has, "the facets `subjects` lists are those it has");
                                     const Reply described = ask(session, std::format(R"({{"op":"describe","subject":{}}})", json_text(subject->name())));
                                     auto brief = parse(described.data);
                                     check.that(brief && brief->root()["design"]["protocol"].text() == design_protocol, "`describe` gives the protocol too");
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.tree.walk", .contract = of, .level = Level::semantic, .needs = {"structure"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Walked walked = walk(session, subject->name());
                                     if (!check.that(walked.whole && !walked.addresses.empty(), "the whole tree is read, and has nodes")) return;
                                     std::set<std::string> unique(walked.addresses.begin(), walked.addresses.end());
                                     check.equal(unique.size(), walked.addresses.size(), "every address once");
                                     for (std::size_t index = 0; index < walked.addresses.size(); ++index) {
                                         check.that(!walked.kinds[index].empty(), std::format("`{}` has a kind", walked.addresses[index]));
                                         const auto inside = static_cast<std::size_t>(std::ranges::count(walked.parents, walked.addresses[index]));
                                         check.equal(inside, walked.children[index], std::format("`{}`'s children, as counted and as listed", walked.addresses[index]));
                                         check.that(walked.parents[index].empty() || unique.contains(walked.parents[index]),
                                                    std::format("`{}`'s parent is a node", walked.addresses[index]));
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.tree.pages", .contract = of, .level = Level::semantic, .needs = {"structure"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Walked whole = walk(session, subject->name());
                                     std::vector<std::string> paged;
                                     std::string cursor = "0";
                                     for (std::size_t page = 0; page <= whole.addresses.size() + 1 && cursor != "null"; ++page) {
                                         const Reply reply = ask(session, std::format(R"({{"op":"tree","subject":{},"depth":32,"limit":1,"cursor":{}}})",
                                                                                      json_text(subject->name()), cursor));
                                         auto data = parse(reply.data);
                                         if (!check.that(data.has_value(), "a page is answered")) return;
                                         for (const auto& node : data->root()["nodes"].items()) paged.push_back(node["address"].text().value_or(""));
                                         cursor = data->root()["cursor"].dump();
                                     }
                                     check.that(paged == whole.addresses, "a page at a time, the same nodes in the same order");
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.tree.filter", .contract = of, .level = Level::semantic, .needs = {"structure"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Walked whole = walk(session, subject->name());
                                     if (!check.that(!whole.kinds.empty(), "it has nodes")) return;
                                     const std::string kind = whole.kinds.back();
                                     const Reply reply = ask(session, std::format(R"({{"op":"tree","subject":{},"depth":32,"limit":1000,"kind":{}}})",
                                                                                  json_text(subject->name()), json_text(kind)));
                                     auto data = parse(reply.data);
                                     if (!check.that(data.has_value(), "the filtered tree is answered")) return;
                                     std::size_t count = 0;
                                     for (const auto& node : data->root()["nodes"].items()) {
                                         check.that(node["kind"].text() == kind, std::format("only `{}` nodes", kind));
                                         ++count;
                                     }
                                     check.equal(count, static_cast<std::size_t>(std::ranges::count(whole.kinds, kind)), std::format("every `{}` node", kind));
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.props.types", .contract = of, .level = Level::semantic, .needs = {"structure", "properties"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     for (const std::string& address : walk(session, subject->name()).addresses) {
                                         const Reply reply = ask(session, std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(subject->name()), json_text(address)));
                                         auto data = parse(reply.data);
                                         if (!check.that(reply.done && data.has_value(), std::format("`{}`'s properties are answered", address))) continue;
                                         for (const auto& property : data->root()["properties"].items()) {
                                             const std::string name = property["name"].text().value_or("");
                                             const auto type = parse_value_type(property["type"].text().value_or(""));
                                             if (!check.that(type.has_value(), std::format("`{}`.{}: a type of the protocol", address, name))) continue;
                                             const bool absent = property["value"].is_null() && property["optional"].boolean().value_or(false);
                                             // Its words are a list, a word each.
                                             const auto offered = property["values"];
                                             std::string values;
                                             for (const auto& word : offered.items()) values += (values.empty() ? "" : " ") + word.text().value_or("");
                                             check.that(!offered || (offered.is_array() && std::ranges::all_of(offered.items(), [](const mlibs::json::Node& word) { return word.text().has_value(); })),
                                                        std::format("`{}`.{}: its `values` is a list of words, not {}", address, name, offered.dump()));
                                             check.that(absent || of_type(*type, property["value"], values),
                                                        std::format("`{}`.{}: its value {} is a {}", address, name, property["value"].dump(), value_type_name(*type)));
                                             if (const auto fallback = property["fallback"])
                                                 check.that(absent && of_type(*type, fallback, values),
                                                            std::format("`{}`.{}: what applies without a value, {}, is a {}, said where there is none", address, name, fallback.dump(), value_type_name(*type)));
                                         }
                                     }
                                 }},
                                at);
            mlibs::cts::declare(
                {.id = "design.props.writes", .contract = of, .level = Level::semantic, .needs = {"structure", "properties", "operations"}, .body = [&probe](Check& check) {
                     auto subject = probe.make();
                     SubjectSession session({subject.get()});
                     std::size_t writes = 0;
                     for (const std::string& address : walk(session, subject->name()).addresses) {
                         auto data = parse(ask(session, std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(subject->name()), json_text(address))).data);
                         if (!data) continue;
                         for (const auto& property : data->root()["properties"].items()) {
                             // What code computes is written by no request, and says where: `file:line`.
                             if (const std::string computed = property["computed"].text().value_or(""); !computed.empty()) {
                                 const std::size_t colon = computed.rfind(':');
                                 check.that(property["write"].is_null() && colon != std::string::npos && colon > 0 && colon + 1 < computed.size() &&
                                                computed.find_first_not_of("0123456789", colon + 1) == std::string::npos,
                                            std::format("`{}`.{}: computed at {} (a file and a line), and not written", address, property["name"].text().value_or(""), computed));
                             }
                             if (property["write"].is_null()) continue;
                             ++writes;
                             const std::string what = std::format("`{}`.{}'s write", address, property["name"].text().value_or(""));
                             check.equal(places(property["write"], "$value"), std::size_t{1}, std::format("{}: one place for the value", what));
                             owns(check, *subject, property["write"].dump(), what);
                         }
                     }
                     check.that(writes > 0, "some property is written, by a request of its catalog");
                     for (const NodeKind& kind : subject->kinds())
                         for (const std::string& request : {kind.insert, kind.remove, kind.move, kind.duplicate})
                             if (!request.empty()) owns(check, *subject, request, std::format("the kind `{}`'s structure", kind.kind));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "design.structure.changes", .contract = of, .level = Level::semantic, .needs = {"structure", "operations"}, .body = [&probe](Check& check) {
                     auto subject = probe.make();
                     auto changes = std::make_shared<Changes>();
                     SubjectSession session({subject.get()}, {.changes = changes});
                     const std::string name(subject->name());
                     struct One {
                         std::string address, kind, label;
                         bool operator==(const One&) const = default;
                     };
                     const auto inside = [&](std::string_view at) {
                         std::vector<One> out;
                         const Reply reply = ask(session, std::format(R"({{"op":"tree","subject":{},"at":{},"limit":1000}})", json_text(name), json_text(at)));
                         if (auto data = parse(reply.data))
                             for (const auto& node : data->root()["nodes"].items())
                                 out.push_back({node["address"].text().value_or(""), node["kind"].text().value_or(""), node["label"].text().value_or("")});
                         return out;
                     };
                     const auto has = [](const std::vector<One>& nodes, std::string_view address) { return std::ranges::contains(nodes, address, &One::address); };
                     // A request of a kind's done, told as `kind` of `address`, and taken back to the same nodes and texts.
                     const auto done = [&](const std::string& request, const std::string& what, const std::function<void(std::span<const Delta>)>& then) {
                         const std::string texts = texts_of(*subject);
                         const std::uint64_t since = changes->last();
                         const Reply reply = ask(session, request);
                         if (!reply.done) return check.that(!reply.text.empty(), std::format("{}: refused, saying why", what)), false;
                         then(changes->read({.since = since, .subject = name, .at = {}, .limit = 1000}));
                         const Reply back = ask(session, R"({"op":"undo"})");
                         check.that(back.done, std::format("{}: taken back: {}", what, back.text));
                         check.that(texts_of(*subject) == texts, std::format("{}: taken back, its sources are as they were", what));
                         return true;
                     };
                     const Walked all = walk(session, name);
                     std::size_t kinds = 0, worked = 0;
                     for (const NodeKind& kind : subject->kinds()) {
                         if (kind.insert.empty() && kind.remove.empty() && kind.move.empty() && kind.duplicate.empty()) continue;
                         ++kinds;
                         const auto found = kind.kind.empty() ? all.kinds.end() : std::ranges::find(all.kinds, kind.kind);
                         if (found == all.kinds.end() && !kind.kind.empty()) continue;  // none of it in the probe's first state
                         const auto index = static_cast<std::size_t>(found - all.kinds.begin());
                         const std::string at = kind.kind.empty() ? std::string() : all.addresses[index], holder = kind.kind.empty() ? std::string() : all.parents[index];
                         if (!kind.insert.empty()) {
                             const std::vector<One> before = inside(at);
                             const auto request = fill(kind.insert, {.value = {}, .parent = at, .address = {}, .index = static_cast<std::int64_t>(before.size())});
                             if (check.that(request.has_value(), std::format("`{}`'s insert needs a parent and an index alone", kind.kind)))
                                 worked += done(*request, std::format("one put into `{}` ({})", at, kind.kind), [&](std::span<const Delta> told) {
                                     const std::vector<One> after = inside(at);
                                     check.equal(after.size(), before.size() + 1, std::format("one more is inside `{}`", at));
                                     if (after.empty()) return;
                                     check.that(!has(before, after.back().address), std::format("the new one is at the place asked, the last: `{}`", after.back().address));
                                     check.that(!told.empty() && told.front().kind == "insert" && told.front().address == after.back().address,
                                                std::format("it is told as `insert` of the new node `{}`: {} of `{}`", after.back().address, told.empty() ? "nothing" : told.front().kind,
                                                            told.empty() ? "" : told.front().address));
                                 });
                         }
                         if (kind.kind.empty()) continue;
                         if (!kind.duplicate.empty()) {
                             const std::vector<One> before = inside(holder);
                             const auto original = std::ranges::find(before, at, &One::address);
                             const auto place = original - before.begin();
                             const auto request = fill(kind.duplicate, {.value = {}, .parent = holder, .address = at, .index = place + 1});
                             if (check.that(request.has_value() && original != before.end(), std::format("`{}`'s duplicate needs a parent, an address and an index alone", kind.kind)))
                                 worked += done(*request, std::format("`{}` ({}) copied beside itself", at, kind.kind), [&](std::span<const Delta> told) {
                                     const std::vector<One> after = inside(holder);
                                     if (!check.equal(after.size(), before.size() + 1, std::format("one more is inside `{}`", holder))) return;
                                     // Told as the copy it is: the one beside the original where nodes are named by place, a new
                                     // name where they are named.
                                     const std::string said = told.empty() ? std::string() : told.front().address;
                                     const auto copy = std::ranges::find(after, said, &One::address);
                                     check.that(!told.empty() && told.front().kind == "insert" && copy != after.end() && copy->kind == kind.kind &&
                                                    (copy - after.begin() == place + 1 || !has(before, said)),
                                                std::format("a copy of `{}`, of its kind, is put in and told as `insert` of itself: {} of `{}`", at,
                                                            told.empty() ? "nothing" : told.front().kind, said));
                                 });
                         }
                         if (!kind.remove.empty()) {
                             const std::vector<One> before = inside(holder);
                             const auto request = fill(kind.remove, {.value = {}, .parent = {}, .address = at, .index = {}});
                             // A kind may hold what stands on other things, and takes it with what it stands on: the node asked is
                             // told first, by its address; inside its holder there are as many fewer as were told removed there, so no
                             // node goes untold and none is told that did not go; every address told was there; and the one undo puts
                             // all of them back. Where nothing stands on another, that is one less.
                             if (check.that(request.has_value(), std::format("`{}`'s remove needs an address alone", kind.kind)) &&
                                 done(*request, std::format("`{}` ({}) taken out", at, kind.kind), [&](std::span<const Delta> told) {
                                     check.that(!told.empty() && told.front().kind == "remove" && told.front().address == at,
                                                std::format("it is told as `remove` of `{}`: {} of `{}`", at, told.empty() ? "nothing" : told.front().kind, told.empty() ? "" : told.front().address));
                                     std::size_t there = 0;
                                     for (const Delta& one : told) {
                                         if (one.kind != "remove") continue;
                                         check.that(std::ranges::contains(all.addresses, one.address), std::format("`{}`, told as removed, was there", one.address));
                                         if (has(before, one.address)) ++there;
                                     }
                                     check.equal(inside(holder).size() + there, before.size(), std::format("as many fewer are inside `{}` as were told removed there", holder));
                                 })) {
                                 ++worked;
                                 check.that(inside(holder) == before, std::format("the one undo puts back all that was inside `{}`", holder));
                             }
                         }
                         if (kind.move.empty()) continue;
                         // The first of those beside it, put before the third: second then.
                         const std::vector<One> before = inside(holder);
                         if (before.size() < 2 || before[0].kind != kind.kind || before[1].kind != kind.kind) continue;
                         const auto request = fill(kind.move, {.value = {}, .parent = holder, .address = before[0].address, .index = 2});
                         if (check.that(request.has_value(), std::format("`{}`'s move needs a parent, an address and an index alone", kind.kind)))
                             worked += done(*request, std::format("`{}` ({}) put before the third", before[0].address, kind.kind), [&](std::span<const Delta> told) {
                                 const std::vector<One> after = inside(holder);
                                 check.that(after.size() == before.size() && after[0].label == before[1].label && after[1].label == before[0].label,
                                            std::format("it is the second then: an index is a place as it is before the move"));
                                 check.that(!told.empty() && told.front().kind == "move" && told.front().address == before[0].address,
                                            std::format("it is told as `move` of `{}`: {} of `{}`", before[0].address, told.empty() ? "nothing" : told.front().kind,
                                                        told.empty() ? "" : told.front().address));
                             });
                     }
                     check.that(kinds == 0 || worked > 0, "a kind's request is done");
                 }},
                at);
            mlibs::cts::declare({.id = "design.write.path",
                                 .contract = of,
                                 .level = Level::exact,
                                 .needs = {"properties", "operations"},
                                 .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     auto facts = std::make_shared<Facts>();
                                     SubjectSession session({subject.get()}, {.facts = facts});
                                     const Read before = read_property(session, subject->name(), probe.address, probe.property);
                                     if (!check.that(before.found && !before.write.empty(), std::format("`{}`.{} is written by a request", probe.address, probe.property))) return;
                                     const auto request = fill(before.write, {.value = probe.value});
                                     if (!check.that(request.has_value(), request ? std::string() : request.error())) return;
                                     const std::string texts = texts_of(*subject);
                                     const Reply written = ask(session, *request);
                                     check.that(written.done, std::format("the write is done: {}", written.text));
                                     auto value = parse(probe.value);
                                     check.equal(read_property(session, subject->name(), probe.address, probe.property).value, value ? value->root().dump() : probe.value,
                                                 "the property now has the value written");
                                     const auto recorded = facts->read({.limit = 1});
                                     check.that(!recorded.empty() && recorded.back().operation == operation_of(*request) && recorded.back().outcome == "done",
                                                "the write is on record as its operation, done");
                                     if (subject->sources()) check.that(texts_of(*subject) != texts, "its sources changed with it");
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.write.inverse",
                                 .contract = of,
                                 .level = Level::exact,
                                 .needs = {"properties", "operations", "sources"},
                                 .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const std::string texts = texts_of(*subject);
                                     const Read before = read_property(session, subject->name(), probe.address, probe.property);
                                     if (!check.that(before.found && !before.write.empty(), "the property is written by a request")) return;
                                     const auto forth = fill(before.write, {.value = probe.value});
                                     const auto back = fill(before.write, {.value = before.value});
                                     if (!check.that(forth && back, "both requests are filled")) return;
                                     check.that(ask(session, *forth).done && ask(session, *back).done, "the write and its inverse are done");
                                     check.that(texts_of(*subject) == texts, "the value before, written back: the sources byte for byte as they were");
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.changes.follow",
                                 .contract = of,
                                 .level = Level::exact,
                                 .needs = {"properties", "operations", "sources"},
                                 .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     // Two readers of one book, and the writer: the same changes for both, then the writer's own taken back.
                                     auto book = std::make_shared<Changes>();
                                     SubjectSession writer({subject.get()}, {.actor = {openas::Kind::agent, "writer", {}}, .changes = book});
                                     SubjectSession reader({subject.get()}, {.actor = {openas::Kind::agent, "reader", {}}, .changes = book});
                                     const std::string texts = texts_of(*subject);
                                     const Read before = read_property(writer, subject->name(), probe.address, probe.property);
                                     if (!check.that(before.found && !before.write.empty(), "the property is written by a request")) return;
                                     const auto forth = fill(before.write, {.value = probe.value});
                                     if (!check.that(forth && ask(writer, *forth).done, "the write is done")) return;
                                     const std::string asked = std::format(R"({{"op":"changes","subject":{},"since":0}})", json_text(subject->name()));
                                     const std::string first = ask(reader, asked).data, second = ask(writer, asked).data;
                                     check.that(!first.empty() && first == second, "two readers from one cursor read the same changes");
                                     auto read = parse(first);
                                     bool named = false;
                                     std::uint64_t cursor = 0;
                                     if (read)
                                         for (const auto& change : read->root()["changes"].items()) {
                                             named = named || (change["address"].text() == probe.address && change["property"].text() == probe.property);
                                             cursor = static_cast<std::uint64_t>(change["cursor"].integer().value_or(0));
                                         }
                                     check.that(named, std::format("the write is a change at `{}`, `{}`", probe.address, probe.property));
                                     auto after = parse(ask(reader, std::format(R"({{"op":"changes","subject":{},"since":{}}})", json_text(subject->name()), cursor)).data);
                                     check.that(after && after->root()["changes"].size() == 0, "from its cursor, a reader goes on with nothing read twice");
                                     check.that(ask(reader, R"({"op":"undo"})").code == "not-found", "another participant has nothing of its own to take back");
                                     check.that(ask(writer, R"({"op":"undo"})").done, "the writer takes its own change back");
                                     check.that(texts_of(*subject) == texts, "taken back: the sources byte for byte as they were");
                                     check.that(ask(writer, R"({"op":"redo"})").done && texts_of(*subject) != texts, "done again");
                                     check.that(ask(writer, R"({"op":"undo"})").done && texts_of(*subject) == texts, "and taken back again, byte for byte");
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.time.spans", .contract = of, .level = Level::semantic, .needs = {"time", "structure"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Walked walked = walk(session, subject->name());
                                     auto data = parse(ask(session, std::format(R"({{"op":"time","subject":{},"at":{}}})", json_text(subject->name()), json_text(probe.picture))).data);
                                     if (!check.that(data.has_value(), "`time` answers")) return;
                                     const auto root = data->root();
                                     const bool ends = root["ends"].boolean().value_or(true);
                                     const double duration = root["duration"].number().value_or(0);
                                     check.that(!ends || duration >= 0, "its length is not negative");
                                     for (const auto& span : root["spans"].items()) {
                                         const std::string address = span["address"].text().value_or("");
                                         const double start = span["start"].number().value_or(-1), end = span["end"].number().value_or(-1);
                                         check.that(std::ranges::contains(walked.addresses, address), std::format("the span's `{}` is a node", address));
                                         check.that(probe.picture.empty() || address == probe.picture || address.starts_with(probe.picture + "/"),
                                                    std::format("the span's `{}` is within `{}`", address, probe.picture));
                                         check.that(start >= 0 && start <= end && (!ends || end <= duration), std::format("`{}` runs within the length", address));
                                         if (!span["write"].is_null()) owns(check, *subject, span["write"].dump(), std::format("`{}`'s length", address));
                                         if (const auto starts = span["starts"]) owns(check, *subject, starts.dump(), std::format("`{}`'s start, its end staying", address));
                                         if (const auto moves = span["moves"]) owns(check, *subject, moves.dump(), std::format("`{}` moved", address));
                                         for (const std::string_view name : {"stretches", "splits", "removes", "closes"})
                                             if (const auto further = span[name]) owns(check, *subject, further.dump(), std::format("`{}`'s `{}`", address, name));
                                         if (const auto row = span["row"].text())
                                             check.that(std::ranges::any_of(root["rows"].items(), [&](const auto& one) { return one["address"].text() == *row; }), std::format("`{}`'s row `{}` is one of them", address, *row));
                                     }
                                     for (const auto& row : root["rows"].items())
                                         check.that(std::ranges::contains(walked.addresses, std::string(row["address"].text().value_or(""))), std::format("the row `{}` is a node", row["address"].text().value_or("")));
                                     // One taken out by its span's request is put back to the byte.
                                     for (const auto& span : root["spans"].items()) {
                                         const auto removes = span["removes"];
                                         if (!removes) continue;
                                         // The texts, where they are offered (a proxy's are not), and the tree.
                                         const std::string address = span["address"].text().value_or(""), texts = texts_of(*subject);
                                         check.that(ask(session, removes.dump()).done, "a span is taken out by its `removes`");
                                         check.that(!std::ranges::contains(walk(session, subject->name()).addresses, address), std::format("`{}` is no longer a node", address));
                                         check.that(ask(session, R"({"op":"undo"})").done && texts_of(*subject) == texts, "taken back: the sources byte for byte as they were");
                                         check.that(std::ranges::contains(walk(session, subject->name()).addresses, address), std::format("`{}` is a node again", address));
                                         break;
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.preview.same", .contract = of, .level = Level::exact, .needs = {"preview"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const std::string line = std::format(R"({{"op":"preview","subject":{},"at":{},"time":{}}})", json_text(subject->name()), json_text(probe.picture), probe.time);
                                     auto first = parse(ask(session, line).data);
                                     auto second = parse(ask(session, line).data);
                                     if (!check.that(first && second, "a picture is drawn, twice")) return;
                                     check.equal(first->root()["hash"].dump(), second->root()["hash"].dump(), "the same moment, the same bytes");
                                     check.that(first->root()["size"].integer().value_or(0) > 0, "and they are some");
                                     if (first->root()["format"].text() == rgba8)
                                         check.equal(first->root()["size"].integer().value_or(0), first->root()["width"].integer().value_or(0) * first->root()["height"].integer().value_or(0) * 4,
                                                     "raw pixels: four bytes a pixel");
                                     check.evidence("preview.hash", first->root()["hash"].text().value_or(""));
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.at.drawn", .contract = of, .level = Level::exact, .needs = {"preview"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     auto data = parse(ask(session, std::format(R"({{"op":"at","subject":{},"of":{},"x":{},"y":{},"time":{}}})", json_text(subject->name()),
                                                                                json_text(probe.picture), probe.x, probe.y, probe.time))
                                                           .data);
                                     if (!check.that(data.has_value(), "`at` answers")) return;
                                     check.equal(data->root()["address"].text().value_or(""), probe.drawn, "the node that drew the pixel");
                                 }},
                                at);
            // Where each node is drawn: a node of the structure, a box of some size, the pixel's node's box around the
            // pixel, and every property a move or a resize names the node's own and written by a request it owns.
            mlibs::cts::declare({.id = "design.space.boxes", .contract = of, .level = Level::semantic, .needs = {"space", "structure", "properties"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Walked walked = walk(session, subject->name());
                                     auto data = parse(ask(session, std::format(R"({{"op":"space","subject":{},"of":{},"time":{}}})", json_text(subject->name()),
                                                                                json_text(probe.picture), probe.time))
                                                           .data);
                                     if (!check.that(data.has_value(), "`space` answers")) return;
                                     bool drawn = probe.drawn.empty();
                                     for (const auto& box : data->root()["boxes"].items()) {
                                         const std::string address = box["address"].text().value_or("");
                                         const auto at = box["box"].items();
                                         check.that(std::ranges::contains(walked.addresses, address), std::format("the box's `{}` is a node", address));
                                         if (!check.that(at.size() == 4 && std::ranges::all_of(at, [](const mlibs::json::Node& n) { return n.number() && std::isfinite(*n.number()); }),
                                                         std::format("`{}`'s box is four numbers", address)))
                                             continue;
                                         const double x = *at[0].number(), y = *at[1].number(), width = *at[2].number(), height = *at[3].number();
                                         check.that(width >= 0 && height >= 0, std::format("`{}`'s box has a size", address));
                                         if (address == probe.drawn && probe.x >= x && probe.x <= x + width && probe.y >= y && probe.y <= y + height) drawn = true;
                                         auto props = parse(ask(session, std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(subject->name()), json_text(address))).data);
                                         for (const std::string_view member : {"moves", "sizes"})
                                             for (const auto& name : box[member].items()) {
                                                 const std::string property = name.text().value_or("");
                                                 const std::string base = property.substr(0, property.find('/'));
                                                 std::string write;
                                                 if (props)
                                                     for (const auto& one : props->root()["properties"].items())
                                                         if (one["name"].text() == base && one["write"].is_object()) write = one["write"].dump();
                                                 if (check.that(!write.empty(), std::format("`{}` of `{}` ({}) is written by a request", property, address, member)))
                                                     owns(check, *subject, write, std::format("`{}`'s {}", address, base));
                                             }
                                     }
                                     check.that(drawn, std::format("the box of `{}`, which drew ({}, {}), holds that pixel", probe.drawn, probe.x, probe.y));
                                 }},
                                at);
            // Where each node of a world is in three dimensions: a node of the structure, a place and a size of finite
            // numbers, a turn of unit length, a shape an editor draws or a form of its own, and each property a move, a turn or a resize names
            // the node's own, of its kind (a vector, a rotation, a number or a vector), written by a request it owns.
            mlibs::cts::declare({.id = "design.world.placements", .contract = of, .level = Level::semantic, .needs = {"world", "structure", "properties"},
                                 .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const Walked walked = walk(session, subject->name());
                                     auto data = parse(ask(session, std::format(R"({{"op":"space","subject":{},"of":{},"time":{},"dimensions":3}})", json_text(subject->name()),
                                                                                json_text(probe.world), probe.time))
                                                           .data);
                                     if (!check.that(data.has_value() && data->root()["placements"].is_array(), "`space` in three dimensions answers placements")) return;
                                     check.that(data->root()["placements"].size() > 0, "the world places a node");
                                     const auto finite = [](const mlibs::json::Node& list, std::size_t count) {
                                         const auto items = list.items();
                                         return items.size() == count && std::ranges::all_of(items, [](const mlibs::json::Node& n) { return n.number() && std::isfinite(*n.number()); });
                                     };
                                     for (const auto& placed : data->root()["placements"].items()) {
                                         const std::string address = placed["address"].text().value_or("");
                                         check.that(std::ranges::contains(walked.addresses, address), std::format("the placement's `{}` is a node", address));
                                         check.that(finite(placed["position"], 3), std::format("`{}`'s place is three numbers", address));
                                         if (check.that(finite(placed["size"], 3), std::format("`{}`'s size is three numbers", address)))
                                             check.that(std::ranges::all_of(placed["size"].items(), [](const mlibs::json::Node& n) { return *n.number() >= 0; }),
                                                        std::format("`{}`'s size is not below 0", address));
                                         if (check.that(finite(placed["rotation"], 4), std::format("`{}`'s turn is four numbers", address))) {
                                             double length = 0;
                                             for (const auto& component : placed["rotation"].items()) length += *component.number() * *component.number();
                                             check.that(std::abs(std::sqrt(length) - 1) < 1e-3, std::format("`{}`'s turn is a unit quaternion", address));
                                         }
                                         const std::string shape = placed["shape"].text().value_or("");
                                         if (shape == "own") {
                                             // None of an editor's: its form is asked for, a mesh stored (`omsh`).
                                             const auto form = parse(ask(session, std::format(R"({{"op":"form","subject":{},"at":{},"time":{},"bytes":false}})", json_text(subject->name()), json_text(address), probe.time)).data);
                                             check.that(form && form->root()["format"].text() == "omsh" && form->root()["size"].integer().value_or(0) > 0, std::format("`{}`'s own form is given", address));
                                         } else {
                                             check.that(shape == "box" || shape == "sphere" || shape == "cylinder" || shape == "plane", std::format("`{}`'s shape `{}` is one an editor draws", address, shape));
                                         }
                                         auto props = parse(ask(session, std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(subject->name()), json_text(address))).data);
                                         for (const auto& [member, types] : std::array<std::pair<std::string_view, std::array<std::string_view, 2>>, 3>{
                                                  {{"moves", {"vector", "vector"}}, {"turns", {"rotation", "rotation"}}, {"sizes", {"number", "vector"}}}}) {
                                             const std::string property = placed[member].text().value_or("");
                                             if (property.empty()) continue;
                                             std::string write, type;
                                             if (props)
                                                 for (const auto& one : props->root()["properties"].items())
                                                     if (one["name"].text() == property) {
                                                         type = one["type"].text().value_or("");
                                                         if (one["write"].is_object()) write = one["write"].dump();
                                                     }
                                             check.that(type == types[0] || type == types[1], std::format("`{}` of `{}` ({}) is a {} (it is `{}`)", property, address, member, types[0], type));
                                             if (check.that(!write.empty(), std::format("`{}` of `{}` ({}) is written by a request", property, address, member)))
                                                 owns(check, *subject, write, std::format("`{}`'s {}", address, property));
                                         }
                                     }
                                 }},
                                at);
            // Another state's texts read as it is: from the texts before a write, the write is what differs, at its
            // address and property, with the value written; from the texts now, nothing; `to` the same as `from`, nothing.
            mlibs::cts::declare({.id = "design.diff.changes",
                                 .contract = of,
                                 .level = Level::exact,
                                 .needs = {"diff", "sources", "properties", "operations"},
                                 .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const std::string name = json_text(subject->name());
                                     const std::string before = texts_json(*subject);
                                     const Read property = read_property(session, subject->name(), probe.address, probe.property);
                                     if (!check.that(property.found && !property.write.empty(), "the property is written by a request")) return;
                                     const auto request = fill(property.write, {.value = probe.value});
                                     if (!check.that(request && ask(session, *request).done, "the write is done")) return;
                                     auto data = parse(ask(session, std::format(R"({{"op":"diff","subject":{},"from":{}}})", name, before)).data);
                                     if (!check.that(data.has_value(), "`diff` answers")) return;
                                     auto value = parse(probe.value);
                                     bool found = false;
                                     for (const auto& change : data->root()["changes"].items())
                                         if (change["address"].text() == probe.address && change["property"].text() == probe.property) {
                                             found = true;
                                             check.equal(change["change"].text().value_or(""), std::string("changed"), "a value changed");
                                             check.equal(change["after"].dump(), value ? value->root().dump() : probe.value, "to the value written");
                                             auto was = parse(property.value);
                                             check.equal(change["before"].dump(), was ? was->root().dump() : property.value, "from the value it had");
                                         }
                                     check.that(found, std::format("the write is a change at `{}`, `{}`", probe.address, probe.property));
                                     check.that(data->root()["whole"].boolean().value_or(false), "both states read whole");
                                     auto now = parse(ask(session, std::format(R"({{"op":"diff","subject":{},"from":{}}})", name, texts_json(*subject))).data);
                                     check.that(now && now->root()["changes"].size() == 0, "from the texts now: nothing differs");
                                     auto same = parse(ask(session, std::format(R"({{"op":"diff","subject":{},"from":{},"to":{}}})", name, before, before)).data);
                                     check.that(same && same->root()["changes"].size() == 0, "`to` the same as `from`: nothing differs");
                                     check.equal(ask(session, std::format(R"({{"op":"diff","subject":{},"from":{{"no such source":"x"}}}})", name)).code,
                                                 std::string(openas::error_code::invalid_argument), "a state that does not read is refused");
                                 }},
                                at);
            // Claim units: a write reaches a stretch of its node's time or an area of it; another's claim on the same node
            // and property elsewhere in time and space stands beside it and lets the write through; one where it reaches
            // holds it.
            mlibs::cts::declare({.id = "design.reach.claims",
                                 .contract = of,
                                 .level = Level::exact,
                                 .needs = {"reach", "properties", "operations"},
                                 .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     auto book = std::make_shared<Claims>();
                                     const auto clock = [] { return 10.0; };
                                     SubjectSession holder({subject.get()}, {.actor = {openas::Kind::agent, "holder", {}}, .claims = book, .clock = clock});
                                     SubjectSession writer({subject.get()}, {.actor = {openas::Kind::agent, "writer", {}}, .claims = book, .clock = clock});
                                     const std::string name = json_text(subject->name());
                                     const Read property = read_property(writer, subject->name(), probe.address, probe.property);
                                     if (!check.that(property.found && !property.write.empty(), "the property is written by a request")) return;
                                     const auto forth = fill(property.write, {.value = probe.value});
                                     const auto back = fill(property.write, {.value = property.value});
                                     if (!check.that(forth && back, "its write takes the values")) return;
                                     const auto place_of = [&](const std::string& line) -> std::optional<Design::Place> {
                                         auto parsed = parse_request(line);
                                         return parsed ? subject->place_of(*parsed) : std::nullopt;
                                     };
                                     const auto first = place_of(*forth);
                                     if (!check.that(first && (first->reach.span || first->reach.region), "the write reaches a stretch of time or an area")) return;
                                     const std::string claim = std::format(R"({{"op":"claim","subject":{},"at":{},"property":{})", name, json_text(first->address), json_text(first->property));
                                     check.that(ask(holder, std::format("{}{}}}", claim, apart_from(first->reach))).done, "a claim elsewhere in time and space is taken");
                                     check.that(ask(writer, *forth).done, "it does not hold the write");
                                     const auto second = place_of(*back);
                                     if (!check.that(second.has_value(), "the write back has a place")) return;
                                     check.that(ask(holder, std::format("{}{}}}", claim, reach_members(second->reach))).done, "a claim where the write reaches is taken beside it");
                                     check.equal(ask(writer, *back).code, std::string(openas::error_code::refused), "it holds the write");
                                     check.equal(ask(writer, std::format("{}{}}}", claim, reach_members(second->reach))).code, std::string(openas::error_code::refused),
                                                 "and another's claim on the same stretch and area waits");
                                 }},
                                at);
            // The assets it holds or uses (none is an answer too): each named once; each use a node of its structure;
            // `at` and `id` pick among them; an asset's picture where it draws pictures.
            mlibs::cts::declare({.id = "design.assets.references", .contract = of, .level = Level::semantic, .needs = {"assets", "structure"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession session({subject.get()});
                                     const std::string name = json_text(subject->name());
                                     const Walked walked = walk(session, subject->name());
                                     auto data = parse(ask(session, std::format(R"({{"op":"assets","subject":{}}})", name)).data);
                                     if (!check.that(data.has_value(), "`assets` answers")) return;
                                     std::set<std::string> ids;
                                     std::string used, user;
                                     for (const auto& asset : data->root()["assets"].items()) {
                                         const std::string id = asset["id"].text().value_or("");
                                         check.that(!id.empty() && ids.insert(id).second, std::format("the asset `{}` is named once", id));
                                         check.that(!asset["kind"].text().value_or("").empty(), std::format("`{}` has a kind", id));
                                         if (const auto hash = asset["hash"].text()) check.that(hash->starts_with("sha256:") && hash->size() == 71, std::format("`{}`'s hash is a sha256", id));
                                         for (const auto& address : asset["used_by"].items()) {
                                             check.that(std::ranges::contains(walked.addresses, address.text().value_or("")),
                                                        std::format("`{}` is used by `{}`, a node", id, address.text().value_or("")));
                                             if (used.empty()) used = id, user = address.text().value_or("");
                                         }
                                     }
                                     // None held or used (a design without any yet): the answer's shape alone is checked.
                                     check.equal(ask(session, std::format(R"({{"op":"assets","subject":{},"id":"no such asset"}})", name)).code, std::string(openas::error_code::not_found),
                                                 "an id it has not is not found");
                                     if (ids.empty()) return;
                                     const std::string first = *ids.begin();
                                     auto one = parse(ask(session, std::format(R"({{"op":"assets","subject":{},"id":{}}})", name, json_text(first))).data);
                                     check.that(one && one->root()["assets"].size() == 1, "`id` names one");
                                     if (!user.empty()) {
                                         auto under = parse(ask(session, std::format(R"({{"op":"assets","subject":{},"at":{}}})", name, json_text(user))).data);
                                         bool listed = false;
                                         if (under)
                                             for (const auto& asset : under->root()["assets"].items()) {
                                                 listed = listed || asset["id"].text() == used;
                                                 check.that(std::ranges::any_of(asset["used_by"].items(), [&](const mlibs::json::Node& address) {
                                                                return within(address.text().value_or(""), user);
                                                            }),
                                                            "`at`: those used at or under the node alone");
                                             }
                                         check.that(listed, std::format("`at` `{}`: `{}`, which it uses", user, used));
                                     }
                                     if (subject->facets().preview) {
                                         auto picture = parse(ask(session, std::format(R"({{"op":"preview","subject":{},"asset":{},"bytes":false}})", name, json_text(first))).data);
                                         check.that(picture && picture->root()["size"].integer().value_or(0) > 0, std::format("`{}` is drawn as a picture", first));
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "design.read.decided", .contract = of, .level = Level::semantic, .needs = {"structure"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     const auto session_with = [&](openas::Cap cap) {
                                         meng::agent::control::Policy policy;
                                         policy.cap = cap;
                                         return std::make_shared<const meng::agent::control::Access>(policy);
                                     };
                                     SubjectSession closed({subject.get()}, {.access = session_with(openas::Cap::none())});
                                     SubjectSession reading({subject.get()}, {.access = session_with(openas::Cap{openas::Effect::read})});
                                     const std::string line = std::format(R"({{"op":"tree","subject":{}}})", json_text(subject->name()));
                                     check.equal(ask(closed, line).code, std::string(openas::error_code::refused), "nothing allowed: the tree is refused");
                                     check.that(ask(reading, line).done, "reading allowed: the tree is answered");
                                     const Read property = read_property(reading, subject->name(), probe.address, probe.property);
                                     if (!property.write.empty()) {
                                         const auto request = fill(property.write, {.value = probe.value});
                                         if (request) check.equal(ask(reading, *request).code, std::string(openas::error_code::refused), "reading allowed: a write is refused");
                                     }
                                 }},
                                at);
            // A write a person is asked about first waits for them, whether the subject runs it itself or runs what
            // it delegates (an interface's action: Request::may_run): `needs-answer`, nothing changed; answered yes, done.
            mlibs::cts::declare({.id = "design.write.asked", .contract = of, .level = Level::semantic, .needs = {"properties"}, .body = [&probe](Check& check) {
                                     auto subject = probe.make();
                                     SubjectSession plain({subject.get()});
                                     const Read before = read_property(plain, subject->name(), probe.address, probe.property);
                                     if (!check.that(before.found && !before.write.empty(), std::format("`{}` of `{}` has a write", probe.property, probe.address))) return;
                                     const auto request = fill(before.write, {.value = probe.value});
                                     if (!check.that(request.has_value(), "its write takes the value")) return;
                                     meng::agent::control::Policy policy;
                                     policy.cap = openas::Cap{openas::Effect::external};
                                     policy.user.asks = std::vector<std::string>{operation_of(*request)};
                                     SubjectSession asking({subject.get()}, {.access = std::make_shared<const meng::agent::control::Access>(policy)});
                                     const Reply waits = ask(asking, *request);
                                     check.equal(waits.code, std::string(openas::error_code::needs_answer), "asked first: the write waits for its person");
                                     check.equal(read_property(plain, subject->name(), probe.address, probe.property).value, before.value, "and nothing changed");
                                     const std::string answered = std::format(R"({{"answer":"yes",{})", std::string_view(*request).substr(1));
                                     check.that(ask(asking, answered).done, "answered yes, it runs");
                                 }},
                                at);
        },
        at);
}

}  // namespace meng::agent::cts
