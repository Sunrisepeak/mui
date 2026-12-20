module meng.agent;

import std;
import openas;
import meng.agent.control;
import mlibs.json;
import mlibs.apart;
import :design;

namespace meng::agent {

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

// Briefly: what it is and the tasks to begin with (its catalog's guide), then each operation's name, effect and a line.
std::string brief(Subject& subject) {
    const meng::agent::control::Guide guide = subject.guide();
    std::string out = "{";
    if (!guide.about.empty()) out += std::format("\"about\":{},", json_text(guide.about));
    // A designed subject's facets come first: what a generic editor reads of it, whatever its catalog.
    if (const std::string design = design_member(subject); !design.empty()) out += design.substr(1) + ",";
    if (!guide.tasks.empty()) {
        out += "\"tasks\":[";
        for (std::size_t index = 0; index < guide.tasks.size(); ++index) {
            const meng::agent::control::Task& task = guide.tasks[index];
            out += std::format("{}{{\"name\":{},\"summary\":{},{}\"steps\":{}}}", index ? "," : "", json_text(task.name), json_text(task.summary),
                               task.doc.empty() ? std::string() : std::format("\"doc\":{},", json_text(task.doc)), requests(task.steps));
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
                           json_text(entry.summary), entry.terminal ? ",\"terminal\":true" : "");
    }
    out += "]}";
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

std::string ways(std::initializer_list<std::string> each) {
    std::string out = "[";
    for (const std::string& way : each)
        if (!way.empty()) out += std::format("{}{}", out.size() > 1 ? "," : "", way);
    return out + "]";
}

// How many letters apart two names are (an edit each).
std::size_t apart(std::string_view one, std::string_view other) {
    std::vector<std::size_t> row(other.size() + 1);
    std::ranges::iota(row, std::size_t{0});
    for (std::size_t at = 1; at <= one.size(); ++at) {
        std::size_t corner = row[0];
        row[0] = at;
        for (std::size_t along = 1; along <= other.size(); ++along) {
            const std::size_t above = row[along];
            row[along] = std::min({row[along] + 1, row[along - 1] + 1, corner + (one[at - 1] == other[along - 1] ? 0u : 1u)});
            corner = above;
        }
    }
    return row[other.size()];
}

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
            const std::size_t distance = name.starts_with(wanted) || wanted.starts_with(name) || unqualified ? 0 : apart(wanted, name);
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
        const std::size_t distance = !given.empty() && (word.starts_with(given) || given.starts_with(word)) ? 0 : apart(given, word);
        if (distance < least) least = distance, best = word;
    }
    return best;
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
    last_ = options_.last;
}

