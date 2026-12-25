module meng.agent;

import std;
import openas;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import mlibs.names;
import mlibs.apart;
import mlibs.trace.api;
import :design;

namespace meng::agent {

std::string ways(std::initializer_list<std::string> each) {
    std::string out = "[";
    for (const std::string& way : each)
        if (!way.empty()) out += std::format("{}{}", out.size() > 1 ? "," : "", way);
    return out + "]";
}

namespace {

// A designed subject's protocol and facets, as `subjects` and `describe` give them: `,"design":{…}` (empty: not designed).
std::string design_member(Subject& subject) {
    const Design* design = subject.design();
    if (!design) return {};
    std::string facets;
    for (const std::string_view name : facet_names(design->facets())) facets += std::format("{}{}", facets.empty() ? "" : ",", json_text(name));
    return std::format(",\"design\":{{\"protocol\":{},\"facets\":[{}]}}", json_text(design_protocol), facets);
}

std::string described(Subject& subject) {
    const Capabilities can = subject.capabilities();
    return std::format("{{\"name\":{},\"interface\":{},\"capabilities\":{{\"observation\":{},\"budget\":{},\"control\":{},\"time\":{},\"causes\":{},"
                       "\"provenance\":{},\"preview\":{},\"history\":{}}},\"hash\":\"{:016x}\"{}}}",
                       json_text(subject.name()), json_text(subject.interface_name()), can.observation, can.budget, can.control, can.time, can.causes,
                       can.provenance, can.preview, can.history, subject.state_hash(), design_member(subject));
}

constexpr std::string_view cost_name(meng::agent::control::Cost cost) noexcept {
    switch (cost) {
        case meng::agent::control::Cost::instant: return "instant";
        case meng::agent::control::Cost::frame: return "frame";
        case meng::agent::control::Cost::bounded: return "bounded";
        case meng::agent::control::Cost::heavy: return "heavy";
    }
    return "?";
}

std::string requests(std::span<const std::string_view> lines) {
    std::string out = "[";
    for (std::size_t index = 0; index < lines.size(); ++index) out += std::format("{}{}", index ? "," : "", lines[index]);
    return out + "]";
}

// A set's words, a space between, as a JSON array.
std::string words_json(std::string_view words) {
    std::string out = "[";
    for (const auto word : std::views::split(words, ' '))
        if (!std::string_view(word).empty()) out += std::format("{}{}", out.size() > 1 ? "," : "", json_text(std::string_view(word)));
    return out + "]";
}

// A rule as `describe` gives it.
std::string rule_json(const meng::agent::control::Rule& rule) {
    std::string applies = "[";
    for (const std::string_view name : rule.applies) applies += std::format("{}{}", applies.size() > 1 ? "," : "", json_text(name));
    return std::format("{{\"name\":{},\"summary\":{},\"why\":{},\"applies\":{}],\"check\":{}{}{}}}", json_text(rule.name), json_text(rule.summary), json_text(rule.why), applies,
                       json_text(rule.check), rule.bad.empty() ? std::string() : std::format(",\"bad\":{}", rule.bad),
                       rule.good.empty() ? std::string() : std::format(",\"good\":{}", rule.good));
}

std::string describing_task(std::string_view task) { return std::format("{{\"op\":\"describe\",\"task\":{}}}", json_text(task)); }

// A summary's first clause: what an index says of an operation. The rest is told with the operation whole.
std::string_view clause_of(std::string_view summary) {
    std::size_t end = summary.size();
    for (const std::string_view at : {": ", "; ", " (", " — ", ". "}) end = std::min(end, summary.find(at, 12));
    return summary.substr(0, end);
}

// A task: its doc with the first of a subject, which a reader begins with, and with one asked for by its name.
std::string task_json(const meng::agent::control::Task& task, bool with_doc) {
    return std::format("{{\"name\":{},\"summary\":{},{}\"steps\":{}}}", json_text(task.name), json_text(task.summary),
                       with_doc && !task.doc.empty() ? std::format("\"doc\":{},", json_text(task.doc)) : std::string(), requests(task.steps));
}

// Briefly, for a reader that knows nothing yet: what it is, the tasks to begin with (its catalog's guide; the first one
// told whole), each operation's name, effect and first clause — and the requests that tell a task or an operation whole.
std::string brief(Subject& subject) {
    const meng::agent::control::Guide guide = subject.guide();
    std::string out = "{";
    if (!guide.about.empty()) out += std::format("\"about\":{},", json_text(guide.about));
    // A designed subject's facets come first: what a generic editor reads of it, whatever its catalog.
    if (const std::string design = design_member(subject); !design.empty()) out += design.substr(1) + ",";
    if (!guide.tasks.empty()) {
        out += "\"tasks\":[";
        for (std::size_t index = 0; index < guide.tasks.size(); ++index) {
            out += (index ? "," : "") + task_json(guide.tasks[index], index == 0);
        }
        out += "],";
    }
    if (!guide.rules.empty()) {
        out += "\"rules\":[";
        for (std::size_t index = 0; index < guide.rules.size(); ++index) out += std::format("{}{}", index ? "," : "", rule_json(guide.rules[index]));
        out += "],";
    }
    out += "\"operations\":[";
    bool first = true;
    for (const meng::agent::control::CatalogEntry& entry : subject.operations()) {
        if (!first) out += ',';
        first = false;
        out += std::format("{{\"name\":{},\"effect\":{},\"summary\":{}{}}}", json_text(entry.operation.name), json_text(openas::name(entry.operation.effect)),
                           json_text(clause_of(entry.summary)), entry.terminal ? ",\"terminal\":true" : "");
    }
    out += "],\"next\":[";
    if (guide.tasks.size() > 1) out += way_out("a task told whole: how it is done, and what to look at", describing_task(guide.tasks[1].name)) + ",";
    const auto operations = subject.operations();
    if (!operations.empty()) out += way_out("an operation told whole: its parameters, what it answers, its examples", std::format("{{\"op\":\"describe\",\"operation\":{}}}", json_text(operations.front().operation.name))) + ",";
    out += way_out("what answers an intent, in words", R"({"op":"find","q":"what you want to do"})") + "]}";
    return out;
}

// One operation whole: its parameters, what it answers, its cost, how it is undone, what to send next.
std::string whole(const meng::agent::control::CatalogEntry& entry) {
    std::string out = std::format("{{\"name\":{},\"effect\":{},\"summary\":{},\"parameters\":[", json_text(entry.operation.name),
                                  json_text(openas::name(entry.operation.effect)), json_text(entry.summary));
    bool first = true;
    for (const meng::agent::control::Parameter& parameter : entry.parameters) {
        if (!first) out += ',';
        first = false;
        out += std::format("{{\"name\":{},\"type\":{},\"doc\":{},\"optional\":{}{}}}", json_text(parameter.name), json_text(parameter.type), json_text(parameter.doc),
                           parameter.optional, parameter.values.empty() ? std::string() : std::format(",\"values\":{}", words_json(parameter.values)));
    }
    out += std::format("],\"result\":{},\"cost\":{},\"undo\":{},\"undoable\":{},\"cancellable\":{}", json_text(entry.result), json_text(cost_name(entry.cost)),
                       json_text(entry.undo), entry.undoable, entry.cancellable);
    if (!entry.examples.empty()) out += std::format(",\"examples\":{}", requests(entry.examples));
    if (!entry.next.empty()) {
        out += ",\"next\":[";
        for (std::size_t index = 0; index < entry.next.size(); ++index) out += std::format("{}{}", index ? "," : "", way_out(entry.next[index].why, entry.next[index].request));
        out += "]";
    }
    return out + "}";
}

// ── the ways out of an error (`next`): requests to send as they are ──

std::string describing_subject(std::string_view subject) { return std::format("{{\"op\":\"describe\",\"subject\":{}}}", json_text(subject)); }
std::string describing(std::string_view operation) { return std::format("{{\"op\":\"describe\",\"operation\":{}}}", json_text(operation)); }
inline constexpr std::string_view who_is_here = R"({"op":"subjects"})";

// For a name no subject has: the names nearest it — those it begins, or begins with; failing those, the ones
// the fewest letters off, two at the most (of equals, in the catalog's order; three at the most) — each
// described; then what its subject can do when it names one that is here, else who is here.
std::string nearest(std::span<Subject* const> subjects, std::string_view wanted) {
    struct Near {
        std::size_t      apart;
        std::string_view name;
    };
    std::vector<Near> near;
    const Subject* owner = nullptr;
    for (const Subject* subject : subjects) {
        if (wanted.starts_with(std::string(subject->name()) + ".")) owner = subject;
        for (const meng::agent::control::CatalogEntry& entry : subject->operations()) {
            const std::string_view name = entry.operation.name;
            // A name by its last part alone (`render` for `document.render`) is as near as a name begun.
            const bool unqualified = !wanted.contains('.') && name.ends_with(std::string(".") + std::string(wanted));
            const std::size_t distance = name.starts_with(wanted) || wanted.starts_with(name) || unqualified ? 0 : mlibs::names::distance(wanted, name);
            if (distance <= 2) near.push_back({distance, name});
        }
    }
    std::ranges::stable_sort(near, {}, &Near::apart);
    if (!near.empty()) std::erase_if(near, [least = near.front().apart](const Near& each) { return each.apart != least; });
    std::string out = "[";
    for (std::size_t index = 0; index < std::min<std::size_t>(near.size(), 3); ++index)
        out += std::format("{}{}", index ? "," : "", way_out(std::format("`{}` is an operation here: what it takes", near[index].name), describing(near[index].name)));
    if (owner) out += std::format("{}{}", out.size() > 1 ? "," : "", way_out(std::format("what `{}` can do", owner->name()), describing_subject(owner->name())));
    else out += std::format("{}{}", out.size() > 1 ? "," : "", way_out("who is here", who_is_here));
    return out + "]";
}

// The ways out a subject's own failure carries when it names none: the operation whole, and an example of it.
std::string ways_of(const meng::agent::control::CatalogEntry& entry) {
    return ways({way_out(std::format("what `{}` takes and answers", entry.operation.name), describing(entry.operation.name)),
                 entry.examples.empty() ? std::string() : way_out("a request of it that is well formed", entry.examples.front())});
}

// The request again, with a person's answer.
std::string answered(const Request& request) {
    std::string out = "{";
    for (const auto& [key, value] : request.document->root().members())
        if (key != "answer") out += std::format("{}:{},", json_text(key), value.dump());
    return out + "\"answer\":\"yes\"}";
}

// Of a closed set (its words a space between), the word `given` means: the one it begins or that begins it, else
// the fewest letters off (of equals, the set's order); the set's first when none is within two.
std::string_view word_meant(std::string_view words, std::string_view given) {
    std::string_view best;
    std::size_t least = 3;
    for (const auto part : std::views::split(words, ' ')) {
        const std::string_view word(part.begin(), part.end());
        if (word.empty()) continue;
        if (best.empty() && least == 3) best = word;  // the set's first, failing a nearer one
        const std::size_t distance = !given.empty() && (word.starts_with(given) || given.starts_with(word)) ? 0 : mlibs::names::distance(given, word);
        if (distance < least) least = distance, best = word;
    }
    return best;
}

// The subject whose operation a request is: by its operation, else as it names it ("": none).
std::string answering(std::span<Subject* const> subjects, const std::string& line) {
    const auto asked = mlibs::json::Document::parse(line, "request");
    if (!asked) return {};
    const std::string op = asked->root()["op"].text().value_or("");
    for (const Subject* each : subjects)
        if (std::ranges::contains(each->operations(), op, [](const meng::agent::control::CatalogEntry& entry) { return std::string_view(entry.operation.name); }))
            return std::string(each->name());
    return asked->root()["subject"].text().value_or("");
}

// A carried subject's command with the operation in it: "mstudio agent <operation> <app>" for ui.capture is
// "mstudio agent ui.capture <app>".
std::string through_of(std::string_view pattern, std::string_view operation) {
    std::string out(pattern);
    if (const auto at = out.find("<operation>"); at != std::string::npos) out.replace(at, 11, operation);
    else out += std::format(" {}", operation);
    return out;
}

// A JSON object with one member more, at its end.
std::string with_member(std::string object, std::string_view key, std::string_view text) {
    if (object.empty() || object.back() != '}') return object;
    object.pop_back();
    return object + std::format("{}{}:{}}}", object.size() > 1 ? "," : "", json_text(key), json_text(text));
}

// The request again, `name` set to `word`.
std::string with_word(const Request& request, std::string_view name, std::string_view word) {
    std::string out = "{";
    for (const auto& [key, value] : request.document->root().members())
        out += std::format("{}{}:{}", out.size() > 1 ? "," : "", json_text(key), key == name ? json_text(word) : value.dump());
    return out + "}";
}

}  // namespace

SubjectSession::SubjectSession(std::vector<Subject*> subjects, SessionOptions options) : subjects_(std::move(subjects)), options_(std::move(options)) {
    if (!options_.facts) options_.facts = std::make_shared<Facts>();
    if (!options_.changes) options_.changes = std::make_shared<Changes>();
    if (!options_.annotations) options_.annotations = std::make_shared<Annotations>();
    if (!options_.presence) options_.presence = std::make_shared<Presence>();
    if (!options_.acts) {
        options_.acts = std::make_shared<Acts>();
        follows_ = options_.acts->on_act([](const Act&) {});  // its own: what `acts` answers from the first request
    }
    if (!options_.acting.by.empty()) options_.proven = true;
    last_ = options_.last;
}

void SubjectSession::poll() {
    tell_ended();
    for (Subject* subject : subjects_) subject->poll();
}

void SubjectSession::tell_ended() {
    // Seats whose sitters went without `leave`: their subjects told, before anyone sits again.
    if (!options_.claims) return;
    for (const Claim& gone : options_.claims->ended_seats(now()))
        for (Subject* subject : subjects_)
            if (gone.part.starts_with(subject->name()) && gone.part.size() > subject->name().size() && gone.part[subject->name().size()] == '/')
                subject->seated(std::string_view(gone.part).substr(subject->name().size() + 1), gone.actor, false);
}

std::vector<Subject*> SubjectSession::reachable() const {
    std::vector<Subject*> all = subjects_;
    for (const Carried& carried : options_.carried)
        if (carried.subject && std::ranges::none_of(subjects_, [&](const Subject* held) { return held->name() == carried.subject->name(); })) all.push_back(carried.subject);
    return all;
}

std::string SubjectSession::through(const Subject& subject, std::string_view operation) const {
    if (std::ranges::contains(subjects_, &subject)) return {};
    const auto carried = std::ranges::find(options_.carried, &subject, &Carried::subject);
    return carried == options_.carried.end() ? std::string() : through_of(carried->through, operation);
}

namespace {

// `value` as JSON, each {"$last": pointer} in it replaced by that place in `last`; the pointer that led nowhere
// is left in `missing`.
std::string with_last(mlibs::json::Node value, mlibs::json::Node last, std::string& missing) {
    if (value.is_object()) {
        const auto members = value.members();
        if (members.size() == 1 && members.front().first == "$last") {
            const std::string pointer = members.front().second.text().value_or("?");
            const mlibs::json::Node found = last.at(pointer);
            if (!found && missing.empty()) missing = pointer;
            return found ? found.dump() : std::string("null");
        }
        std::string out = "{";
        for (const auto& [key, member] : members) out += std::format("{}{}:{}", out.size() > 1 ? "," : "", json_text(key), with_last(member, last, missing));
        return out + "}";
    }
    if (value.is_array()) {
        std::string out = "[";
        for (const auto& item : value.items()) out += std::format("{}{}", out.size() > 1 ? "," : "", with_last(item, last, missing));
        return out + "]";
    }
    return value.dump();
}

}  // namespace

namespace {

// The place a request reaches (openas §5.6), as its subject tells it: `<subject>/<address>`, the subject's name for
// the whole of it; none when it cannot tell. A designed subject's facets are at their `at` (`of` for `space`).
// The review requests, as `describe` and `find` read them: a subject that runs nothing here — the session answers them
// itself.
Subject& review_subject() {
    static CatalogSubject own("review", "meng.review@1", review::catalog::catalog, review::catalog::guide, review::catalog::listing);
    return own;
}

std::optional<std::string> place_in(Subject* subject, const Request& request) {
    if (!subject || !subject->design()) return std::nullopt;
    std::string address;
    if (design_request(request.op)) {
        address = request["at"].text().value_or(request["of"].text().value_or(""));
    } else {
        const auto place = subject->design()->place_of(request);
        if (!place) return std::nullopt;
        address = place->address;
    }
    return address.empty() ? std::string(subject->name()) : std::format("{}/{}", subject->name(), address);
}

// An agent's record in a subject (meng.agent.control's Trust): its batches of changes a person looked at and none of
// which was taken back, those taken back, and its requests there a person refused.
meng::agent::control::Record record_of(const Changes* changes, const Approvals* approvals, std::string_view actor, std::string_view subject) {
    meng::agent::control::Record out;
    if (changes) {
        std::map<std::uint64_t, std::pair<bool, bool>> batches;  // a batch: every change looked at, any taken back
        for (const Delta& delta : changes->read({.since = 0, .subject = subject, .at = {}, .limit = std::numeric_limits<std::size_t>::max()})) {
            if (openas::short_form(delta.actor) != actor) continue;
            auto& [reviewed, undone] = batches.try_emplace(delta.batch, true, false).first->second;
            reviewed = reviewed && delta.reviewed;
            undone = undone || delta.undone;
        }
        for (const auto& [batch, marks] : batches) {
            if (marks.second) ++out.undone;
            else if (marks.first) ++out.kept;
        }
    }
    if (approvals)
        for (const Approval& approval : approvals->list(actor))
            if (approval.subject == subject && approval.state == Approval::State::refused) ++out.refused;
    return out;
}

// The level an agent acts at in a subject where one narrows the access: its own (policy@1's `agents`), or — trust on —
// the one its record there earns under that (or under the level for every agent). None: the access alone decides —
// as at `open`, which narrows nothing (a narrowed access has no development session of its own to grant it).
struct Narrowing {
    meng::agent::control::Level level;
    std::string said;  // for the decision's basis
};
std::optional<Narrowing> level_here(const meng::agent::control::Levels* levels, const Changes* changes, const Approvals* approvals, const openas::Actor& actor,
                                    std::string_view subject, const Role* role = nullptr) {
    namespace control = meng::agent::control;
    // A role's level caps whatever else says (a role of `open` caps nothing).
    if (role && role->level != control::Level::open) {
        auto other = level_here(levels, changes, approvals, actor, subject);
        if (!other || role->level < other->level)
            return Narrowing{role->level, std::format("the role `{}`'s level {}", role->name, control::level_name(role->level))};
        return other;
    }
    if (!levels) return std::nullopt;
    const std::string actor_short = openas::short_form(actor);
    const auto own = levels->agents.find(actor_short);
    if (!levels->trust.on || actor.kind != openas::Kind::agent) {
        if (own == levels->agents.end() || own->second == control::Level::open) return std::nullopt;
        return Narrowing{own->second, std::format("the agent's own level {}", control::level_name(own->second))};
    }
    const control::Level ceiling = own != levels->agents.end() ? own->second : levels->level;
    const control::Record record = record_of(changes, approvals, actor_short, subject);
    const control::Level level = control::earned(levels->trust, ceiling, record);
    if (level == control::Level::open) return std::nullopt;
    return Narrowing{level, std::format("the level its record in `{}` earns, {} ({} kept, {} taken back, {} refused; at most {})", subject, control::level_name(level),
                                        record.kept, record.undone, record.refused, control::level_name(ceiling))};
}

// How a request came to run unasked, for its fact: the approval, who answered it and, an approver, by which.
std::string approved_text(const Approval& approval) {
    return std::format("approved ({}{}) by {}{}", approval.id, approval.scope == "once" ? "" : std::format(", {}", approval.scope), approval.by,
                       approval.through.empty() ? std::string() : std::format(" through {}", approval.through));
}

}  // namespace

std::optional<std::string> SubjectSession::place_of(std::string_view subject, std::string_view line) const {
    const auto found = std::ranges::find_if(subjects_, [&](const Subject* each) { return each->name() == subject; });
    auto parsed = parse_request(line);
    if (found == subjects_.end() || !parsed) return std::nullopt;
    return place_in(*found, *parsed);
}

std::string SubjectSession::ways_to_places(std::string_view subject) const {
    std::string out = "[";
    if (options_.access)
        for (const std::string& place : options_.access->effective(options_.session.get()).places()) {
            if (place != subject && !(place.starts_with(subject) && place.size() > subject.size() && place[subject.size()] == '/')) continue;
            const std::string_view address = place == subject ? std::string_view{} : std::string_view(place).substr(subject.size() + 1);
            out += std::format("{}{}", out.size() > 1 ? "," : "",
                               way_out(std::format("what is at `{}`, one of this session's places", place),
                                       std::format(R"({{"op":"tree","subject":{},"at":{}}})", json_text(subject), json_text(address))));
        }
    return out + std::format("{}{}]", out.size() > 1 ? "," : "", way_out(std::format("what `{}` is", subject), describing_subject(subject)));
}

void SubjectSession::request(std::string_view line, std::string_view seal, const Reply& reply) {
    seal_ = std::string(seal);
    request(line, reply);
    seal_.clear();
}

void SubjectSession::look(std::string_view line, const Reply& reply) {
    struct Looking {
        bool& now;
        bool  was;
        ~Looking() { now = was; }
    } const looking{looking_, std::exchange(looking_, true)};
    request(line, reply);
}

void SubjectSession::request(std::string_view line, const Reply& reply) {
    mlibs::apart::bring_data();  // the catalogs' prose, where a page carries it apart
    if (!last_) last_ = std::make_shared<std::string>();
    // What this answers is what the next request may take a value from.
    const Reply kept = [reply, last = last_](std::string_view record) {
        if (record.starts_with("{\"kind\":\"data\"")) *last = std::string(record);
        if (!reply) return;
        // What follows a result names what this answer said: given with its values, for one who asks a request at a time.
        if (record.starts_with("{\"kind\":\"result\"") && record.contains("\"$last\"")) {
            const auto result = mlibs::json::Document::parse(record, "record"), data = mlibs::json::Document::parse(*last, "record");
            std::string missing;
            const std::string whole = result && data ? with_last(result->root(), data->root()["data"], missing) : std::string();
            if (!whole.empty() && missing.empty()) return reply(whole);
        }
        reply(record);
    };
    // A value from the answer before: put in before anything is decided.
    if (line.contains("\"$last\"")) {
        auto asked = mlibs::json::Document::parse(line, "request");
        auto before = mlibs::json::Document::parse(*last_, "record");
        if (asked && asked->root().is_object()) {
            std::string missing;
            const std::string resolved = with_last(asked->root(), before ? before->root()["data"] : mlibs::json::Node{}, missing);
            if (!missing.empty()) {
                Answer answer(kept, asked->root()["re"] ? asked->root()["re"].dump() : std::string());
                answer.fail(openas::error_code::invalid_argument,
                            before ? std::format("`$last` names `{}`, and the answer before this request has nothing there", missing)
                                   : std::format("`$last` names `{}`, and no request before this one answered data", missing),
                            openas::exit_code::failed, ways({way_out("who is here, and the session's own requests", who_is_here)}));
                return;
            }
            return dispatch(resolved, kept);
        }
    }
    dispatch(line, kept);
}

void SubjectSession::dispatch(std::string_view line, const Reply& reply) {
    auto parsed = parse_request(line);
    if (!parsed) {
        Answer answer(reply, {});
        answer.fail(openas::error_code::invalid_argument, parsed.error(), openas::exit_code::failed,
                    ways({way_out("a request as it is written; begin with who is here", who_is_here)}));
        return;
    }
    // A person's yes is theirs to say: what another sends for them carries none.
    if (!options_.acting.by.empty()) parsed->answer.clear();
    const Request& request = *parsed;
    Answer answer(reply, request.re);
    // Who asks: the request's `actor`, else the session's own (D-419). The session is that one's while this is answered;
    // what answers later has a copy of it.
    struct Asking {
        SessionOptions&             options;
        std::shared_ptr<const Asker>& through;
        openas::Actor               actor;
        std::shared_ptr<const Role> role;
        std::shared_ptr<const Asker> was;
        ~Asking() { options.actor = std::move(actor), options.role = std::move(role), through = std::move(was); }
    } const own{options_, through_, options_.actor, options_.role, through_};
    if (const std::string named = request["actor"].text().value_or(""); !named.empty()) {
        const auto asker = openas::parse(named);
        if (!asker)
            return answer.fail(openas::error_code::invalid_argument, std::format("`actor` is who asks, as `kind:name`: `{}` is not one", named), openas::exit_code::failed,
                               ways({way_out("the request as this connection's own, without `actor`", R"({"op":"subjects"})")}));
        if (openas::short_form(*asker) != openas::short_form(options_.actor)) {
            const openas::Actor& connection = through_ ? through_->actor : options_.actor;
            const bool person = asker->kind == openas::Kind::person && connection.kind != openas::Kind::person;
            if (options_.proven || person)
                return answer.fail(openas::error_code::refused,
                                   person ? std::format("a person asks over their own connection, not by being named: `{}` cannot ask as `{}`", openas::short_form(connection), openas::short_form(*asker))
                                          : std::format("this connection is proven to be `{}` and asks as itself", openas::short_form(connection)),
                                   openas::exit_code::failed, ways({way_out("the request as this connection's own, without `actor`", R"({"op":"subjects"})")}));
            if (!through_) through_ = std::make_shared<const Asker>(Asker{options_.actor, options_.role});
            options_.actor = *asker;
            if (options_.role_of) options_.role = options_.role_of(*asker);
        }
    }
    // Why it is asked, in the caller's words (openas §6.7): one line each, bounded; recorded with the request as content,
    // never trusted, never run.
    if (const auto reasons = openas::read_reasons(request["intent"].text().value_or(""), request["because"].text().value_or("")); !reasons)
        return answer.fail(openas::error_code::invalid_argument, std::format("{} (openas §6.7)", reasons.error()), openas::exit_code::failed,
                           ways({way_out("the request again, its reasons one line each", R"({"op":"subjects"})")}));
    // The act it is (meng.agent:acts), told before it runs and ended with its answer, now or later.
    struct Under {
        std::shared_ptr<Doing>& doing;
        std::shared_ptr<Doing>  before;
        ~Under() { doing = std::move(before); }
    } const under{doing_, doing_};
    // What a review did since this participant was last told one goes with its result.
    if (!inner_ && options_.actor.kind != openas::Kind::person)
        answer.also([book = options_.annotations, changes = options_.changes, who = openas::format(options_.actor)] {
            const auto news = book->news(who, *changes);
            return news ? "\"review\":" + *news : std::string();
        });
    if (!inner_) {
        doing_ = act_of(request, line);
        if (doing_) answer.closed([doing = doing_](std::string_view code, std::string_view text) { doing->end(code, text); });
    }
    // While a trace is taken, each request a span named by its operation: where a session's time goes.
    const mlibs::trace::Span span(mlibs::trace::enabled() ? mlibs::trace::intern(request.op) : "request", "agent.request");

    // Sent for another: the session's own requests that only tell or show (where one points, what one selects, a
    // placement, each of whose writes is decided as its own), a note where the one asking may change something, and the
    // subjects' operations. Never what decides or takes back for them (`approve`, `begin`, `claim`, `undo`, …).
    constexpr std::array<std::string_view, 16> asked_for{"subjects", "help", "describe", "find", "log", "role", "chain", "changes", "approvals", "annotations", "reviews", "presence",
                                                         "acts", "point", "select", "place"};
    const bool noted = (request.op == "annotate" || request.op == "resolve") && options_.acting.most >= openas::Effect::reversible;
    if (!options_.acting.by.empty() && session_request(request.op) && !design_request(request.op) && !noted && !std::ranges::contains(asked_for, request.op))
        return answer.fail(openas::error_code::refused,
                           std::format("`{}` is `{}`'s own to ask: `{}` does not ask it for them", request.op, openas::short_form(options_.actor), options_.acting.by),
                           openas::exit_code::failed, ways({way_out("what may be asked: the subjects and their operations", who_is_here)}));

    // Asked what it would do, it does nothing: `undo` and `redo` say what they would take back; what has no such answer
    // is refused rather than done.
    if (request["dry_run"].boolean().value_or(false) && session_request(request.op) && !design_request(request.op) && request.op != "undo" && request.op != "redo" &&
        !std::ranges::contains(asked_for, request.op))
        return no_dry_run(request.op, answer);

    // `help`: what an agent that knows nothing asks first — answered as `subjects` is.
    if (request.op == "subjects" || request.op == "help") {
        std::string out = "{\"subjects\":[";
        for (std::size_t index = 0; index < subjects_.size(); ++index) out += (index ? "," : "") + described(*subjects_[index]);
        // What the program carries and reaches elsewhere: each with the command that reaches it.
        const std::vector<Subject*> all = reachable();
        if (all.size() > subjects_.size()) {
            out += "],\"carried\":[";
            for (std::size_t index = subjects_.size(); index < all.size(); ++index)
                out += (index > subjects_.size() ? "," : "") + with_member(described(*all[index]), "through", through(*all[index], "<operation>"));
        }
        // The session's own requests, so that nothing but this answer is needed to go on.
        out += std::format("],\"session\":[{},{},{},{},{}{}]}}",
                           way_out("what a subject is, the tasks to begin with and its operations", describing_subject(subjects_.empty() ? std::string_view("…") : subjects_.front()->name())),
                           way_out("one operation whole (this one, or any by its name): its parameters and examples",
                                   describing(subjects_.empty() || subjects_.front()->operations().empty() ? std::string_view("…") : subjects_.front()->operations().front().operation.name)),
                           way_out("what answers an intent, in words, across the subjects", R"({"op":"find","q":"what you want to do"})"),
                           way_out("what was asked here, as facts: every change, and every request that failed and why", R"({"op":"log"})"),
                           way_out("where each participant is: what they point at, where they type and what they have selected", R"({"op":"presence"})"),
                           options_.annotations->reviews().empty() ? std::string()
                                                                   : "," + way_out("the reviews: what was marked, and who has each mark", R"({"op":"reviews","open":true})"));
        answer.data(out);
        answer.result();
        return;
    }
    // `log`: what was asked here, as facts.
    if (request.op == "log") {
        const auto subject = request["subject"].text();
        // Whose: `of` (an actor as openas writes one) keeps that actor's alone.
        const std::string whose = request["of"].text().value_or("");
        const std::vector<Fact> facts = options_.facts->read({.since = static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["since"].integer().value_or(0))),
                                                              .subject = subject ? std::string_view(*subject) : std::string_view{},
                                                              .failed = request["failed"].boolean().value_or(false),
                                                              .limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(50), 1, 256)),
                                                              .actor = whose});
        const std::string self = openas::short_form(options_.actor);
        // Others' records within this session's places alone, where places bound it (a remote session's: what it
        // reads leaves the machine); a fact whose place cannot be told is withheld.
        const auto policy = options_.access ? std::optional(options_.access->effective(options_.session.get())) : std::nullopt;
        const bool bounded = policy && policy->bounded();
        std::string out = "{\"facts\":[";
        std::size_t others = 0, withheld = 0;
        bool comma = false;
        for (const Fact& fact : facts) {
            const bool own = openas::short_form(fact.actor) == self;
            if (!own && bounded && !policy->reaches(place_of(fact.subject, fact.request))) {
                ++withheld;
                continue;
            }
            if (!own) ++others;
            out += (comma ? "," : "") + json_of(fact);
            comma = true;
        }
        answer.data(out + std::format("],\"last\":{}{}}}", options_.facts->last(), bounded ? std::format(",\"withheld\":{}", withheld) : std::string()));
        answer.result();
        // Reading another's record is itself on record (D-148, D-346): who read how many of whose.
        if (others > 0)
            options_.facts->record({.id = 0, .subject = subject.value_or(""), .operation = "log", .effect = openas::Effect::read, .actor = options_.actor, .through = on_behalf(),
                                    .outcome = "done",
                                    .text = std::format("read {} facts of others{}", others, whose.empty() ? std::string() : std::format(" ({})", whose)),
                                    .request = std::string(line), .at = {}, .basis = {}, .seal = seal_});
        return;
    }
    // `chain`: the book of facts as a hash chain — its head (signed where the host signs it), its links from a place,
    // or whether the book is as its chain says. Hashes alone: no fact's content leaves with them.
    if (request.op == "role") {
        // Its own, else the one of the connection it is asked over, which bounds it.
        const std::shared_ptr<const Role> role = options_.role ? options_.role : through_ ? through_->role : nullptr;
        answer.data(std::format(R"({{"role":{}}})", role ? json_of(*role) : std::string("null")));
        return answer.result();
    }
    if (request.op == "chain") {
        const mlibs::hash::Head head = options_.facts->head();
        const std::string head_json = std::format(R"({{"count":{},"hash":{}}})", head.count, json_text(mlibs::hash::hex(head.hash)));
        const std::string signed_head = options_.sign_head ? std::format(R"(,"signed":{})", options_.sign_head(head)) : std::string();
        if (request["verify"].boolean().value_or(false)) {
            const auto verified = options_.facts->verify();
            if (!verified) {
                answer.data(std::format(R"({{"verified":false,"fault":{},"index":{},"text":{},"head":{}}})", json_text(mlibs::hash::fault_name(verified.error().fault)),
                                        verified.error().index, json_text(verified.error().text()), head_json));
                return answer.result(openas::exit_code::failed);
            }
            answer.data(std::format(R"({{"verified":true,"head":{},"unlinked":{}{}}})", head_json, verified->unlinked, signed_head));
            return answer.result();
        }
        std::string out = std::format(R"({{"head":{}{})", head_json, signed_head);
        if (const auto from = request["from"].integer()) {
            if (*from < 0) return answer.fail(openas::error_code::invalid_argument, "`from` is a link's place: 0 or more");
            out += ",\"links\":[";
            const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(1024), 1, 4096));
            bool comma = false;
            for (const mlibs::hash::Link& link : options_.facts->links(static_cast<std::uint64_t>(*from), limit)) {
                out += std::format(R"({}{{"index":{},"entry":{},"previous":{},"hash":{}}})", comma ? "," : "", link.index, json_text(mlibs::hash::hex(link.entry)),
                                   json_text(mlibs::hash::hex(link.previous)), json_text(mlibs::hash::hex(link.hash)));
                comma = true;
            }
            out += "]";
        }
        answer.data(out + "}");
        return answer.result();
    }
    // `changes`, `undo`: the book of changes, by address; a participant's own last change taken back.
    if (request.op == "changes") return changes_request(request, answer);
    if (request.op == "claim" || request.op == "release") return claim_request(request, answer, request.op == "release");
    if (request.op == "sit" || request.op == "leave" || request.op == "seats") return seat_request(request, answer);
    if (request.op == "begin" || request.op == "commit" || request.op == "discard") return transaction_request(request, answer);
    if (request.op == "approvals" || request.op == "approve") return approvals_request(request, answer);
    if (request.op == "review") {
        if (options_.actor.kind != openas::Kind::person)
            return answer.fail(openas::error_code::refused, "a person reviews what agents changed; an agent reads `changes`", openas::exit_code::failed);
        const auto batch = request["batch"].integer();
        const std::size_t marked = options_.changes->review(batch ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(*batch)) : std::nullopt,
                                                            request["subject"].text().value_or(""), request["at"].text().value_or(""));
        answer.data(std::format(R"({{"reviewed":{}}})", marked));
        return answer.result();
    }
    if (request.op == "annotate" || request.op == "annotations" || request.op == "resolve") return annotations_request(request, answer);
    if (request.op == "reviews" || request.op.starts_with("review.")) return review_request(request, answer);
    if (request.op == "presence" || request.op == "point" || request.op == "select") return presence_request(request, line, answer);
    if (request.op == "acts") return acts_request(request, line, answer);
    if (request.op == "undo") return after_writes(request, answer, &SubjectSession::undo_request);
    if (request.op == "redo") return after_writes(request, answer, &SubjectSession::redo_request);
    if (request.op == "place") return place_request(request, answer);
    // `find`: what answers an intent, across the subjects.
    if (request.op == "find") {
        const auto query = request["q"].text();
        if (!query || query->empty())
            return answer.fail(openas::error_code::invalid_argument, "`find` says what is wanted, in words: `q`", openas::exit_code::failed,
                               ways({way_out("an intent in a few words", R"({"op":"find","q":"what can I read here"})"), way_out("who is here", who_is_here)}));
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(5), 1, 20));
        std::string out = "{\"found\":[";
        bool first = true;
        std::vector<Subject*> all = reachable();
        all.push_back(&review_subject());
        for (const Found& found : find(all, *query, limit)) {
            std::string sent = "[";
            for (std::size_t index = 0; index < found.requests.size(); ++index) sent += std::format("{}{}", index ? "," : "", found.requests[index]);
            // A carried subject's: the command that reaches it.
            const auto owner = std::ranges::find(all, found.subject, [](const Subject* each) { return each->name(); });
            const std::string reached = owner == all.end() ? std::string() : through(**owner, found.kind == "operation" ? std::string_view(found.name) : std::string_view("<operation>"));
            out += std::format("{}{{\"kind\":{},\"subject\":{},\"name\":{},\"summary\":{},\"requests\":{}]{}}}", first ? "" : ",", json_text(found.kind), json_text(found.subject),
                               json_text(found.name), json_text(found.text), sent, reached.empty() ? std::string() : std::format(",\"through\":{}", json_text(reached)));
            first = false;
        }
        out += "]";
        // Nothing found is answered with where to look: each subject, described.
        if (first) {
            out += ",\"next\":[";
            for (std::size_t index = 0; index < subjects_.size(); ++index)
                out += std::format("{}{}", index ? "," : "", way_out(std::format("what `{}` can do, and the tasks to begin with", subjects_[index]->name()), describing_subject(subjects_[index]->name())));
            out += "]";
        }
        answer.data(out + "}");
        answer.result();
        return;
    }
    // `describe`: what one of ours can do, in tiers — a subject briefly, one task or one operation whole, the whole listing.
    if (request.op == "describe") {
        const auto operation = request["operation"].text();
        const auto named = request["subject"].text();
        Subject* candidate = nullptr;
        std::vector<Subject*> all = reachable();
        all.push_back(&review_subject());
        if (const auto wanted = request["task"].text()) {
            std::string names;
            for (Subject* each : all) {
                if (named && each->name() != *named) continue;
                for (const meng::agent::control::Task& task : each->guide().tasks) {
                    if (task.name == *wanted) {
                        answer.data(with_member(with_member(task_json(task, true), "subject", each->name()), "through", through(*each, "<operation>")));
                        return answer.result();
                    }
                    names += std::format("{}{}", names.empty() ? "" : ", ", task.name);
                }
            }
            return answer.fail(openas::error_code::not_found, std::format("no task here is named `{}` (those there are: {})", *wanted, names), openas::exit_code::failed,
                               ways({way_out("who is here, each with its tasks", who_is_here), way_out("what answers an intent, in words", R"({"op":"find","q":"what you want to do"})")}));
        }
        // An operation is found by its whole name in whichever subject lists it (as one is run); a subject by its name.
        for (Subject* each : all) {
            if (named) {
                if (each->name() == *named) candidate = each;
            } else if (operation) {
                if (std::ranges::any_of(each->operations(), [&](const auto& listed) { return listed.operation.name == *operation; })) candidate = each;
            } else if (subjects_.size() == 1) {
                candidate = each;
            }
            if (candidate) break;
        }
        // An operation no subject lists: the one whose name it begins with says so, with the nearest names.
        if (!candidate && operation && !named)
            for (Subject* each : all)
                if (operation->starts_with(std::string(each->name()) + ".")) candidate = each;
        if (!candidate) {
            const std::string here = ways({way_out("who is here", who_is_here)});
            if (named) return answer.fail(openas::error_code::not_found, std::format("no subject here is named `{}` (ask `subjects`)", *named), openas::exit_code::failed, here);
            // A request of the session's own (`undo`, `changes`, …): asked as it is, no subject's operation.
            if (operation && session_request(*operation))
                return answer.fail(openas::error_code::not_found, std::format("`{}` is a request of the session itself, no subject's operation: it is asked as it is", *operation),
                                   openas::exit_code::failed, ways({way_out("ask it", std::format("{{\"op\":{}}}", json_text(*operation))), way_out("who is here, and what the session answers", who_is_here)}));
            if (operation)
                return answer.fail(openas::error_code::not_found, std::format("no subject here has an operation `{}` (ask `subjects`)", *operation),
                                   openas::exit_code::failed, nearest(all, *operation));
            return answer.fail(openas::error_code::invalid_argument, "`describe` says which: a `subject`, a `task`, or an `operation` by its whole name", openas::exit_code::failed, here);
        }
        if (operation) {
            const auto entries = candidate->operations();
            const auto entry = std::ranges::find_if(entries, [&](const auto& listed) { return listed.operation.name == *operation; });
            if (entry == entries.end())
                return answer.fail(openas::error_code::not_found, std::format("`{}` has no operation `{}`", candidate->name(), *operation), openas::exit_code::failed,
                                   nearest(all, *operation));
            answer.data(with_member(whole(*entry), "through", through(*candidate, *operation)));
        } else if (const std::string_view listing = request["detail"].text() == "full" ? mlibs::apart::present(candidate->listing()) : std::string_view{};
                   !listing.empty()) {
            // A subject's listing is data a page may carry apart until it is first asked for (mlibs.apart): present first.
            answer.data(listing);
        } else {
            const std::string reached = through(*candidate, "<operation>");
            answer.data(reached.empty() ? brief(*candidate) : with_member(brief(*candidate), "through", reached));
        }
        answer.result();
        return;
    }
    // A designed subject's facets (meng.agent.design@1): read only, each decided as a reading.
    if (design_request(request.op)) {
        const auto named = request["subject"].text();
        Subject* designed = nullptr;
        std::string names;
        std::size_t count = 0;
        for (Subject* each : subjects_) {
            if (!each->design()) continue;
            ++count;
            names += std::format("{}{}", names.empty() ? "" : ", ", each->name());
            if (named ? each->name() == *named : count == 1) designed = each;
        }
        if (!named && count > 1) designed = nullptr;
        if (looking_ && doing_) doing_->none = true;
        answer.ended([looking = looking_, facts = options_.facts, fact = Fact{.id = 0, .subject = designed ? std::string(designed->name()) : std::string(), .operation = request.op,
                                                          .effect = openas::Effect::read, .actor = options_.actor, .through = on_behalf(), .outcome = {}, .text = {}, .request = std::string(line), .at = {}, .basis = {}, .seal = seal_}](
                         std::string_view code, std::string_view text) mutable {
            if (code.empty() || looking) return;  // a reading is on record when it failed
            fact.outcome = std::string(code);
            fact.text = std::string(text);
            facts->record(std::move(fact));
        });
        if (!designed) {
            std::string next = "[";
            for (Subject* each : subjects_)
                if (each->design())
                    next += std::format("{}{}", next.size() > 1 ? "," : "",
                                        way_out(std::format("`{}` of `{}`", request.op, each->name()), std::format("{{\"op\":{},\"subject\":{}}}", json_text(request.op), json_text(each->name()))));
            next += std::format("{}{}]", next.size() > 1 ? "," : "", way_out("who is here, and which subjects are designed", who_is_here));
            return answer.fail(named ? openas::error_code::not_found : openas::error_code::invalid_argument,
                               count == 0  ? std::format("no subject here is designed: `{}` is a facet of meng.agent.design@1", request.op)
                               : named     ? std::format("no designed subject here is named `{}` (those designed: {})", *named, names)
                                           : std::format("`{}` names its subject: several here are designed ({})", request.op, names),
                               openas::exit_code::failed, next);
        }
        if (options_.access) {
            const std::optional<std::string> place = place_in(designed, request);
            Rules read = rules();
            read.levels = nullptr;  // a level never narrows a reading
            const Verdict let = verdict(read, askers(), designed->name(), request.op, openas::Effect::read, false, place);
            if (let.decided.decision != openas::Decision::run)
                return answer.fail(openas::error_code::refused, std::format("reading `{}`'s design (`{}`) is not allowed here: {}", designed->name(), request.op, let.decided.basis),
                                   openas::exit_code::failed, ways_to_places(designed->name()));
            options_.access->spend(request.op, let.decided, options_.session.get());
            if (let.also) options_.access->spend({.decision = openas::Decision::run, .basis = {}, .grant = let.also});
        }
        pointed_by(*designed, request);
        answer_design(designed->name(), *designed->design(), request, answer);
        return;
    }
    // A transaction a person took over: dropped (nothing of it left), and this request answered with why.
    if (mine() && !open_->taken_by.empty()) {
        const auto pending = std::exchange(open_, nullptr);
        return roll_back(*pending, [answer = answer.later(), by = pending->taken_by, since = pending->since](std::size_t taken) mutable {
            answer.fail(openas::error_code::refused,
                        std::format("your transaction was taken over by {}: its {} change(s) were taken back and nothing of it is left; begin again", by, taken),
                        openas::exit_code::failed, ways({way_out("what changed since", std::format(R"({{"op":"changes","since":{}}})", since))}));
        });
    }
    // An operation, by its whole name in a subject's catalog.
    Subject* subject = nullptr;
    const meng::agent::control::CatalogEntry* found = nullptr;
    const auto look = [&] {
        for (Subject* candidate : subjects_) {
            for (const meng::agent::control::CatalogEntry& entry : candidate->operations())
                if (entry.operation.name == request.op) {
                    subject = candidate;
                    found = &entry;
                }
            if (found) break;
        }
    };
    look();
    // None has it: what the host brings for it (a plugin activated by the operations it declares), searched again.
    if (!found && options_.wake) {
        for (Subject* brought : options_.wake(request.op))
            if (brought && !std::ranges::contains(subjects_, brought)) subjects_.push_back(brought);
        look();
    }
    if (found) aim_operation(*subject, found->operation.effect == openas::Effect::read, request);
    // What is asked of a subject goes on record (norm 11): a failure with why, under the number its result carries.
    // The basis of the decision, when one was made: kept with what it decided.
    std::string basis;
    const auto fail = [&](openas::Effect effect, std::string_view code, const std::string& text, int exit_code, const std::string& next) {
        if (looking_ && effect == openas::Effect::read) {
            if (doing_) doing_->none = true;
            return answer.fail(code, text, exit_code, next);
        }
        const std::uint64_t number = options_.facts->reserve();
        answer.fact(number);
        if (doing_ && doing_->act.fact == 0) doing_->act.fact = number;
        answer.fail(code, text, exit_code, next);
        options_.facts->record({.id = number, .subject = subject ? std::string(subject->name()) : std::string(), .operation = request.op, .effect = effect, .actor = options_.actor,
                                .through = on_behalf(), .outcome = std::string(code), .text = text, .request = std::string(line), .at = {}, .basis = basis, .seal = seal_});
    };
    if (!found) {
        // A carried subject's: run nothing; answer the command that reaches it, and the operation described.
        for (const Subject* carried : reachable())
            for (const meng::agent::control::CatalogEntry& entry : carried->operations())
                if (entry.operation.name == request.op) {
                    const std::string command = through(*carried, request.op);
                    const std::string text = std::format("`{}` is `{}`'s, which this program reaches through a command, not in this session: `{}`", request.op, carried->name(), command);
                    const std::uint64_t number = options_.facts->reserve();
                    answer.fact(number);
                    answer.error(openas::error_code::not_found, text, ways({way_out(std::format("what `{}` takes and answers", request.op), describing(request.op))}), command);
                    answer.result(openas::exit_code::failed);
                    options_.facts->record({.id = number, .subject = std::string(carried->name()), .operation = request.op, .effect = entry.operation.effect, .actor = options_.actor,
                                            .through = on_behalf(), .outcome = std::string(openas::error_code::not_found), .text = text, .request = std::string(line), .at = {}, .basis = {}, .seal = seal_});
                    return;
                }
        fail(openas::Effect::read, openas::error_code::not_found, std::format("no subject here has an operation `{}` (ask `subjects`, then `describe` one)", request.op),
             openas::exit_code::failed, nearest(reachable(), request.op));
        return;
    }
    // A role works with its subjects alone — the asker's, and that of the connection it is asked over.
    const std::vector<Asker> asking = askers();
    for (const Asker& one : asking) {
        if (!one.role || one.role->works_with(subject->name())) continue;
        std::string listed;
        for (const std::string& each : one.role->subjects) listed += (listed.empty() ? "" : ", ") + each;
        fail(found->operation.effect, openas::error_code::refused,
             std::format("`{}` is not the role `{}`'s to ask: it works with {}", subject->name(), one.role->name, listed), openas::exit_code::failed,
             ways({way_out("the role and its subjects", R"({"op":"role"})")}));
        return;
    }
    // Acting for someone never exceeds what the one acting declared, and what is a person's alone is asked by them.
    if (!options_.acting.by.empty() && ((!found->delegated && found->operation.effect > options_.acting.most) || found->operation.person)) {
        const std::string why = found->operation.person ? std::format("`{}` is a person's own to ask: `{}` does not ask it for them", request.op, options_.acting.by)
                                                        : std::format("`{}` is {}, and `{}`, which asks it, declares no more than {}", request.op, openas::name(found->operation.effect),
                                                                      options_.acting.by, openas::name(options_.acting.most));
        fail(found->operation.effect, openas::error_code::refused, why, openas::exit_code::failed, ways({way_out(std::format("what `{}` takes and answers", request.op), describing(request.op))}));
        return;
    }
    // What holds a terminal is a person's command line's to run.
    if (found->terminal && !options_.command_line) {
        fail(found->operation.effect, openas::error_code::refused,
             std::format("`{}` holds a terminal or a window while it runs: a person runs it from the command line", request.op), openas::exit_code::failed,
             ways({way_out(std::format("what `{}` takes", request.op), describing(request.op))}));
        return;
    }
    // Authority first: nothing reaches a subject undecided — at the place it reaches, where its subject tells it.
    const std::optional<std::string> place = place_in(subject, request);
    Verdict let;  // what let it through: spent once it reaches the subject
    std::uint64_t approved = 0;  // … and the approval, where it was asked about first
    // Decided by the host's access, narrowed by levels and a role; a role with no host access is decided by its level.
    if (options_.access || std::ranges::any_of(asking, [](const Asker& one) { return one.role != nullptr; })) {
        // An operation whose effect is what it runs (an action of a node, a verb: `delegated`) declares the most
        // it can do; what it does this time is decided where it runs, by the same access. Here it is decided as
        // an operation that may be asked at all.
        const openas::Effect effect = found->delegated ? openas::Effect::read : found->operation.effect;
        let = verdict(rules(), asking, subject->name(), request.op, effect, found->operation.person, place);
        openas::Decision decision = let.decided.decision;
        basis = let.decided.basis;
        // Asked first: with a book of approvals, queued (the agent goes on) — or run, approved.
        if (decision == openas::Decision::ask && options_.approvals) {
            const std::uint64_t approval = approval_of(request);
            if (const auto admitted = options_.approvals->admits(approval ? std::optional(approval) : std::nullopt, openas::format(options_.actor), request.op, via())) {
                decision = openas::Decision::run;
                basis += std::format("; {}", approved_text(*admitted));
                approved = admitted->id;
            } else {
                const std::uint64_t id = options_.approvals->ask({.id = 0, .subject = std::string(subject->name()), .operation = request.op, .request = std::string(line),
                                                                  .actor = options_.actor, .effect = found->operation.effect, .basis = basis, .state = {}, .scope = {}, .by = {},
                                                                  .through = {}, .via = via(), .about = {}});
                answer.data(std::format(R"({{"pending":{}}})", id));
                fail(found->operation.effect, openas::error_code::needs_answer,
                     std::format("`{}` ({}) waits for its person's answer: approval {}. Go on with other work; send it again with \"approval\":{} once it is granted",
                                 request.op, openas::name(found->operation.effect), id, id),
                     openas::exit_code::needs_answer, ways({way_out("whether it is answered", std::format(R"({{"op":"approvals","approval":{}}})", id))}));
                return;
            }
        }
        if (decision == openas::Decision::refuse) {
            // What is declared is described whatever is allowed: an agent sees what else there is (a reading, a preview).
            fail(found->operation.effect, openas::error_code::refused, std::format("`{}` is not allowed here: {}", request.op, basis), openas::exit_code::failed,
                 options_.access && options_.access->effective(options_.session.get()).bounded()
                     ? ways_to_places(subject->name())
                     : ways({way_out(std::format("what else `{}` can do: a reading or a preview may be allowed", subject->name()), describing_subject(subject->name()))}));
            return;
        }
        if (decision == openas::Decision::ask && (request.answer != "yes" || options_.joined)) {
            if (options_.joined) {
                fail(found->operation.effect, openas::error_code::refused,
                     std::format("`{}` ({}) is asked of the workspace's owner first, and nothing here keeps what waits for their answer: a grant that allows it runs it", request.op,
                                 openas::name(found->operation.effect)),
                     openas::exit_code::failed, ways({way_out("who you are here and your grant", R"({"op":"authority.who"})")}));
                return;
            }
            fail(found->operation.effect, openas::error_code::needs_answer,
                 std::format("`{}` ({}) asks its person first: send it again with \"answer\":\"yes\" once they agree", request.op, openas::name(found->operation.effect)),
                 openas::exit_code::needs_answer, ways({way_out("the same request, once its person agrees", answered(request))}));
            return;
        }
    }
    // What it needs is in its catalog: a request without it is answered here, with what would be accepted.
    for (const meng::agent::control::Parameter& parameter : found->parameters)
        if (!parameter.optional && !request[parameter.name]) {
            fail(found->operation.effect, openas::error_code::invalid_argument,
                 std::format("`{}` needs `{}` ({}{}{})", request.op, parameter.name, parameter.type, parameter.doc.empty() ? "" : ": ", parameter.doc), openas::exit_code::failed,
                 ways_of(*found));
            return;
        }
    // A closed set takes its words only: one outside it is refused here, before the subject guesses at it, with
    // the set and the request again with the word it most likely means.
    for (const meng::agent::control::Parameter& parameter : found->parameters) {
        if (parameter.values.empty()) continue;
        const mlibs::json::Node given = request[parameter.name];
        if (!given) continue;
        const std::string word = given.text().value_or(given.dump());
        if (!word.empty() && std::format(" {} ", parameter.values).contains(std::format(" {} ", word))) continue;
        const std::string_view meant = word_meant(parameter.values, word);
        fail(found->operation.effect, openas::error_code::invalid_argument,
             std::format("`{}`: `{}` is `{}`, not one of its set ({})", request.op, parameter.name, word, parameter.values), openas::exit_code::failed,
             ways({way_out(std::format("the same request with `{}`", meant), with_word(request, parameter.name, meant)),
                   way_out(std::format("what `{}` takes and answers", found->operation.name), describing(found->operation.name))}));
        return;
    }
    // An operation that cannot say what it would do does not do it instead.
    if (found->operation.effect != openas::Effect::read && request["dry_run"].boolean().value_or(false) &&
        !std::ranges::contains(found->parameters, std::string_view("dry_run"), &meng::agent::control::Parameter::name))
        return no_dry_run(request.op, answer);
    // The review mark this write is made for (`mark`), where the operation has no parameter of that name.
    std::uint64_t mark = 0;
    if (found->operation.effect != openas::Effect::read && !std::ranges::contains(found->parameters, std::string_view("mark"), &meng::agent::control::Parameter::name)) {
        const auto named = mark_of(request);
        if (!named) {
            fail(found->operation.effect, named.error().code, named.error().text, openas::exit_code::failed, named.error().next);
            return;
        }
        mark = *named;
    }
    // A place another holds: an agent's write waits (refused, with when to try again); a person's takes it over.
    if (options_.claims && subject->design() && found->operation.effect != openas::Effect::read) {
        // Where it writes: one place from its parameters, or every place the subject tells of an operation that says so.
        std::vector<Design::Reached> reached;
        if (found->places) {
            if (auto told = subject->design()->places_of(request)) reached = std::move(*told);
        } else if (auto place = subject->design()->place_of(request)) {
            reached.push_back({.subject = {}, .place = std::move(*place)});
        }
        const std::string asker = who();
        // A review's mark holds its place until it is let go, whatever an edit's lease says.
        if (options_.actor.kind != openas::Kind::person) {
            std::vector<std::string> parts;
            for (const Design::Reached& one : reached)
                parts.push_back(std::format("{}/{}", one.subject.empty() ? std::string(subject->name()) : one.subject, one.place.address));
            if (const auto refused = held_for_review(*options_.claims, *options_.annotations, asker, parts)) {
                answer.data(refused->data);
                fail(found->operation.effect, openas::error_code::refused, refused->text, openas::exit_code::failed, refused->next);
                return;
            }
        }
        for (const Design::Reached& one : reached) {
            const Design::Place* const place = &one.place;
            const std::string part = std::format("{}/{}", one.subject.empty() ? std::string(subject->name()) : one.subject, place->address);
            for (const Claim& held : options_.claims->held(now())) {
                if (held.kind == ClaimKind::review || held.kind == ClaimKind::work || held.actor == asker || !(held.part == part || within(part, held.part) && held.subtree) ||
                    !(held.property.empty() || place->property.empty() || held.property == place->property) || !overlap(held.reach, place->reach))
                    continue;
                if (options_.actor.kind == openas::Kind::person) {
                    // A person is never held: the agent's claim is let go, and the agent finds it gone.
                    (void)options_.claims->release(held.part, held.property, held.actor, true);
                    continue;
                }
                const double after = std::max(0.0, held.until - now());
                answer.data(std::format(R"({{"held_by":{},"intent":{},"retry_after":{:.3f}}})", json_text(held.actor), json_text(held.intent), after));
                fail(found->operation.effect, openas::error_code::refused,
                     std::format("`{}`{} is held by {} ({}): try again after {:.2f} s", place->address, place->property.empty() ? "" : std::format(" `{}`", place->property), held.actor,
                                 held.intent.empty() ? "working on it" : held.intent, after),
                     openas::exit_code::failed, ways({way_out("who holds what here", R"({"op":"claim","list":true})")}));
                return;
            }
        }
    }
    // A failure the subject answers without a way out still carries the operation's.
    answer.otherwise(ways_of(*found));
    if (!found->next.empty()) {
        std::string follows = "[";
        for (const meng::agent::control::Way& way : found->next) follows += std::format("{}{}", follows.size() > 1 ? "," : "", way_out(way.why, way.request));
        answer.next(follows + "]");
    }
    // Who asks is the session's to say: its owner when it has one, never the line's own claim.
    Request decided = request;
    decided.actor = options_.session ? options_.session->attribute(options_.actor) : options_.actor;
    decided.through = on_behalf();
    decided.joined = options_.joined;
    decided.approved = approved;
    // What a delegated operation runs is decided where it runs, by this session's access too (the stricter wins).
    // An effect asked about first runs only as the operation itself would: answered yes, or approved (an approval
    // looked up once a request, so one granted once covers every effect it runs); else it is queued once, as the
    // operation would be, and the answer waits for its person.
    struct Asked {
        std::optional<bool> admitted;          // the request's approval, looked up once
        std::optional<std::uint64_t> queued;  // the approval it waits for, asked once
    };
    if (found->delegated && (options_.access || !options_.acting.by.empty()))
        decided.may_run = [under = rules(), asking, actor = options_.actor, through = via(), served = std::string(subject->name()), text = std::string(line),
                           again = answered(request), approval = approval_of(request), agreed = request.answer == "yes" && !options_.joined, asked = std::make_shared<Asked>(),
                           acting = options_.acting, op = request.op, place](openas::Effect effect, std::string_view what, Answer& answer) -> bool {
            if (!acting.by.empty() && effect > acting.most) {
                answer.fail(openas::error_code::refused, std::format("{} is {}, and `{}`, which asks it, declares no more than {}", what, openas::name(effect), acting.by, openas::name(acting.most)));
                return false;
            }
            const auto decided = verdict(under, asking, served, op, effect, false, place).decided;
            const std::shared_ptr<Approvals>& approvals = under.approvals;
            if (decided.decision == openas::Decision::refuse) {
                answer.fail(openas::error_code::refused, std::format("{} ({}) is not allowed in this session: {}", what, openas::name(effect), decided.basis),
                            openas::exit_code::failed, ways({way_out(std::format("what else `{}` can do: a reading or a preview may be allowed", served), describing_subject(served))}));
                return false;
            }
            if (decided.decision == openas::Decision::run) return true;
            // As the operation's own: "answer":"yes" stands only where there is no book of approvals to queue in.
            if (!approvals) {
                if (agreed) return true;
                answer.fail(openas::error_code::needs_answer,
                            std::format("{} ({}) asks its person first ({}): send it again with \"answer\":\"yes\" once they agree", what, openas::name(effect), decided.basis),
                            openas::exit_code::needs_answer, ways({way_out("the same request, once its person agrees", again)}));
                return false;
            }
            if (!asked->admitted)
                asked->admitted = approvals->admits(approval ? std::optional(approval) : std::nullopt, openas::format(actor), op, through).has_value();
            if (*asked->admitted) return true;
            if (!asked->queued)
                asked->queued = approvals->ask({.id = 0, .subject = served, .operation = op, .request = text, .actor = actor, .effect = effect,
                                                .basis = decided.basis, .state = {}, .scope = {}, .by = {}, .through = {}, .via = through, .about = {}});
            answer.data(std::format(R"({{"pending":{}}})", *asked->queued));
            answer.fail(openas::error_code::needs_answer,
                        std::format("{} ({}) waits for its person's answer: approval {}. Go on with other work; send it again with \"approval\":{} once it is granted",
                                    what, openas::name(effect), *asked->queued, *asked->queued),
                        openas::exit_code::needs_answer, ways({way_out("whether it is answered", std::format(R"({{"op":"approvals","approval":{}}})", *asked->queued))}));
            return false;
        };
    // A change is on record under the number its result carries; a reading only when it failed.
    // … recorded when the answer ends, which a subject may do at a later safe point (an action shown a frame on).
    const bool changes = found->operation.effect != openas::Effect::read;
    const std::uint64_t number = changes ? options_.facts->reserve() : 0;
    answer.fact(number);
    if (doing_ && doing_->act.fact == 0) doing_->act.fact = number;
    // A write whose answer comes later is under way until then: what acts on this participant's writes waits for it.
    struct Way {
        bool ended = false, under = false;
    };
    const auto way = std::make_shared<Way>();
    // Requests of the operation's own (a plugin's): asked for its asker, and what they change is collected here.
    const auto sent = std::make_shared<std::shared_ptr<Pending>>();
    decided.delegate = [this, sent, approval = approval_of(request)](const Acting& as) -> std::shared_ptr<Session> {
        if (!*sent) *sent = std::make_shared<Pending>(Pending{.actor = openas::short_form(options_.actor), .deltas = {}, .undos = {}, .since = options_.changes->last(), .taken_by = {}, .answered = {}, .closed = false});
        auto nested = std::make_shared<SubjectSession>(*this);
        Acting& acting = nested->options_.acting;
        acting.most = acting.by.empty() ? as.most : std::min(acting.most, as.most);
        acting.by = as.by;
        nested->options_.proven = true;
        nested->last_ = std::make_shared<std::string>();
        nested->open_ = *sent;
        nested->inner_ = true;
        nested->sending_ = {};
        nested->approved_ = approval;
        return nested;
    };
    answer.ended([way, sent, looking = looking_, subjects = reachable(), facts = options_.facts, changes, subject, book = options_.changes, annotations = options_.annotations, claims = options_.claims, clock = options_.clock, mark, noted = answer.noted(), sending = sending_, pending = mine(), doing = doing_,
                  fact = Fact{.id = number, .subject = std::string(subject->name()), .operation = decided.op, .effect = found->operation.effect, .actor = decided.actor,
                              .through = on_behalf(), .outcome = {},
                              .text = {}, .request = std::string(line), .at = {}, .basis = basis, .seal = seal_}](std::string_view code, std::string_view text) mutable {
        // What it changed, by address — its own, and what the requests it sent for its asker changed: held back in a
        // transaction under way, else published as one batch, taken back by one undo.
        const std::shared_ptr<Pending> parts = *sent;
        if (parts) parts->closed = true;
        const bool own = code.empty() && !noted->changes.empty(), theirs = parts && !parts->deltas.empty();
        if (own || theirs) {
            std::vector<Delta> batch;
            std::vector<std::string> back = own && !noted->undo.empty() ? requests_of(noted->undo) : std::vector<std::string>{};
            // What its requests changed is taken back by what they said: of its own way back, what is not theirs stays.
            if (theirs)
                std::erase_if(back, [&](const std::string& each) { return std::ranges::contains(parts->answered, answering(subjects, each)); });
            const bool nothing_of_its_own = theirs && back.empty() && noted->changes.size() == 1 && noted->changes.front().address.empty() && noted->changes.front().property.empty();
            if (own && !nothing_of_its_own)
                for (const auto& change : noted->changes) {
                    const std::string& in = change.subject.empty() ? fact.subject : change.subject;
                    batch.push_back({.cursor = 0, .subject = in, .address = change.address, .property = change.property, .kind = change.kind, .value = change.value,
                                     .undo = theirs ? (back.empty() ? std::string() : back.front()) : noted->undo, .actor = fact.actor, .fact = fact.id, .batch = 0, .undone = false});
                    if (fact.actor.kind == openas::Kind::person) book->take_over(in, change.address, change.property, openas::format(fact.actor));
                }
            if (pending && !pending->closed) {
                if (theirs) {
                    std::ranges::move(parts->deltas, std::back_inserter(pending->deltas));
                    std::ranges::move(parts->undos, std::back_inserter(pending->undos));
                    std::ranges::move(back, std::back_inserter(pending->undos));
                } else if (!noted->undo.empty()) {
                    pending->undos.push_back(noted->undo);
                }
                book->held(batch);
                std::ranges::move(batch, std::back_inserter(pending->deltas));
                if (mark != 0 && !std::ranges::contains(pending->marks, mark)) pending->marks.push_back(mark);
                if (!noted->undo.empty()) pending->answered.push_back(fact.subject);
                if (doing) doing->took(*subject, *noted, 0);
            } else {
                if (theirs) {
                    for (auto each = parts->undos.rbegin(); each != parts->undos.rend(); ++each) std::ranges::move(requests_of(*each), std::back_inserter(back));
                    std::string whole = back.size() == 1 ? back.front() : std::string();
                    if (back.size() > 1) {
                        for (const std::string& each : back) whole += (whole.empty() ? "[" : ",") + each;
                        whole += "]";
                    }
                    std::ranges::move(parts->deltas, std::back_inserter(batch));
                    for (Delta& delta : batch) delta.undo = whole;
                }
                if (annotations) annotations->follow(batch);
                for (Delta& delta : batch) delta.at = time_by(clock);
                const std::uint64_t published = book->publish(std::move(batch));
                if (annotations && mark != 0) annotations->made(mark, published);
                if (annotations && claims) annotations->hold(*claims);
                if (sending.takes_back) book->mark_reverting(published, *sending.takes_back);
                if (sending.again) book->mark_redone(published);
                if (doing) doing->took(*subject, *noted, published);
            }
        }
        if (!changes && (code.empty() || looking)) return;
        fact.outcome = code.empty() ? std::string("done") : std::string(code);
        fact.text = std::string(text);
        if (changes && code.empty()) fact.at = subject->recorded_at();  // where its own record has it: the two found from each other
        const std::string by = openas::short_form(fact.actor);
        facts->record(std::move(fact));
        way->ended = true;
        if (way->under) book->end(by);
    });
    // What lets it through is spent as it reaches the subject: its grant's runs and its layers' budgets.
    if (options_.access) {
        options_.access->spend(request.op, let.decided, options_.session.get());
        if (let.also) options_.access->spend({.decision = openas::Decision::run, .basis = {}, .grant = let.also});
    }
    if (request["changes"].boolean().value_or(false)) answer.tell_changes();
    pointed_by(*subject, request);
    if (doing_ && !inner_ && doing_->worth) doing_->begin();
    subject->operate(decided.op, decided, answer);
    if (!answer.finished() && !answer.deferred()) answer.result();
    if (changes && !way->ended) {
        way->under = true;
        options_.changes->begin(openas::short_form(decided.actor));
    }
}