void SubjectSession::poll() {
    for (Subject* subject : subjects_) subject->poll();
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

void SubjectSession::request(std::string_view line, const Reply& reply) {
    if (!last_) last_ = std::make_shared<std::string>();
    // What this answers is what the next request may take a value from.
    const Reply kept = [reply, last = last_](std::string_view record) {
        if (record.starts_with("{\"kind\":\"data\"")) *last = std::string(record);
        if (reply) reply(record);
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
    const Request& request = *parsed;
    Answer answer(reply, request.re);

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
        out += std::format("],\"session\":[{},{},{},{}]}}",
                           way_out("what a subject is, the tasks to begin with and its operations", describing_subject(subjects_.empty() ? std::string_view("…") : subjects_.front()->name())),
                           way_out("one operation whole (this one, or any by its name): its parameters and examples",
                                   describing(subjects_.empty() || subjects_.front()->operations().empty() ? std::string_view("…") : subjects_.front()->operations().front().operation.name)),
                           way_out("what answers an intent, in words, across the subjects", R"({"op":"find","q":"what you want to do"})"),
                           way_out("what was asked here, as facts: every change, and every request that failed and why", R"({"op":"log"})"));
        answer.data(out);
        answer.result();
        return;
    }
    // `log`: what was asked here, as facts.
    if (request.op == "log") {
        const auto subject = request["subject"].text();
        // Whose: `actor` (as openas writes one) keeps that actor's alone.
        const std::string whose = request["actor"].text().value_or("");
        const std::vector<Fact> facts = options_.facts->read({.since = static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["since"].integer().value_or(0))),
                                                              .subject = subject ? std::string_view(*subject) : std::string_view{},
                                                              .failed = request["failed"].boolean().value_or(false),
                                                              .limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(50), 1, 256)),
                                                              .actor = whose});
        const std::string self = openas::short_form(options_.actor);
        std::string out = "{\"facts\":[";
        std::size_t others = 0;
        for (std::size_t index = 0; index < facts.size(); ++index) {
            if (openas::short_form(facts[index].actor) != self) ++others;
            out += (index ? "," : "") + json_of(facts[index]);
        }
        answer.data(out + std::format("],\"last\":{}}}", options_.facts->last()));
        answer.result();
        // Reading another's record is itself on record (D-148, D-346): who read how many of whose.
        if (others > 0)
            options_.facts->record({.id = 0, .subject = subject.value_or(""), .operation = "log", .effect = openas::Effect::read, .actor = options_.actor, .outcome = "done",
                                    .text = std::format("read {} facts of others{}", others, whose.empty() ? std::string() : std::format(" ({})", whose)),
                                    .request = std::string(line), .at = {}, .basis = {}});
        return;
    }
    // `find`: what answers an intent, across the subjects.
    if (request.op == "find") {
        const auto query = request["q"].text();
        if (!query || query->empty())
            return answer.fail(openas::error_code::invalid_argument, "`find` says what is wanted, in words: `q`", openas::exit_code::failed,
                               ways({way_out("an intent in a few words", R"({"op":"find","q":"what can I read here"})"), way_out("who is here", who_is_here)}));
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(5), 1, 20));
        std::string out = "{\"found\":[";
        bool first = true;
        const std::vector<Subject*> all = reachable();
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
    // `describe`: what one of ours can do, in tiers — a subject briefly, one operation whole, the whole listing.
    if (request.op == "describe") {
        const auto operation = request["operation"].text();
        const auto named = request["subject"].text();
        Subject* candidate = nullptr;
        const std::vector<Subject*> all = reachable();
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
            if (operation)
                return answer.fail(openas::error_code::not_found, std::format("no subject here has an operation `{}` (ask `subjects`)", *operation),
                                   openas::exit_code::failed, nearest(all, *operation));
            return answer.fail(openas::error_code::invalid_argument, "`describe` says which: a `subject`, or an `operation` by its whole name", openas::exit_code::failed, here);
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
        answer.ended([facts = options_.facts, fact = Fact{.id = 0, .subject = designed ? std::string(designed->name()) : std::string(), .operation = request.op,
                                                          .effect = openas::Effect::read, .actor = options_.actor, .outcome = {}, .text = {}, .request = std::string(line)}](
                         std::string_view code, std::string_view text) mutable {
            if (code.empty()) return;  // a reading is on record when it failed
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
            const auto decided = options_.access->decide_with_basis(request.op, openas::Effect::read, false, options_.actor, options_.session.get(), request.op);
            if (decided.decision != openas::Decision::run)
                return answer.fail(openas::error_code::refused, std::format("reading `{}`'s design (`{}`) is not allowed here: {}", designed->name(), request.op, decided.basis),
                                   openas::exit_code::failed, ways({way_out(std::format("what `{}` is", designed->name()), describing_subject(designed->name()))}));
        }
        answer_design(designed->name(), *designed->design(), request, answer);
        return;
    }
    // An operation, by its whole name in a subject's catalog.
    Subject* subject = nullptr;
    const meng::agent::control::CatalogEntry* found = nullptr;
    for (Subject* candidate : subjects_) {
        for (const meng::agent::control::CatalogEntry& entry : candidate->operations())
            if (entry.operation.name == request.op) {
                subject = candidate;
                found = &entry;
            }
        if (found) break;
    }
    // What is asked of a subject goes on record (norm 11): a failure with why, under the number its result carries.
    // The basis of the decision, when one was made: kept with what it decided.
    std::string basis;
    const auto fail = [&](openas::Effect effect, std::string_view code, const std::string& text, int exit_code, const std::string& next) {
        const std::uint64_t number = options_.facts->reserve();
        answer.fact(number);
        answer.fail(code, text, exit_code, next);
        options_.facts->record({.id = number, .subject = subject ? std::string(subject->name()) : std::string(), .operation = request.op, .effect = effect, .actor = options_.actor,
                                .outcome = std::string(code), .text = text, .request = std::string(line), .at = {}, .basis = basis});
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
                                            .outcome = std::string(openas::error_code::not_found), .text = text, .request = std::string(line)});
                    return;
                }
        fail(openas::Effect::read, openas::error_code::not_found, std::format("no subject here has an operation `{}` (ask `subjects`, then `describe` one)", request.op),
             openas::exit_code::failed, nearest(reachable(), request.op));
        return;
    }
    // What holds a terminal is a person's command line's to run.
    if (found->terminal && !options_.command_line) {
        fail(found->operation.effect, openas::error_code::refused,
             std::format("`{}` holds a terminal or a window while it runs: a person runs it from the command line", request.op), openas::exit_code::failed,
             ways({way_out(std::format("what `{}` takes", request.op), describing(request.op))}));
        return;
    }
    // Authority first: nothing reaches a subject undecided.
    if (options_.access) {
        // An operation whose effect is what it runs (an action of a node, a verb: `delegated`) declares the most
        // it can do; what it does this time is decided where it runs, by the same access. Here it is decided as
        // an operation that may be asked at all.
        const openas::Effect effect = found->delegated ? openas::Effect::read : found->operation.effect;
        const auto decided = options_.access->decide_with_basis(request.op, effect, found->operation.person, options_.actor, options_.session.get(), request.op);
        const openas::Decision decision = decided.decision;
        basis = decided.basis;
        if (decision == openas::Decision::refuse) {
            // What is declared is described whatever is allowed: an agent sees what else there is (a reading, a preview).
            fail(found->operation.effect, openas::error_code::refused, std::format("`{}` is not allowed here: {}", request.op, basis), openas::exit_code::failed,
                 ways({way_out(std::format("what else `{}` can do: a reading or a preview may be allowed", subject->name()), describing_subject(subject->name()))}));
            return;
        }
        if (decision == openas::Decision::ask && request.answer != "yes") {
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
    // A change is on record under the number its result carries; a reading only when it failed.
    // … recorded when the answer ends, which a subject may do at a later safe point (an action shown a frame on).
    const bool changes = found->operation.effect != openas::Effect::read;
    const std::uint64_t number = changes ? options_.facts->reserve() : 0;
    answer.fact(number);
    answer.ended([facts = options_.facts, changes, subject,
                  fact = Fact{.id = number, .subject = std::string(subject->name()), .operation = decided.op, .effect = found->operation.effect, .actor = decided.actor, .outcome = {},
                              .text = {}, .request = std::string(line), .at = {}, .basis = basis}](std::string_view code, std::string_view text) mutable {
        if (!changes && code.empty()) return;
        fact.outcome = code.empty() ? std::string("done") : std::string(code);
        fact.text = std::string(text);
        if (changes && code.empty()) fact.at = subject->recorded_at();  // where its own record has it: the two found from each other
        facts->record(std::move(fact));
    });
    subject->operate(decided.op, decided, answer);
    if (!answer.finished() && !answer.deferred()) answer.result();
}

void CatalogSubject::operate(std::string_view operation, const Request&, Answer& answer) {
    answer.fail(openas::error_code::not_found, std::format("`{}` is `{}`'s, carried here as its catalog: it runs where `{}` is held", operation, name_, name_));
}

}  // namespace meng::agent