double time_by(const std::function<double()>& clock) {
    if (clock) return clock();
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
double SubjectSession::now() const { return time_by(options_.clock); }

std::string SubjectSession::who() const { return openas::format(options_.session ? options_.session->attribute(options_.actor) : options_.actor); }

std::string SubjectSession::spoken_through() const {
    if (!through_ || openas::short_form(through_->actor) == openas::short_form(options_.actor)) return {};
    return openas::short_form(through_->actor);
}

std::string SubjectSession::via() const { return through_ && through_->actor.kind == openas::Kind::person ? std::string() : spoken_through(); }

std::string SubjectSession::on_behalf() const {
    return !options_.acting.by.empty() && options_.acting.by != openas::short_form(options_.actor) ? options_.acting.by : spoken_through();
}

std::uint64_t SubjectSession::approval_of(const Request& request) const {
    const auto given = request["approval"].integer();
    return given ? static_cast<std::uint64_t>(std::max<std::int64_t>(0, *given)) : approved_;
}

std::vector<SubjectSession::Asker> SubjectSession::askers() const {
    std::vector<Asker> out{{options_.actor, options_.role}};
    if (!spoken_through().empty()) out.push_back(*through_);
    return out;
}

SubjectSession::Rules SubjectSession::rules() const {
    return {.access = options_.access, .session = options_.session, .levels = options_.levels, .changes = options_.changes, .approvals = options_.approvals};
}

SubjectSession::Verdict SubjectSession::verdict(const Rules& rules, std::span<const Asker> askers, std::string_view subject, std::string_view operation, openas::Effect effect,
                                                bool person, const std::optional<std::string>& place) {
    namespace control = meng::agent::control;
    const auto rank = [](openas::Decision one) { return one == openas::Decision::refuse ? 2 : one == openas::Decision::ask ? 1 : 0; };
    Verdict out;
    for (std::size_t index = 0; index < askers.size(); ++index) {
        const Asker& one = askers[index];
        auto decided = rules.access ? rules.access->decide_with_basis(operation, effect, person, one.actor, rules.session.get(), operation, place)
                                    : control::Access::Decided{.decision = openas::Decision::run, .basis = "no host policy here", .grant = 0};
        // The agent's own level, where one is set — or the one its record earns, trust on — and its role's narrow
        // what the access allows (never widen it).
        if (const auto narrowing = level_here(rules.levels.get(), rules.changes.get(), rules.approvals.get(), one.actor, subject, one.role.get())) {
            const control::Access narrowed(control::policy_of(narrowing->level, rules.levels ? rules.levels->merges : std::vector<std::string>{std::string(control::default_merges)}));
            const auto second = narrowed.decide_with_basis(operation, effect, person, one.actor, nullptr, operation, place);
            if (rank(second.decision) > rank(decided.decision))
                decided = {.decision = second.decision, .basis = std::format("{}: {}", narrowing->said, second.basis), .grant = 0};
        }
        if (index == 0) {
            out.decided = std::move(decided);
        } else if (rank(decided.decision) > rank(out.decided.decision)) {
            out.decided = {.decision = decided.decision, .basis = std::format("asked over `{}`'s connection: {}", openas::short_form(one.actor), decided.basis), .grant = 0};
            out.also = 0;
        } else if (decided.decision == openas::Decision::run && out.decided.decision == openas::Decision::run && decided.grant != out.decided.grant) {
            out.also = decided.grant;
        }
    }
    return out;
}

bool session_request(std::string_view op) noexcept {
    constexpr std::array<std::string_view, 35> own{"subjects", "help", "describe", "find", "log", "role", "chain", "changes", "undo", "redo", "claim", "release", "sit", "leave", "seats",
                                                   "begin", "commit", "discard", "approvals", "approve", "review", "annotate", "annotations", "resolve", "place",
                                                   "presence", "point", "select", "acts",
                                                   "reviews", "review.begin", "review.submit", "review.leave", "review.take", "review.done"};
    return design_request(op) || std::ranges::contains(own, op);
}

std::string SubjectSession::address_of(Subject& subject, const Request& request) {
    // The place a design's facet or write reaches, else the `node` or `at` the request names (a word, not a position).
    std::string address;
    if (design_request(request.op)) address = request["at"].text().value_or(request["of"].text().value_or(""));
    else if (const auto place = subject.design() ? subject.design()->place_of(request) : std::nullopt) address = place->address;
    if (address.empty()) address = request["node"].text().value_or(request["at"].text().value_or(""));
    return address;
}

void SubjectSession::pointed_by(Subject& subject, const Request& request) {
    // A person points where their editor says they do (`point`): their tools read for them what they are not looking at.
    if (options_.actor.kind == openas::Kind::person) return;
    const std::string address = address_of(subject, request);
    if (address.empty()) return;
    Pointed where{.target = {std::string(subject.name()), address}, .place = {}, .time = {}, .doing = request.op};
    if (const auto moment = request["time"].number()) where.time = *moment;
    options_.presence->point(who(), std::move(where), now());
}

namespace {

std::string target_json(const Target& target) { return std::format(R"({{"subject":{},"at":{}}})", json_text(target.subject), json_text(target.at)); }

std::string targets_json(std::span<const Target> targets) {
    std::string out = "[";
    for (const Target& target : targets) out += std::format("{}{}", out.size() > 1 ? "," : "", target_json(target));
    return out + "]";
}

std::string pointed_json(const Pointed& pointed, double age) {
    std::string out = std::format(R"({{"subject":{},"at":{})", json_text(pointed.target.subject), json_text(pointed.target.at));
    if (pointed.place.count) {
        out += ",\"place\":[";
        for (std::size_t index = 0; index < pointed.place.count; ++index) out += std::format("{}{}", index ? "," : "", pointed.place.at[index]);
        out += "]";
    }
    if (pointed.time) out += std::format(",\"time\":{}", *pointed.time);
    if (!pointed.doing.empty()) out += std::format(",\"doing\":{}", json_text(pointed.doing));
    return out + std::format(",\"age\":{:.3f}}}", age);
}

}  // namespace

void SubjectSession::presence_request(const Request& request, std::string_view line, Answer& answer) {
    Presence& book = *options_.presence;
    const std::string self = openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    const std::string subject = request["subject"].text().value_or("");
    const auto needs_subject = [&](std::string_view op) {
        answer.fail(openas::error_code::invalid_argument, std::format("`{}` says which subject its address is in (`subject`)", op), openas::exit_code::failed,
                    ways({way_out("who is here", who_is_here)}));
    };
    if (request.op == "point") {
        // No `at`: they point at nothing.
        const std::string at = request["at"].text().value_or("");
        if (at.empty()) {
            book.point(self, std::nullopt, now());
            answer.data(R"({"pointer":null})");
            return answer.result();
        }
        if (subject.empty()) return needs_subject("point");
        Pointed where{.target = {subject, at}, .place = {}, .time = {}, .doing = request["doing"].text().value_or("")};
        if (const auto place = request["place"]) {
            bool numbers = place.is_array() && place.size() <= where.place.at.size();
            for (std::size_t index = 0; numbers && index < place.size(); ++index) {
                const auto value = place[index].number();
                numbers = value && std::isfinite(*value);
                if (numbers) where.place.at[where.place.count++] = *value;
            }
            if (!numbers)
                return answer.fail(openas::error_code::invalid_argument, "`point`: `place` is up to four numbers, in the address's own space", openas::exit_code::failed,
                                   ways({way_out("pointing at a place in a node", R"({"op":"point","subject":"<subject>","at":"<address>","place":[12,4]})")}));
        }
        if (const auto moment = request["time"].number()) where.time = *moment;
        book.point(self, where, now());
        answer.data(std::format(R"({{"pointer":{}}})", pointed_json(where, 0)));
        return answer.result();
    }
    if (request.op == "select") {
        // `at`: an address, or several; none: nothing selected.
        std::vector<Target> targets;
        const auto at = request["at"];
        if (at.is_array())
            for (const auto& one : at.items()) targets.push_back({subject, one.text().value_or("")});
        else if (const auto one = at.text(); one && !one->empty()) targets.push_back({subject, *one});
        if (!targets.empty() && subject.empty()) return needs_subject("select");
        if (std::ranges::any_of(targets, [](const Target& target) { return target.at.empty(); }))
            return answer.fail(openas::error_code::invalid_argument, "`select`: `at` is an address or a list of addresses", openas::exit_code::failed,
                               ways({way_out("selecting two of a subject's", R"({"op":"select","subject":"<subject>","at":["<address>","<address>"]})")}));
        book.select(self, targets, now());
        answer.data(std::format(R"({{"selection":{}}})", targets_json(targets)));
        return answer.result();
    }
    // `presence`: everyone's, or one participant's (`of`), or those in one subject.
    const std::string whose = request["of"].text().value_or("");
    const std::string asked = whose.empty() ? std::string() : participant_of(whose);
    // A person's place is theirs.
    const auto policy = options_.access ? std::optional(options_.access->effective(options_.session.get())) : std::nullopt;
    const bool bounded = policy && policy->bounded();
    const auto people = reads_people(request, line, subject, asked, std::format("where {} is, is theirs", asked), answer);
    if (!people) return;
    // Within this session's places alone, where places bound it.
    const auto seen = [&](const Target& target) { return !bounded || policy->reaches(std::format("{}/{}", target.subject, target.at)); };
    const auto wanted = [&](const Target& target) { return subject.empty() || target.subject == subject; };
    std::string out = "{\"participants\":[";
    std::size_t others = 0, withheld = 0;
    bool comma = false;
    for (const Participant& one : book.all()) {
        const bool own = one.actor == self;
        if (!asked.empty() && one.actor != asked) continue;
        if (!own && one.actor.starts_with("person") && !people(one.actor)) {
            ++withheld;
            continue;
        }
        std::string entry = std::format(R"({{"actor":{},"self":{})", json_text(one.actor), own);
        bool anything = false;
        if (one.pointer && wanted(one.pointer->target) && (own || seen(one.pointer->target)))
            entry += std::format(",\"pointer\":{}", pointed_json(*one.pointer, std::max(0.0, now() - one.pointed))), anything = true;
        if (one.focus && wanted(*one.focus) && (own || seen(*one.focus))) entry += std::format(",\"focus\":{}", target_json(*one.focus)), anything = true;
        std::vector<Target> selection;
        for (const Target& target : one.selection)
            if (wanted(target) && (own || seen(target))) selection.push_back(target);
        if (!selection.empty()) entry += std::format(",\"selection\":{}", targets_json(selection)), anything = true;
        if (!anything && !subject.empty()) continue;
        out += (comma ? "," : "") + entry + "}";
        comma = true;
        if (!own) ++others;
    }
    out += std::format("],\"revision\":{}", book.revision());
    if (withheld)
        out += std::format(",\"withheld\":{},\"next\":[{}]", withheld,
                           way_out("a person's place, once they agree", R"({"op":"presence","of":"person:<name>"})"));
    answer.data(out + "}");
    answer.result();
    // Reading another's is itself on record (D-148): who read how many of whose.
    if (others > 0)
        options_.facts->record({.id = 0, .subject = subject, .operation = "presence", .effect = openas::Effect::read, .actor = options_.actor, .through = on_behalf(), .outcome = "done",
                                .text = std::format("read where {} others are", others), .request = std::string(line), .at = {}, .basis = {}, .seal = seal_});
}

SubjectSession::ReadsPerson SubjectSession::reads_people(const Request& request, std::string_view line, std::string_view subject, std::string_view asked,
                                                         std::string_view theirs, Answer& answer) const {
    // The person here reads anyone's; one who joined reads as an agent does; an agent reads a person's in development, or once that person has agreed.
    const ReadsPerson anyone = [](std::string_view) { return true; };
    if (options_.actor.kind == openas::Kind::person && !options_.joined) return anyone;
    if (options_.access && options_.access->effective(options_.session.get()).development_grant) return anyone;
    const std::string self = openas::format(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    const std::uint64_t approval = approval_of(request);
    const auto id = approval ? std::optional(approval) : std::nullopt;
    if (!asked.starts_with("person")) {
        // Nobody named: those a yes of this session's is about, each looked up once (one granted once is used up).
        return [approvals = options_.approvals, id, self, through = via(), known = std::make_shared<std::map<std::string, bool, std::less<>>>()](std::string_view person) {
            if (!approvals) return false;
            auto found = known->find(person);
            if (found == known->end()) found = known->emplace(person, approvals->admits(id, self, "presence", through, person).has_value()).first;
            return found->second;
        };
    }
    const bool agreed = options_.approvals ? options_.approvals->admits(id, self, "presence", via(), asked).has_value() : request.answer == "yes";
    if (agreed) return [person = std::string(asked)](std::string_view one) { return one == person; };
    if (!options_.approvals) {
        answer.fail(openas::error_code::needs_answer, std::format("{}: ask them, then send this again with \"answer\":\"yes\"", theirs), openas::exit_code::needs_answer,
                    ways({way_out("the same request, once they agree", answered(request))}));
        return {};
    }
    const std::uint64_t waits = options_.approvals->ask({.id = 0, .subject = std::string(subject), .operation = "presence", .request = std::string(line), .actor = options_.actor,
                                                         .effect = openas::Effect::read, .basis = std::format("{}'s place and acts are read once they agree", asked),
                                                         .state = {}, .scope = {}, .by = {}, .through = {}, .via = via(), .about = std::string(asked)});
    answer.data(std::format(R"({{"pending":{}}})", waits));
    answer.fail(openas::error_code::needs_answer, std::format("{}: approval {} waits for their answer", theirs, waits), openas::exit_code::needs_answer,
                ways({way_out("whether it is answered", std::format(R"({{"op":"approvals","approval":{}}})", waits))}));
    return {};
}

void SubjectSession::acts_request(const Request& request, std::string_view line, Answer& answer) {
    Acts& book = *options_.acts;
    // Asked of a book nobody was told of: this session follows it from now on.
    if (!follows_) follows_ = book.on_act([](const Act&) {});
    const std::string self = openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    const std::string whose = request["of"].text().value_or("");
    const std::string asked = whose.empty() ? std::string() : participant_of(whose);
    const auto people = reads_people(request, line, "", asked, std::format("what {} did is theirs", asked), answer);
    if (!people) return;
    // Within this session's places alone, where places bound it: an act whose places cannot all be told is withheld.
    const auto policy = options_.access ? std::optional(options_.access->effective(options_.session.get())) : std::nullopt;
    const bool bounded = policy && policy->bounded();
    const auto seen = [&](const Target& target) { return policy->reaches(std::format("{}/{}", target.subject, target.at)); };
    const auto since = static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["since"].integer().value_or(0)));
    const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(200), 1, 512));
    std::string out = "{\"acts\":[";
    std::size_t shown = 0, others = 0, withheld = 0;
    for (const Act& act : book.read(since, asked, std::numeric_limits<std::size_t>::max())) {
        if (shown == limit) break;
        const bool own = act.actor == self;
        if (!own && ((act.actor.starts_with("person") && !people(act.actor)) || (bounded && (act.targets.empty() || !std::ranges::all_of(act.targets, seen))))) {
            ++withheld;
            continue;
        }
        out += (shown++ ? "," : "") + json_of(act);
        if (!own) ++others;
    }
    answer.data(out + std::format("],\"last\":{}{}}}", book.last(), withheld ? std::format(",\"withheld\":{}", withheld) : std::string()));
    answer.result();
    // Reading another's is itself on record (D-148).
    if (others > 0)
        options_.facts->record({.id = 0, .subject = {}, .operation = "acts", .effect = openas::Effect::read, .actor = options_.actor, .through = on_behalf(), .outcome = "done",
                                .text = std::format("read {} acts of others{}", others, asked.empty() ? std::string() : std::format(" ({})", asked)),
                                .request = std::string(line), .at = {}, .basis = {}, .seal = seal_});
}

void SubjectSession::claim_request(const Request& request, Answer& answer, bool release) {
    if (!options_.claims)
        return answer.fail(openas::error_code::not_found, "claims are not held here: nothing waits for anything", openas::exit_code::failed,
                           ways({way_out("who is here", R"({"op":"subjects"})")}));
    Claims& claims = *options_.claims;
    const std::string subject = request["subject"].text().value_or("");
    // (`node` is what the interface's own claims call a place: the same here.)
    const std::string at = request["at"].text().value_or(request["node"].text().value_or(""));
    const std::string part = subject.empty() ? at : std::format("{}/{}", subject, at);
    const std::string property = request["property"].text().value_or("");
    const auto listed = [&] {
        std::string out = "{\"held\":[";
        bool comma = false;
        for (const Claim& held : claims.held(now())) {
            // A review's lasts until its mark is let go: the mark in place of a time.
            const std::string until = held.kind == ClaimKind::review ? std::format(R"("mark":{})", held.mark) : std::format(R"("until":{:.3f})", held.until - now());
            out += std::format(R"({}{{"part":{},"kind":"{}","property":{}{},"by":{},"intent":{},{}}})", comma ? "," : "", json_text(held.part),
                               held.kind == ClaimKind::seat     ? "seat"
                               : held.kind == ClaimKind::review ? "review"
                               : held.kind == ClaimKind::work   ? "working"
                                                                : "edit",
                               json_text(held.property), reach_members(held.reach),
                               json_text(held.actor), json_text(held.intent), until);
            comma = true;
        }
        out += "],\"waiting\":[";
        comma = false;
        for (const Claim& waiter : claims.waiting(now())) {
            out += std::format(R"({}{{"part":{},"property":{}{},"by":{}}})", comma ? "," : "", json_text(waiter.part), json_text(waiter.property), reach_members(waiter.reach),
                               json_text(waiter.actor));
            comma = true;
        }
        return out + "]}";
    };
    if (request["list"].boolean().value_or(false) || (!release && at.empty() && subject.empty())) {
        answer.data(listed());
        return answer.result();
    }
    if (release) {
        const bool let_go = claims.release(part, property, who());
        answer.data(std::format(R"({{"released":{}}})", let_go));
        return answer.result();
    }
    // A stretch of the part's time or an area of it alone: `span` [start, end] in seconds, `region` [x, y, width, height].
    const auto numbers = [&](std::string_view name) -> std::optional<std::vector<double>> {
        const auto given = request[name];
        if (!given) return std::nullopt;
        std::vector<double> out;
        for (const auto& item : given.items()) out.push_back(item.number().value_or(std::numeric_limits<double>::quiet_NaN()));
        if (!given.is_array()) out.push_back(std::numeric_limits<double>::quiet_NaN());
        return out;
    };
    const auto reach = read_reach(numbers("span"), numbers("region"));
    if (!reach)
        return answer.fail(openas::error_code::invalid_argument, std::format("`claim`: {}", reach.error()), openas::exit_code::failed,
                           ways({way_out("a claim on a stretch of a part's time", R"({"op":"claim","subject":"<subject>","at":"<address>","span":[0,1]})"),
                                 way_out("who holds what here", R"({"op":"claim","list":true})")}));
    const ClaimRequest asked{.part = part,
                             .property = property,
                             .subtree = request["subtree"].boolean().value_or(false),
                             .intent = request["intent"].text().value_or(""),
                             .seconds = request["seconds"].number().value_or(30),
                             .reach = *reach};
    const auto taken = claims.claim(asked, who(), now());
    if (!taken && taken.error().kind == ClaimKind::review) {
        const std::array<std::string, 1> parts{part};
        if (const auto refused = held_for_review(claims, *options_.annotations, who(), parts)) {
            answer.data(refused->data);
            return answer.fail(openas::error_code::refused, refused->text, openas::exit_code::failed, refused->next);
        }
    }
    if (!taken) {
        const double after = std::max(0.0, taken.error().until - now());
        answer.data(std::format(R"({{"held_by":{},"intent":{},"retry_after":{:.3f}}})", json_text(taken.error().actor), json_text(taken.error().intent), after));
        return answer.fail(openas::error_code::refused, std::format("`{}` is {} {}: try again after {:.2f} s", part, taken.error().intent == "waiting" ? "waited for by" : "held by",
                                                                    taken.error().actor, after),
                           openas::exit_code::failed, ways({way_out("who holds what here", R"({"op":"claim","list":true})")}));
    }
    answer.data(std::format(R"({{"part":{},"property":{}{},"until":{:.3f}}})", json_text(taken->part), json_text(taken->property), reach_members(taken->reach),
                            taken->until - now()));
    answer.result();
}

void SubjectSession::seat_request(const Request& request, Answer& answer) {
    const std::string subject_name = request["subject"].text().value_or("");
    Subject* subject = nullptr;
    for (Subject* one : subjects_)
        if (one->name() == subject_name) subject = one;
    const auto with_seats = [&] {
        std::string out;
        for (Subject* one : subjects_)
            if (!one->seats().empty()) out += std::format("{}`{}`", out.empty() ? "" : ", ", one->name());
        return out.empty() ? std::string("none here") : out;
    };
    if (!subject)
        return answer.fail(openas::error_code::not_found, std::format("`{}` names no subject here (subjects with seats: {})", subject_name, with_seats()),
                           openas::exit_code::failed, ways({way_out("who is here", R"({"op":"subjects"})")}));
    if (!options_.claims)
        return answer.fail(openas::error_code::not_found, "seats are not kept here: this endpoint keeps no book of claims", openas::exit_code::failed,
                           ways({way_out("who is here", R"({"op":"subjects"})")}));
    Claims& claims = *options_.claims;
    tell_ended();
    const auto seats = subject->seats();
    const auto part_of = [&](std::string_view at) { return std::format("{}/{}", subject->name(), at); };
    if (request.op == "seats") {
        std::string out = "{\"seats\":[";
        for (std::size_t index = 0; index < seats.size(); ++index) {
            const SeatInfo& seat = seats[index];
            const auto sitter = claims.seated(part_of(seat.at), now());
            std::string who;
            for (const std::string& pattern : seat.who) who += std::format("{}{}", who.empty() ? "" : ",", json_text(pattern));
            out += std::format(R"({}{{"at":{},"view":{},"tier":{},"who":[{}],"sitter":{}}})", index ? "," : "", json_text(seat.at), json_text(seat.view),
                               json_text(seat.tier), who, sitter ? json_text(sitter->actor) : std::string("null"));
        }
        answer.data(out + "]}");
        return answer.result();
    }
    const std::string at = request["at"].text().value_or("");
    const auto seat = std::ranges::find(seats, at, &SeatInfo::at);
    const std::string list = std::format(R"({{"op":"seats","subject":{}}})", json_text(subject->name()));
    if (seat == seats.end())
        return answer.fail(openas::error_code::not_found, std::format("`{}` offers no seat at `{}`", subject->name(), at), openas::exit_code::failed,
                           ways({way_out("the seats it offers", list)}));
    if (request.op == "leave") {
        const bool left = claims.leave(part_of(at), who());
        if (left) subject->seated(at, who(), false);
        answer.data(std::format(R"({{"left":{}}})", left));
        return answer.result();
    }
    // For who asks, and for the connection that asks in their name — but a person's, which sits whom it names.
    for (std::size_t index = 0; const Asker& one : askers()) {
        const bool named = index++ == 0;
        if (!named && one.actor.kind == openas::Kind::person) continue;
        const std::string sitter = openas::format(options_.session ? options_.session->attribute(one.actor) : one.actor);
        if (!may_sit(*seat, sitter))
            return answer.fail(openas::error_code::refused, std::format("`{}` is not for {}: the game opens it to {} (AGENTS §2.4: the game's developer decides)", at, sitter,
                                                                        seat->who.empty() ? std::string("no one") : seat->who.front()),
                               openas::exit_code::failed, ways({way_out("the seats it offers", list)}));
    }
    const bool was = claims.seated(part_of(at), now()).has_value();
    const auto taken = claims.claim({.part = part_of(at), .intent = request["intent"].text().value_or("plays"), .seconds = request["seconds"].number().value_or(30),
                                     .kind = ClaimKind::seat},
                                    who(), now());
    if (!taken) {
        const double after = std::max(0.0, taken.error().until - now());
        answer.data(std::format(R"({{"sitter":{},"retry_after":{:.3f}}})", json_text(taken.error().actor), after));
        return answer.fail(openas::error_code::refused, std::format("`{}` is taken by {}", at, taken.error().actor), openas::exit_code::failed,
                           ways({way_out("the seats it offers, and who sits in each", list)}));
    }
    if (!was) subject->seated(at, who(), true);
    answer.data(std::format(R"({{"seat":{},"view":{},"tier":{},"until":{:.3f}}})", json_text(at), json_text(seat->view), json_text(seat->tier), taken->until - now()));
    answer.result();
}

struct SubjectSession::Sequence {
    std::shared_ptr<SubjectSession> session;
    std::vector<std::string> lines;
    Sent then;
    bool whole = false;
    std::size_t next = 0, done = 0;
    std::string said;

    void finish() {
        if (const Sent told = std::exchange(then, {})) told(done, said, *session);
    }
    // One ended: whether the next is sent.
    bool ended(bool ok) {
        if (ok) ++done;
        if (ok || !whole) return true;
        finish();
        return false;
    }
    static void go(const std::shared_ptr<Sequence>& all) {
        struct One {
            bool ended = false, ok = false, later = false;
        };
        while (all->next < all->lines.size()) {
            const auto one = std::make_shared<One>();
            all->session->request(std::string(all->lines[all->next++]), [all, one](std::string_view record) {
                if (record.contains("\"kind\":\"error\"") && all->said.empty()) all->said = std::string(record);
                if (!record.contains("\"kind\":\"result\"") || one->ended) return;
                one->ended = true;
                one->ok = record.contains("\"exitCode\":0");
                if (one->later && all->ended(one->ok)) go(all);
            });
            if (!one->ended) return void(one->later = true);
            if (!all->ended(one->ok)) return;
        }
        all->finish();
    }
};

void SubjectSession::in_order(std::vector<std::string> lines, const Sending& how, Sent then) const {
    auto session = std::make_shared<SubjectSession>(*this);
    session->sending_ = how;
    session->inner_ = true;  // what it sends is part of the act under way
    Sequence::go(std::make_shared<Sequence>(Sequence{.session = std::move(session), .lines = std::move(lines), .then = std::move(then), .whole = how.whole, .next = 0, .done = 0, .said = {}}));
}

void SubjectSession::roll_back(const Pending& pending, std::function<void(std::size_t taken)> then) const {
    std::vector<std::string> lines;
    for (std::size_t index = pending.undos.size(); index-- > 0;) {
        // Where another wrote since, theirs stays.
        const auto touched = std::ranges::any_of(pending.deltas, [&](const Delta& delta) {
            return delta.undo == pending.undos[index] &&
                   options_.changes->changed_by_other_since(pending.since, pending.actor, delta.subject, delta.address, delta.property);
        });
        if (!touched) lines.push_back(pending.undos[index]);
    }
    in_order(std::move(lines), {.takes_back = 0}, [then = std::move(then)](std::size_t done, const std::string&, SubjectSession&) { then(done); });
}

std::shared_ptr<Pending> SubjectSession::mine() const {
    return open_ && open_->actor == openas::short_form(options_.actor) ? open_ : nullptr;
}

void SubjectSession::transaction_request(const Request& request, Answer& answer) {
    if (request.op == "begin") {
        if (open_)
            return answer.fail(openas::error_code::refused, std::format("a transaction of `{}` is under way here: `commit` or `discard` it first", open_->actor), openas::exit_code::failed,
                               ways({way_out("commit it", R"({"op":"commit"})"), way_out("drop it", R"({"op":"discard"})")}));
        open_ = std::make_shared<Pending>(Pending{.actor = openas::short_form(options_.actor), .deltas = {}, .undos = {}, .since = options_.changes->last(), .taken_by = {}});
        options_.changes->open(open_);
        answer.data(std::format(R"({{"since":{}}})", open_->since));
        return answer.result();
    }
    if (!mine())
        return answer.fail(openas::error_code::not_found, "no transaction of yours is under way here", openas::exit_code::failed, ways({way_out("begin one", R"({"op":"begin"})")}));
    // It ends here now; what of it is still under way is waited for.
    options_.changes->when_settled(openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor),
                                   [session = std::make_shared<SubjectSession>(*this), discard = request.op == "discard", answer = answer.later(), pending = std::exchange(open_, nullptr)]() mutable {
                                       session->end_transaction(*pending, discard, answer);
                                   });
}

void SubjectSession::end_transaction(Pending& pending, bool discard, Answer& answer) const {
    if (discard || !pending.taken_by.empty()) {
        return roll_back(pending, [answer, discard, by = pending.taken_by](std::size_t taken) mutable {
            if (!discard) return answer.fail(openas::error_code::refused, std::format("taken over by {}: its {} change(s) were taken back and nothing of it is left", by, taken));
            answer.data(std::format(R"({{"discarded":{}}})", taken));
            answer.result();
        });
    }
    // One batch, one edit in the history: taken back by its requests in reverse.
    std::string undo = "[";
    for (std::size_t index = pending.undos.size(); index-- > 0;) undo += std::format("{}{}", undo.size() > 1 ? "," : "", pending.undos[index]);
    undo += "]";
    for (Delta& delta : pending.deltas) delta.undo = undo, delta.at = now();
    const std::size_t count = pending.deltas.size();
    options_.annotations->follow(pending.deltas);
    const std::uint64_t batch = options_.changes->publish(std::move(pending.deltas));
    if (sending_.again) options_.changes->mark_redone(batch);
    for (const std::uint64_t mark : pending.marks) options_.annotations->made(mark, batch);
    hold_marks();
    if (doing_) doing_->act.batch = batch;
    answer.data(std::format(R"({{"committed":{},"batch":{}}})", count, batch));
    answer.result();
}

void SubjectSession::approvals_request(const Request& request, Answer& answer) {
    if (!options_.approvals)
        return answer.fail(openas::error_code::not_found, "nothing here waits for a person's answer: a request that asks is answered needs-answer", openas::exit_code::failed);
    Approvals& book = *options_.approvals;
    const bool person = options_.actor.kind == openas::Kind::person && !options_.joined;
    const openas::Actor answering = options_.session ? options_.session->attribute(options_.actor) : options_.actor;
    // The approval by which this connection, not the person's here, answers one in the person's stead (openas §5.9): none, it
    // does not. A grant of the connection's own — a name takes up no one else's — and never for what it asked itself,
    // under whatever name.
    const openas::Actor& connection = through_ ? through_->actor : options_.actor;
    const auto approver_of = [&](const Approval& approval) -> std::optional<meng::agent::control::Access::Decided> {
        if (person || !options_.access || approval.via == openas::short_form(connection)) return std::nullopt;
        return options_.access->approval_for(approval.operation, approval.effect, approval.actor,
                                             options_.session ? options_.session->attribute(connection) : connection, place_of(approval.subject, approval.request));
    };
    if (request.op == "approvals") {
        // An agent reads its own and those it answers as an approver; a person reads them all.
        const std::string whose = person ? std::string() : openas::short_form(options_.actor);
        std::string out = "{\"approvals\":[";
        bool comma = false;
        for (const Approval& approval : book.list({}, request["waiting"].boolean().value_or(false))) {
            if (const auto only = request["approval"].integer(); only && static_cast<std::uint64_t>(*only) != approval.id) continue;
            const bool answers = approval.state == Approval::State::waiting && approver_of(approval).has_value();
            if (!whose.empty() && openas::short_form(approval.actor) != whose && !answers) continue;
            std::string listed = json_of(approval);
            if (answers) listed.insert(listed.size() - 1, ",\"answers\":true");
            out += (comma ? "," : "") + listed;
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    // `approve`: a person's answer (S-10), or an approver's for this once (openas §5.9).
    const auto id = request["approval"].integer();
    const std::string said = request["answer"].text().value_or("");
    const std::string scope = request["scope"].text().value_or("once");
    if (!id || (said != "yes" && said != "no") || (scope != "once" && scope != "session" && scope != "always"))
        return answer.fail(openas::error_code::invalid_argument, "`approve` takes `approval` (its number), `answer` (yes or no) and `scope` (once, session, always)");
    const auto asked = book.find(static_cast<std::uint64_t>(*id));
    std::optional<meng::agent::control::Access::Decided> approver;
    if (!person) {
        if (asked) approver = approver_of(*asked);
        if (!approver)
            return answer.fail(openas::error_code::refused,
                               "only the person here, or an approver holding an approval for the asker's request, answers an approval: anyone else reads their own (`approvals`) and goes on "
                               "with other work",
                               openas::exit_code::failed, ways({way_out("yours, and those you answer as an approver", R"({"op":"approvals"})")}));
        if (scope != "once")
            return answer.fail(openas::error_code::refused, "an approver answers for this once: a yes that stands is a grant, which a person gives (openas §5.4)",
                               openas::exit_code::failed, ways({way_out("the same answer, for this once", std::format(R"({{"op":"approve","approval":{},"answer":{},"scope":"once"}})", *id,
                                                                                                                     json_text(said)))}));
    }
    const auto answered = book.answer(static_cast<std::uint64_t>(*id), said == "yes", scope, openas::format(answering), approver ? std::string_view(approver->basis) : std::string_view{});
    if (!answered) return answer.fail(openas::error_code::not_found, answered.error());
    if (approver) options_.access->spend(*approver);
    // On record: who answered, for whom, and — an approver — by which approval, its chain of delegation written out.
    options_.facts->record({.id = 0, .subject = answered->subject, .operation = "approve", .effect = openas::Effect::read, .actor = answering, .through = on_behalf(), .outcome = "done",
                            .text = std::format("answered approval {} ({}'s `{}`): {}", answered->id, openas::short_form(answered->actor), answered->operation, said),
                            .request = request.document->root().dump(), .at = {}, .basis = approver ? approver->basis : std::string("a person's answer"), .seal = seal_});
    answer.data(json_of(*answered));
    answer.result();
}

void SubjectSession::changes_request(const Request& request, Answer& answer) {
    const auto since = static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["since"].integer().value_or(0)));
    const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(200), 1, 1000));
    const std::string subject = request["subject"].text().value_or("");
    const std::string at = request["at"].text().value_or("");
    const Changes& book = *options_.changes;
    const std::vector<Delta> found = book.read({.since = since, .subject = subject, .at = at, .limit = limit});
    // Others' changes within this session's places alone, where places bound it.
    const auto policy = options_.access ? std::optional(options_.access->effective(options_.session.get())) : std::nullopt;
    const bool bounded = policy && policy->bounded();
    const std::string self = openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    // `duties`: a role's review duties alone — others' changes in the subjects it reviews that no person has looked at.
    const bool duties = request["duties"].boolean().value_or(false);
    if (duties && !options_.role)
        return answer.fail(openas::error_code::invalid_argument, "`duties` are a role's review duties: this session has no role", openas::exit_code::failed,
                           ways({way_out("the session's role", R"({"op":"role"})")}));
    std::string out = "{\"changes\":[";
    std::size_t withheld = 0;
    bool comma = false;
    for (const Delta& delta : found) {
        if (duties && (delta.reviewed || openas::short_form(delta.actor) == self || !options_.role->reviews_in(delta.subject))) continue;
        if (bounded && openas::short_form(delta.actor) != self &&
            !policy->reaches(delta.address.empty() ? delta.subject : std::format("{}/{}", delta.subject, delta.address))) {
            ++withheld;
            continue;
        }
        out += (comma ? "," : "") + json_of(delta);
        comma = true;
    }
    // Where to go on from: past what was read — or, when the page was not full, past everything (none skipped is wanted).
    const std::uint64_t cursor = found.size() == limit ? found.back().cursor : std::max(since, book.last());
    answer.data(out + std::format("],\"cursor\":{},\"lost\":{}{}}}", cursor, book.kept_since(since) ? "false" : "true",
                                  bounded ? std::format(",\"withheld\":{}", withheld) : std::string()));
    answer.result();
}

void SubjectSession::place_request(const Request& request, Answer& answer) {
    // The designed subject named (the only one with a world, when one alone has), the world and the node.
    const auto named = request["subject"].text();
    Subject* designed = nullptr;
    for (Subject* each : subjects_)
        if (each->design() && each->design()->facets().world && (!named || each->name() == *named)) {
            designed = each;
            break;
        }
    const std::string of = request["of"].text().value_or(""), at = request["at"].text().value_or("");
    const auto example = R"({"op":"place","subject":"document","of":"<a world>","at":"<one of its nodes>","position":[0,1,0]})";
    if (!designed)
        return answer.fail(openas::error_code::not_found, named ? std::format("`{}` places no world here (its facets lack `world`)", *named) : std::string("no subject here places a world"),
                           openas::exit_code::failed, ways({way_out("who is here, and which subjects are designed", who_is_here)}));
    if (of.empty() || at.empty())
        return answer.fail(openas::error_code::invalid_argument, "`place` names the world (`of`) and the node (`at`), and gives its `position`, `rotation` or `size`",
                           openas::exit_code::failed, ways({way_out("the nodes the world places", std::format(R"({{"op":"space","subject":{},"of":{},"dimensions":3}})", json_text(designed->name()),
                                                                                                                  json_text(of.empty() ? std::string("<a world>") : of))),
                                                            way_out("a placement asked", example)}));
    Design& design = *designed->design();
    const double time = request["time"].number().value_or(0);
    auto placements = design.placements(of, time);
    if (!placements) return answer.fail(openas::error_code::not_found, std::format("`{}`: {}", designed->name(), placements.error()));
    const auto placed = std::ranges::find(*placements, at, &DesignPlacement::address);
    if (placed == placements->end())
        return answer.fail(openas::error_code::not_found, std::format("`{}` places no node `{}`", of, at), openas::exit_code::failed,
                           ways({way_out("the nodes it places", std::format(R"({{"op":"space","subject":{},"of":{},"dimensions":3}})", json_text(designed->name()), json_text(of)))}));
    auto properties = design.properties(at);
    if (!properties) return answer.fail(openas::error_code::not_found, std::format("`{}`: {}", designed->name(), properties.error()));
    // Each part asked, written by the request its property's facet gives: the new place; the new turn; the scale times
    // the size's change (a number scale: the change of the axis that changed most; an axis of no size keeps its scale).
    const auto numbers = [](const mlibs::json::Node& list, std::size_t count) -> std::optional<std::vector<double>> {
        const auto items = list.items();
        if (items.size() != count) return std::nullopt;
        std::vector<double> out;
        for (const auto& item : items) {
            const auto number = item.number();
            if (!number || !std::isfinite(*number)) return std::nullopt;
            out.push_back(*number);
        }
        return out;
    };
    // A placement's numbers as a float's shortest decimal: a pose is kept in floats (`0.7071068`, not its double's tail).
    const auto number_text = [](double value) {
        const std::string out = std::format("{}", static_cast<float>(value));
        return out == "-0" ? std::string("0") : out;
    };
    const auto text_of = [&](std::span<const double> values) {
        std::string out = "[";
        for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{}", index ? "," : "", number_text(values[index]));
        return out + "]";
    };
    std::vector<std::string> requests, written, undos;
    std::string refused;
    const auto write = [&](const std::string& property, std::string_view part, const std::string& value) {
        const auto found = std::ranges::find(*properties, property, &DesignProperty::name);
        if (property.empty() || found == properties->end() || found->write.empty()) {
            refused = found != properties->end() && !found->computed.empty()
                          ? std::format("`{}`'s {} is computed at {}: change the code there", at, part, found->computed)
                          : std::format("`{}`'s {} is not written by hand here", at, part);
            return;
        }
        if (auto filled = fill(found->write, {.value = value, .parent = {}, .address = {}, .index = {}})) {
            requests.push_back(*filled);
            written.push_back(property);
            // Its undo: the same write with the value it had (none: null, an optional member taken out).
            if (auto back = fill(found->write, {.value = found->value.empty() ? std::string("null") : found->value, .parent = {}, .address = {}, .index = {}}))
                undos.push_back(*back);
        }
    };
    const struct {
        std::string_view key;
        std::size_t count;
    } parts[]{{"position", 3}, {"rotation", 4}, {"size", 3}};
    for (const auto& part : parts) {
        const mlibs::json::Node given = request[part.key];
        if (!given) continue;
        const auto values = numbers(given, part.count);
        if (!values) return answer.fail(openas::error_code::invalid_argument, std::format("`{}` is {} numbers", part.key, part.count), openas::exit_code::failed, ways({way_out("a placement asked", example)}));
        if (part.key == "position") write(placed->moves, "place", text_of(*values));
        if (part.key == "rotation") {
            double length = 0;
            for (const double component : *values) length += component * component;
            if (!(length > 0)) return answer.fail(openas::error_code::invalid_argument, "`rotation` is a quaternion x, y, z, w, not all 0");
            // Made unit length where it is not already (within a float's step: a unit turn is written as given).
            std::vector<double> unit;
            for (const double component : *values) unit.push_back(std::abs(std::sqrt(length) - 1) < 1e-6 ? component : component / std::sqrt(length));
            write(placed->turns, "turn", text_of(unit));
        }
        if (part.key == "size") {
            std::array<double, 3> factor{1, 1, 1};
            for (std::size_t axis = 0; axis < 3; ++axis)
                if (placed->size[axis] > 1e-12) factor[axis] = (*values)[axis] / placed->size[axis];
            const auto scale = std::ranges::find(*properties, placed->sizes, &DesignProperty::name);
            std::optional<mlibs::json::Document> before;
            if (scale != properties->end() && !scale->value.empty())
                if (auto read = mlibs::json::Document::parse(scale->value, "scale")) before = std::move(*read);
            if (before && before->root().items().size() == 3) {
                const auto three = numbers(before->root(), 3).value_or(std::vector<double>{1, 1, 1});
                write(placed->sizes, "size", text_of(std::array<double, 3>{three[0] * factor[0], three[1] * factor[1], three[2] * factor[2]}));
            } else {
                const double now = before ? before->root().number().value_or(1) : 1;
                const double most = *std::ranges::max_element(factor, {}, [](double one) { return std::abs(one - 1); });
                write(placed->sizes, "size", number_text(now * most));
            }
        }
        if (!refused.empty()) return answer.fail(openas::error_code::refused, refused, openas::exit_code::failed, ways({way_out("what writes the node", std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(designed->name()), json_text(at)))}));
    }
    if (requests.empty())
        return answer.fail(openas::error_code::invalid_argument, "`place` gives the node's new `position`, `rotation` or `size`", openas::exit_code::failed, ways({way_out("a placement asked", example)}));
    // Sent as this participant's, each decided and recorded; more than one in a transaction (one batch, one undo), unless
    // one is open already.
    const bool together = requests.size() > 1 && !open_;
    if (together) {
        requests.insert(requests.begin(), R"({"op":"begin"})");
        requests.push_back(R"({"op":"commit"})");
    }
    std::string names = "[", back = "[";
    for (std::size_t index = 0; index < written.size(); ++index) names += std::format("{}{}", index ? "," : "", json_text(written[index]));
    for (std::size_t index = 0; index < undos.size(); ++index) back += std::format("{}{}", index ? "," : "", undos[index]);
    const std::string made = std::format(R"({{"placed":{},"written":{}],"undo":{}]}})", json_text(at), names, back);
    in_order(requests, {.whole = true}, [answer = answer.later(), requests, together, at, made](std::size_t done, const std::string& said, SubjectSession& session) mutable {
        if (done == requests.size()) {
            answer.data(made);
            return answer.result();
        }
        if (together) session.request(R"({"op":"discard"})", {});
        answer.fail(openas::error_code::refused, std::format("placing `{}` stopped at {}: {}", at, requests[done], said), openas::exit_code::failed);
    });
}

void SubjectSession::after_writes(const Request& request, Answer& answer, void (SubjectSession::*then)(const Request&, Answer&)) {
    options_.changes->when_settled(openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor),
                                   [session = std::make_shared<SubjectSession>(*this), request, answer = answer.later(), then]() mutable { ((*session).*then)(request, answer); });
}

bool SubjectSession::refused_inside_transaction(std::string_view asked, Answer& answer) const {
    if (!mine()) return false;
    answer.fail(openas::error_code::refused, std::format("a transaction of yours is under way here: `commit` or `discard` it first, then `{}`", asked), openas::exit_code::failed,
                ways({way_out("commit it", R"({"op":"commit"})"), way_out("drop it, with what was changed in it", R"({"op":"discard"})")}));
    return true;
}

namespace {
std::string changes_json(std::span<const Delta> changes) {
    std::string out;
    for (const Delta& delta : changes) out += (out.empty() ? "" : ",") + json_of(delta);
    return out;
}
}  // namespace

void SubjectSession::no_dry_run(std::string_view asked, Answer& answer) {
    if (session_request(asked))
        return answer.fail(openas::error_code::invalid_argument, std::format("`{}` has no dry run, and was not done", asked), openas::exit_code::failed,
                           ways({way_out("who is here, and what the session answers", who_is_here)}));
    answer.fail(openas::error_code::invalid_argument, std::format("`{}` has no dry run, and was not done: in a transaction it can be looked at and dropped", asked), openas::exit_code::failed,
                ways({way_out("begin one: what follows is held back until `commit`", R"({"op":"begin"})"), way_out("drop it, with all that was changed in it", R"({"op":"discard"})")}));
}

void SubjectSession::undo_request(const Request& request, Answer& answer) {
    // What is taken back is what was published: inside a transaction it would be marked as taken back whether the
    // transaction is kept or dropped.
    if (refused_inside_transaction("undo", answer)) return;
    Changes& book = *options_.changes;
    const std::string self = openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    const std::vector<Delta> last = book.last_of(self);
    if (last.empty())
        return answer.fail(openas::error_code::not_found, std::format("`{}` has no change here to take back", self), openas::exit_code::failed,
                           ways({way_out("what changed here, and by whom", R"({"op":"changes"})")}));
    const Delta& first = last.front();
    if (refused_for_other(first.batch, first.cursor, self, "taking yours back would undo theirs", answer)) return;
    if (first.undo.empty())
        return answer.fail(openas::error_code::refused, std::format("`{}`'s change (fact {}) does not say how it is taken back", first.subject, first.fact), openas::exit_code::failed,
                           ways({way_out("the operation's own undo, in its description", std::format(R"({{"op":"log","subject":{}}})", json_text(first.subject)))}));
    if (request["dry_run"].boolean().value_or(false)) {
        answer.data(std::format(R"({{"would_undo":{},"fact":{},"changes":[{}],"request":{}}})", first.batch, first.fact, changes_json(last), first.undo));
        return answer.result();
    }
    // The request that takes it back (a transaction's: its requests, in order), sent as this participant's.
    std::vector<std::string> lines = requests_of(first.undo);
    const std::size_t count = lines.size();
    in_order(std::move(lines), {.takes_back = first.batch}, [answer = answer.later(), count, first, book = options_.changes](std::size_t done, const std::string& said, SubjectSession&) mutable {
        if (done != count) return answer.fail(openas::error_code::failed, std::format("taking back fact {} failed: {}", first.fact, said));
        book->mark_undone(first.batch);
        answer.data(std::format(R"({{"undone":{},"fact":{},"request":{}}})", first.batch, first.fact, first.undo));
        answer.result();
    });
}

bool SubjectSession::refused_for_other(std::uint64_t batch, std::uint64_t since, std::string_view self, std::string_view lost, Answer& answer) const {
    const auto other = options_.changes->since_by_other(batch, self);
    if (!other) return false;
    answer.fail(openas::error_code::refused,
                std::format("`{}` was changed since by {} (fact {}): {}", other->address.empty() ? other->subject : other->address, openas::short_form(other->actor), other->fact, lost),
                openas::exit_code::failed,
                ways({way_out("what changed there since", std::format(R"({{"op":"changes","subject":{},"at":{},"since":{}}})", json_text(other->subject), json_text(other->address), since)),
                      way_out("who did it, and why", std::format(R"({{"op":"log","subject":{}}})", json_text(other->subject)))}));
    return true;
}

std::vector<std::string> SubjectSession::requests_of(const std::string& undo) {
    std::vector<std::string> lines{undo};
    if (undo.starts_with('['))
        if (const auto list = mlibs::json::Document::parse(undo, "undo")) {
            lines.clear();
            for (const auto& item : list->root().items()) lines.push_back(item.dump());
        }
    return lines;
}

// What was taken back is done again by taking the taking back back: its batches' own ways back, the latest first — in a
// transaction where they are several, so that one `undo` takes back what one `redo` did.
void SubjectSession::redo_request(const Request& request, Answer& answer) {
    // A redo is a transaction of its own, discarded where it fails: inside one, that would be the asker's.
    if (refused_inside_transaction("redo", answer)) return;
    Changes& book = *options_.changes;
    const std::string self = openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    const Changes::TakenBack last = book.last_taken_back(self);
    if (last.by.empty())
        return answer.fail(openas::error_code::not_found, std::format("`{}` has taken nothing back here since their last change", self), openas::exit_code::failed,
                           ways({way_out("what changed here, and by whom", R"({"op":"changes"})")}));
    std::vector<std::string> lines;
    std::vector<std::uint64_t> batches;
    for (const std::vector<Delta>& batch : last.by) {
        const Delta& first = batch.front();
        if (refused_for_other(first.batch, first.cursor, self, "doing yours again would write over theirs", answer)) return;
        if (first.undo.empty())
            return answer.fail(openas::error_code::refused, std::format("the taking back of `{}`'s change (fact {}) does not say how it is taken back itself", first.subject, first.fact), openas::exit_code::failed,
                               ways({way_out("the change, to ask again", std::format(R"({{"op":"log","subject":{}}})", json_text(first.subject)))}));
        std::ranges::move(requests_of(first.undo), std::back_inserter(lines));
        batches.push_back(first.batch);
    }
    if (request["dry_run"].boolean().value_or(false)) {
        std::string again;
        for (const std::string& line : lines) again += (again.empty() ? "" : ",") + line;
        answer.data(std::format(R"({{"would_redo":{},"changes":[{}],"requests":[{}]}})", batches.front(), changes_json(last.changes), again));
        return answer.result();
    }
    if (lines.size() > 1 && !open_) {
        lines.insert(lines.begin(), R"({"op":"begin"})");
        lines.push_back(R"({"op":"commit"})");
    }
    const std::size_t count = lines.size();
    in_order(std::move(lines), {.again = true, .whole = true}, [answer = answer.later(), count, batches, fact = last.by.front().front().fact, book = options_.changes](std::size_t done, const std::string& said, SubjectSession& session) mutable {
        if (done != count) {
            session.request(R"({"op":"discard"})", {});  // what of it was done goes with it
            return answer.fail(openas::error_code::failed, std::format("doing again what fact {} took back failed: {}", fact, said));
        }
        for (const std::uint64_t batch : batches) book->mark_undone(batch);
        answer.data(std::format(R"({{"redone":{},"fact":{}}})", batches.front(), fact));
        answer.result();
    });
}

void CatalogSubject::operate(std::string_view operation, const Request&, Answer& answer) {
    answer.fail(openas::error_code::not_found, std::format("`{}` is `{}`'s, carried here as its catalog: it runs where `{}` is held", operation, name_, name_));
}

}  // namespace meng::agent
