module meng.agent.cts;

import std;
import openas;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;

namespace meng::agent::cts {

namespace {

using mlibs::cts::Check;
using mlibs::cts::Level;

// What an agent that knows nothing reads of a subject before it can do anything (`describe`): a page, not a manual.
constexpr std::size_t first_reading = 8192;

// What a session answered to one request.
struct Answered {
    std::vector<std::string> lines;      // every record, as sent
    std::string              data;       // the first data record's line
    std::size_t              data_bytes = 0;  // … its `data`, compact
    bool                     data_empty = true;
    std::string              code, message;  // an error record's
    std::int64_t             exit = -1;      // the result's; -1: no result came
    bool                     records = true; // every line was a record (an object with a kind)
    std::vector<std::string> echoed;         // each record's `re`, as JSON ("" when it has none)
    std::vector<std::string> next;           // an error record's ways out: each one's request, as JSON
    bool                     next_whole = true;  // … and each said why
};

Answered ask(Session& session, std::string_view line) {
    Answered out;
    session.request(line, [&](std::string_view record) { out.lines.emplace_back(record); });
    for (const std::string& text : out.lines) {
        auto parsed = mlibs::json::Document::parse(text, "record");
        if (!parsed || !parsed->root().is_object() || !parsed->root()["kind"].is_string()) {
            out.records = false;
            continue;
        }
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        out.echoed.push_back(root["re"].dump());
        if (kind == "data" && out.data.empty()) {
            out.data = text;
            const auto data = root["data"];
            out.data_bytes = data.dump().size();
            out.data_empty = !data || data.is_null() || ((data.is_object() || data.is_array()) && data.size() == 0) || data.text() == "";
        }
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.message = root["text"].text().value_or("");
            for (const auto& way : root["next"].items()) {
                out.next.push_back(way["request"].dump());
                if (way["why"].text().value_or("").empty() || !way["request"].is_object()) out.next_whole = false;
            }
        }
        if (kind == "result") out.exit = root["exitCode"].integer().value_or(-1);
    }
    return out;
}

// The operation a request names ("" when it is no request).
std::string operation_of(std::string_view line) {
    auto parsed = mlibs::json::Document::parse(line, "request");
    return parsed ? parsed->root()["op"].text().value_or("") : std::string{};
}

const meng::agent::control::CatalogEntry* entry_of(const Subject& subject, std::string_view operation) {
    for (const meng::agent::control::CatalogEntry& entry : subject.operations())
        if (entry.operation.name == operation) return &entry;
    return nullptr;
}

// A request the probe gives for a capability its subject says it has: said so when it gives none.
bool shown(Check& check, std::string_view request, std::string_view what, const Subject& subject, std::source_location at = std::source_location::current()) {
    if (request.empty()) return check.that(false, std::format("the subject says it can, and its probe names no request that shows it: {}", what), at);
    const std::string operation = operation_of(request);
    return check.that(entry_of(subject, operation) != nullptr, std::format("{}: `{}` is not in the subject's catalog", what, operation), at);
}

std::string hex(std::uint64_t hash) { return std::format("{:016x}", hash); }

void catalog_complete(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    const std::string name(subject->name());
    check.that(!name.empty() && name.find('.') == std::string::npos, "a subject has a name, one word of an address");
    check.that(subject->interface_name().find('@') != std::string_view::npos, "the interface its operations speak says its version (`name@version`)");
    const auto operations = subject->operations();
    check.that(!operations.empty(), "what it can do is its catalog: it has operations");
    std::set<std::string_view> names;
    for (const meng::agent::control::CatalogEntry& entry : operations) {
        const std::string_view operation = entry.operation.name;
        check.that(operation.starts_with(name + "."), std::format("`{}` is addressed under its subject (`{}.…`)", operation, name));
        check.that(names.insert(operation).second, std::format("`{}` is listed once", operation));
        check.that(!entry.summary.empty(), std::format("`{}` says what it does", operation));
        if (entry.operation.effect == openas::Effect::read) check.that(entry.undo.empty(), std::format("`{}` reads: there is nothing to undo", operation));
        if (entry.operation.effect == openas::Effect::reversible)
            check.that(!entry.undo.empty(), std::format("`{}` can be taken back: it says how", operation));
        for (const meng::agent::control::Parameter& parameter : entry.parameters)
            check.that(!parameter.name.empty() && !parameter.type.empty(), std::format("`{}`: a parameter has a name and a type", operation));
    }

    // The same, as an agent finds it out.
    SubjectSession session({subject.get()});
    const Answered who = ask(session, R"({"op":"subjects"})");
    check.that(who.exit == 0 && who.data.contains(std::format("\"name\":\"{}\"", name)), "`subjects` names it");
    const Answered described = ask(session, std::format(R"({{"op":"describe","subject":"{}"}})", name));
    check.that(described.exit == 0, "`describe` answers");
    if (auto parsed = mlibs::json::Document::parse(described.data, "record")) {
        const auto listed = parsed->root()["data"]["operations"];
        check.equal(listed.size(), operations.size(), "`describe` lists the catalog");
        for (std::size_t index = 0; index < std::min(listed.size(), operations.size()); ++index) {
            check.that(listed[index]["name"].text() == operations[index].operation.name, std::format("`describe` names `{}`", operations[index].operation.name));
            check.that(listed[index]["effect"].text() == openas::name(operations[index].operation.effect),
                       std::format("`describe` gives `{}` its declared effect", operations[index].operation.name));
        }
    }
    for (const meng::agent::control::CatalogEntry& entry : operations) {
        const Answered one = ask(session, std::format(R"({{"op":"describe","operation":"{}"}})", entry.operation.name));
        check.that(one.exit == 0 && one.data.contains("\"parameters\""), std::format("`{}` is described whole when asked for", entry.operation.name));
    }
    if (const std::string_view listing = subject->listing(); !listing.empty()) {
        check.that(mlibs::json::Document::parse(listing, "listing").has_value(), "the catalog's listing is JSON");
        for (const meng::agent::control::CatalogEntry& entry : operations)
            check.that(listing.contains(std::format("\"{}\"", entry.operation.name)), std::format("the listing has `{}`", entry.operation.name));
    }
    check.evidence("operations", std::to_string(operations.size()));
}

void catalog_stable(const Probe& probe, Check& check) {
    const auto first = probe.make(), second = probe.make();
    check.that(first->state_hash() != 0, "a subject has a state: its hash is not 0");
    check.equal(hex(first->state_hash()), hex(second->state_hash()), "made twice, the same state");
    SubjectSession one({first.get()}), two({second.get()});
    const std::string describe = std::format(R"({{"op":"describe","subject":"{}"}})", first->name());
    for (const std::string_view request : {std::string_view{R"({"op":"subjects"})"}, std::string_view{describe}}) {
        const Answered here = ask(one, request), there = ask(two, request);
        check.that(here.lines == there.lines, std::format("{}: the same answer from each, byte for byte", request));
        check.that(ask(one, request).lines == here.lines, std::format("{}: asked again, the same answer", request));
    }
    check.evidence("state", hex(first->state_hash()));
}

void read_pure(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.read, "a request that reads", *subject)) return;
    const auto* entry = entry_of(*subject, operation_of(probe.read));
    check.that(entry->operation.effect == openas::Effect::read, std::format("`{}` is declared a read", entry->operation.name));
    SubjectSession session({subject.get()});
    const std::uint64_t before = subject->state_hash();
    const Answered first = ask(session, probe.read), second = ask(session, probe.read);
    check.that(first.exit == 0 && !first.data_empty, "a reading answers its data");
    check.equal(hex(subject->state_hash()), hex(before), "a reading leaves the state as it was");
    check.that(first.lines == second.lines, "read twice with nothing between: the same answer");
}

void preview_untouched(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.preview, "a request that previews", *subject)) return;
    SubjectSession session({subject.get()});
    const std::uint64_t before = subject->state_hash();
    const Answered previewed = ask(session, probe.preview);
    check.that(previewed.exit == 0 && !previewed.data_empty, "a preview answers what would be");
    check.equal(hex(subject->state_hash()), hex(before), "after a preview the state is as it was");
}

void undo_returns(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.change, "a request that changes it", *subject) || !shown(check, probe.undo, "a request that takes the change back", *subject)) return;
    SubjectSession session({subject.get()});
    const std::uint64_t before = subject->state_hash();
    check.that(ask(session, probe.change).exit == 0, "the change runs");
    check.that(subject->state_hash() != before, "the change changed the state");
    check.that(ask(session, probe.undo).exit == 0, "taking it back runs");
    check.equal(hex(subject->state_hash()), hex(before), "taken back, the state is the one before");
}

void time_replays(const Probe& probe, Check& check) {
    const auto first = probe.make(), second = probe.make();
    if (!check.that(!probe.script.empty(), "the subject says it has time, and its probe gives no requests that play it on")) return;
    SubjectSession one({first.get()}), two({second.get()});
    const std::uint64_t before = first->state_hash();
    for (const std::string& request : probe.script) {
        if (!shown(check, request, "a request of the script", *first)) return;
        const Answered here = ask(one, request), there = ask(two, request);
        check.that(here.exit == 0, std::format("{} runs", request));
        check.that(here.lines == there.lines, std::format("{}: the same answer on each, byte for byte", request));
        check.equal(hex(first->state_hash()), hex(second->state_hash()), std::format("after {}: the same state", request));
    }
    check.that(first->state_hash() != before, "the requests played it on");
    check.evidence("state", hex(first->state_hash()));
}

void source_chain(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.source, "a request from something it put out to what made it", *subject)) return;
    SubjectSession session({subject.get()});
    const Answered traced = ask(session, probe.source);
    check.that(traced.exit == 0 && !traced.data_empty, "what it put out is traced to what made it: the chain is not empty");
}

inline constexpr std::string_view actor_id = "contract-cts-actor";

void actor_recorded(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.change, "a request that changes it", *subject) || !shown(check, probe.explain, "a request that explains the change", *subject)) return;
    SubjectSession session({subject.get()}, {.actor = {openas::Kind::agent, std::string(actor_id), {}}});
    check.that(ask(session, probe.change).exit == 0, "the change runs");
    const Answered explained = ask(session, probe.explain);
    check.that(explained.exit == 0 && explained.data.contains(actor_id), "the record of the change names who made it: the session's actor");
}

void authority_first(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    const std::string_view request = subject->capabilities().control ? std::string_view{probe.change} : std::string_view{probe.read};
    if (!shown(check, request, "a request to refuse", *subject)) return;
    // A user who allows nothing of this subject.
    meng::agent::control::Policy nothing;
    nothing.user.operations = std::vector<std::string>{std::format("{}.nothing-is-allowed", subject->name())};
    SubjectSession refusing({subject.get()}, {.access = std::make_shared<meng::agent::control::Access>(nothing)});
    const std::uint64_t before = subject->state_hash();
    const Answered refused = ask(refusing, request);
    check.equal(refused.code, std::string(openas::error_code::refused), "what the policy refuses is answered `refused`");
    check.that(refused.exit != 0, "a refusal is not a success");
    check.that(refused.data.empty(), "a refused request answers no data");
    check.equal(hex(subject->state_hash()), hex(before), "a refused request did not run");
    // The same request with nobody refusing: it was the policy's doing.
    SubjectSession open({subject.get()});
    check.that(ask(open, request).exit == 0, "the same request, allowed, runs");
}

void observe_budget(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.budgeted, "a reading asked within a budget", *subject)) return;
    if (!check.that(probe.budget > 0, "the probe says the budget it asks within")) return;
    SubjectSession session({subject.get()});
    const Answered seen = ask(session, probe.budgeted);
    check.that(seen.exit == 0 && !seen.data_empty, "a reading within a budget still answers");
    check.that(seen.data_bytes <= probe.budget, std::format("the answer is within the budget: {} bytes of {}", seen.data_bytes, probe.budget));
    check.evidence("bytes", std::format("{} of {}", seen.data_bytes, probe.budget));
}

void errors_structured(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    SubjectSession session({subject.get()});
    const std::uint64_t before = subject->state_hash();
    const Answered unknown = ask(session, std::format(R"({{"op":"{}.no-such-operation","re":41}})", subject->name()));
    check.equal(unknown.code, std::string(openas::error_code::not_found), "an operation it has not is `not-found`");
    check.that(!unknown.message.empty() && unknown.exit > 0, "an error says what is wrong, and its result is not a success");
    check.that(unknown.records && std::ranges::all_of(unknown.echoed, [](const std::string& re) { return re == "41"; }), "every record echoes the request's `re`");
    const Answered garbled = ask(session, "{\"op\":");
    check.equal(garbled.code, std::string(openas::error_code::invalid_argument), "a line that is no request is `invalid-argument`");
    check.that(garbled.records && garbled.exit > 0, "and is still answered in records, ending in a result");
    check.equal(hex(subject->state_hash()), hex(before), "neither touched the state");
}

void causes_explained(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    if (!shown(check, probe.change, "a request that changes it", *subject) || !shown(check, probe.explain, "a request that explains the change", *subject)) return;
    SubjectSession session({subject.get()});
    check.that(ask(session, probe.change).exit == 0, "the change runs");
    const std::uint64_t after = subject->state_hash();
    const Answered explained = ask(session, probe.explain);
    check.that(explained.exit == 0 && !explained.data_empty, "a change on record is explained: its chain of causes is not empty");
    check.equal(hex(subject->state_hash()), hex(after), "explaining leaves the state as it was");
}

// 9 it guides itself: what it is and the tasks to begin with are its catalog's, and run as they are written.
void guide_runs(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    const meng::agent::control::Guide guide = subject->guide();
    check.that(!guide.about.empty(), "it says what it is, in a line (the catalog's doc)");
    check.that(!guide.tasks.empty(), "it has tasks to begin with (the catalog's tasks)");
    {
        SubjectSession session({subject.get()});
        const Answered described = ask(session, std::format(R"({{"op":"describe","subject":"{}"}})", subject->name()));
        if (auto parsed = mlibs::json::Document::parse(described.data, "record")) {
            const auto data = parsed->root()["data"];
            check.that(data["about"].text() == guide.about, "`describe` says what it is");
            check.equal(data["tasks"].size(), guide.tasks.size(), "`describe` gives the tasks to begin with");
        }
        // The first reading is short whatever the catalog holds, and what it leaves out is one request away.
        check.that(described.data_bytes <= first_reading, std::format("`describe` is a first reading: {} bytes of at most {}", described.data_bytes, first_reading));
        check.evidence("describe bytes", std::to_string(described.data_bytes));
        for (const meng::agent::control::Task& task : guide.tasks) {
            const Answered whole = ask(session, std::format(R"({{"op":"describe","task":"{}","subject":"{}"}})", task.name, subject->name()));
            check.that(whole.exit == 0 && (task.doc.empty() || whole.data.contains("\"doc\":")), std::format("task `{}` is told whole when it is asked for", task.name));
        }
    }
    std::size_t steps = 0;
    for (const meng::agent::control::Task& task : guide.tasks) {
        check.that(!task.name.empty() && !task.summary.empty() && !task.steps.empty(), std::format("task `{}` says what it gets done and has the requests that do it", task.name));
        // Each task from the beginning: on a subject as it is made, with those beside it.
        const auto fresh = probe.make();
        std::vector<Subject*> here{fresh.get()};
        if (probe.beside) std::ranges::copy(probe.beside(*fresh), std::back_inserter(here));
        SubjectSession session(here);
        for (const std::string_view step : task.steps) {
            ++steps;
            const bool named = std::ranges::any_of(here, [&](const Subject* subject) { return entry_of(*subject, operation_of(step)) != nullptr; });
            if (!check.that(named, std::format("task `{}`: {} is a request of the catalog, or of a subject beside it", task.name, step))) continue;
            const Answered answered = ask(session, step);
            check.that(answered.exit == 0, std::format("task `{}`: {} runs as written ({} {})", task.name, step, answered.code, answered.message));
        }
    }
    std::size_t examples = 0;
    for (const meng::agent::control::CatalogEntry& entry : subject->operations()) {
        const bool needs = std::ranges::any_of(entry.parameters, [](const meng::agent::control::Parameter& parameter) { return !parameter.optional; });
        if (needs) check.that(!entry.examples.empty(), std::format("`{}` needs arguments: it shows a request of it (an example, or a step of a task)", entry.operation.name));
        for (const std::string_view example : entry.examples) {
            ++examples;
            check.that(operation_of(example) == entry.operation.name, std::format("`{}`: its example is a request of it", entry.operation.name));
            const auto fresh = probe.make();
            SubjectSession session({fresh.get()});
            const Answered answered = ask(session, example);
            // Well formed, whatever it is sent to: it may name a node, a handle or a place this subject has not
            // (`not-found`, a precondition), and is never a request that could not be accepted anywhere.
            check.that(answered.code != openas::error_code::invalid_argument,
                       std::format("`{}`: {} is well formed ({} {})", entry.operation.name, example, answered.code, answered.message));
        }
    }
    // What to send next after an operation (`next`) is a request of the catalog; given with a result, it runs.
    std::size_t follows = 0;
    for (const meng::agent::control::CatalogEntry& entry : subject->operations())
        for (const meng::agent::control::Way& way : entry.next) {
            ++follows;
            check.that(!way.why.empty() && entry_of(*subject, operation_of(way.request)) != nullptr, std::format("`{}`: what is sent next, {}, is a request of the catalog, with why", entry.operation.name, way.request));
        }
    if (!probe.change.empty())
        if (const auto* changing = entry_of(*subject, operation_of(probe.change)); changing && !changing->next.empty()) {
            const auto fresh = probe.make();
            SubjectSession session({fresh.get()});
            const Answered changed = ask(session, probe.change);
            auto parsed = mlibs::json::Document::parse(changed.lines.empty() ? std::string_view{} : std::string_view{changed.lines.back()}, "record");
            if (check.that(changed.exit == 0 && parsed.has_value(), "the change runs")) {
                const auto next = parsed->root()["next"];
                check.equal(next.size(), changing->next.size(), "done, the change says what to send next (`next`, with its result)");
                for (const auto& way : next.items()) check.that(ask(session, way["request"].dump()).exit == 0, std::format("{} runs as given", way["request"].dump()));
            }
        }
    check.evidence("follows", std::to_string(follows));
    check.evidence("tasks", std::to_string(guide.tasks.size()));
    check.evidence("steps", std::to_string(steps));
    check.evidence("examples", std::to_string(examples));
}

// 10 every error carries a way out: requests to send as they are.
void errors_next(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    SubjectSession session({subject.get()});
    const std::uint64_t before = subject->state_hash();
    // What `next` holds is sent as it is: a session's own request runs; any other is a request of the catalog.
    const auto leads = [&](const Answered& answered, std::string_view what) {
        if (!check.that(!answered.next.empty() && answered.next_whole, std::format("{}: the error carries its ways out (`next`), each with why", what))) return;
        for (const std::string& request : answered.next) {
            const std::string operation = operation_of(request);
            if (operation == "describe" || operation == "subjects")
                check.that(ask(session, request).exit == 0, std::format("{}: {} runs as given", what, request));
            else
                check.that(entry_of(*subject, operation) != nullptr, std::format("{}: {} is a request of the catalog", what, request));
        }
    };
    leads(ask(session, "{\"op\":"), "a line that is no request");
    leads(ask(session, R"({"op":"describe","subject":"nobody-here"})"), "a subject that is not here");
    std::size_t misspelt = 0, lacking = 0;
    for (const meng::agent::control::CatalogEntry& entry : subject->operations()) {
        const std::string_view name = entry.operation.name;
        // A letter short of its name, when that is no other operation's.
        if (const std::string_view near = name.substr(0, name.size() - 1); !near.ends_with('.') && entry_of(*subject, near) == nullptr) {
            const Answered answered = ask(session, std::format(R"({{"op":"{}"}})", near));
            check.equal(answered.code, std::string(openas::error_code::not_found), std::format("`{}` is no operation", near));
            leads(answered, near);
            check.that(std::ranges::any_of(answered.next, [&](const std::string& request) { return request.contains(std::format("\"{}\"", name)); }),
                       std::format("`{}`: the ways out name `{}`", near, name));
            ++misspelt;
        }
        // Without what it needs.
        if (std::ranges::any_of(entry.parameters, [](const meng::agent::control::Parameter& parameter) { return !parameter.optional; })) {
            const Answered answered = ask(session, std::format(R"({{"op":"{}"}})", name));
            check.equal(answered.code, std::string(openas::error_code::invalid_argument), std::format("`{}` without what it needs is `invalid-argument`", name));
            leads(answered, std::format("`{}` without what it needs", name));
            ++lacking;
        }
    }
    check.equal(hex(subject->state_hash()), hex(before), "none of them touched the state");
    check.evidence("misspelt", std::to_string(misspelt));
    check.evidence("lacking", std::to_string(lacking));
}

// 12 what it can do is found by intent: asked for in its own words, each operation and task is among the first.
void find_own(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    SubjectSession session({subject.get()});
    const std::uint64_t before = subject->state_hash();
    // Where `name` stands in what a query finds (from 1; 0: not among them), and that each has requests.
    const auto place = [&](std::string_view query, std::string_view kind, std::string_view name) -> std::size_t {
        const Answered answered = ask(session, std::format(R"({{"op":"find","q":{},"limit":3}})", json_text(query)));
        auto parsed = mlibs::json::Document::parse(answered.data, "record");
        if (!check.that(answered.exit == 0 && parsed.has_value(), std::format("`find` answers ({})", query))) return 0;
        const auto found = parsed->root()["data"]["found"];
        std::size_t at = 0;
        for (std::size_t index = 0; index < found.size(); ++index) {
            check.that(found[index]["requests"].size() > 0 && !found[index]["summary"].text().value_or("").empty(), std::format("what `find` gives has a line and requests ({})", query));
            if (!at && found[index]["kind"].text() == kind && found[index]["name"].text() == name) at = index + 1;
        }
        return at;
    };
    std::size_t first = 0, asked = 0;
    for (const meng::agent::control::CatalogEntry& entry : subject->operations()) {
        const std::size_t at = place(entry.summary, "operation", entry.operation.name);
        check.that(at != 0, std::format("`{}` is among the first three found by what it says it does", entry.operation.name));
        first += at == 1;
        ++asked;
    }
    for (const meng::agent::control::Task& task : subject->guide().tasks) {
        const std::size_t at = place(task.summary, "task", task.name);
        check.that(at != 0, std::format("task `{}` is among the first three found by what it gets done", task.name));
        first += at == 1;
        ++asked;
    }
    // What its content names is found by name, and leads to a request of the catalog.
    const std::vector<Term> terms = subject->terms();
    for (std::size_t index = 0; index < std::min<std::size_t>(terms.size(), 8); ++index) {
        check.that(place(terms[index].name, terms[index].kind, terms[index].name) != 0, std::format("{} `{}` is found by its name", terms[index].kind, terms[index].name));
        check.that(entry_of(*subject, operation_of(terms[index].request)) != nullptr, std::format("{} `{}` leads to a request of the catalog", terms[index].kind, terms[index].name));
    }
    // Nothing found says so, and where to look.
    const Answered nothing = ask(session, R"({"op":"find","q":"zzqxv wwkpj"})");
    if (auto parsed = mlibs::json::Document::parse(nothing.data, "record"); check.that(nothing.exit == 0 && parsed.has_value(), "words nothing here has are answered, not failed")) {
        const auto data = parsed->root()["data"];
        check.that(data["found"].size() == 0 && data["next"].size() > 0, "nothing found, and where to look instead (`next`)");
        for (const auto& way : data["next"].items()) check.that(ask(session, way["request"].dump()).exit == 0, std::format("{} runs as given", way["request"].dump()));
    }
    const Answered lacking = ask(session, R"({"op":"find"})");
    check.that(lacking.code == openas::error_code::invalid_argument && !lacking.next.empty(), "`find` without what is wanted is `invalid-argument`, with a way out");
    check.equal(hex(subject->state_hash()), hex(before), "finding touched nothing");
    check.evidence("asked", std::to_string(asked));
    check.evidence("first", std::to_string(first));
    check.evidence("terms", std::to_string(terms.size()));
}

// 11 what was asked is a fact: a change and a failure are each on record, under the number the result carries.
void log_fact(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    SubjectSession session({subject.get()}, {.actor = {openas::Kind::agent, std::string(actor_id), {}}});
    // The number a request's result carries (0: none).
    const auto number = [](const Answered& answered) -> std::int64_t {
        if (answered.lines.empty()) return 0;
        auto parsed = mlibs::json::Document::parse(answered.lines.back(), "record");
        return parsed ? parsed->root()["fact"].integer().value_or(0) : 0;
    };
    // The facts on record, by number.
    const auto on_record = [&](std::string_view asked) {
        std::map<std::int64_t, std::string> out;
        const Answered answered = ask(session, asked);
        check.that(answered.exit == 0, std::format("{} answers", asked));
        if (auto parsed = mlibs::json::Document::parse(answered.data, "record"))
            for (const auto& fact : parsed->root()["data"]["facts"].items()) out.emplace(fact["fact"].integer().value_or(0), fact.dump());
        return out;
    };
    // A failure: a name that is no operation's.
    const std::string missing = std::format("{}.no-such-operation", subject->name());
    const std::int64_t failed = number(ask(session, std::format(R"({{"op":"{}"}})", missing)));
    check.that(failed > 0, "a request that failed is answered with the number it is on record as (`fact`, with its result)");
    std::int64_t changed = 0;
    std::string changing;
    if (subject->capabilities().control && shown(check, probe.change, "a request that changes it", *subject)) {
        changing = operation_of(probe.change);
        const Answered answered = ask(session, probe.change);
        changed = number(answered);
        check.that(answered.exit == 0 && changed > failed, "a change is answered with its number, after the one before");
    }
    if (!probe.read.empty() && entry_of(*subject, operation_of(probe.read)) != nullptr) check.that(number(ask(session, probe.read)) == 0, "a reading that answers is no fact");
    const std::uint64_t before = subject->state_hash();
    const auto facts = on_record(R"({"op":"log"})");
    if (const auto found = facts.find(failed); check.that(found != facts.end(), "the failure is on record under its number"))
        check.that(found->second.contains(std::format("\"operation\":\"{}\"", missing)) && found->second.contains("\"outcome\":\"not-found\"") && found->second.contains(actor_id),
                   "its record says what was asked, how it ended, and who asked");
    if (changed > 0)
        if (const auto found = facts.find(changed); check.that(found != facts.end(), "the change is on record under its number"))
            check.that(found->second.contains(std::format("\"operation\":\"{}\"", changing)) && found->second.contains("\"outcome\":\"done\"") && found->second.contains(actor_id) &&
                           found->second.contains("\"request\":{"),
                       "its record says what was asked — the request itself — how it ended, and who asked");
    // A subject that explains its changes keeps a record of its own: the fact says where the change is in it
    // (`at`), and what `explain` answers has that place — one change, found from either.
    if (changed > 0 && subject->capabilities().causes && !probe.explain.empty())
        if (auto parsed = mlibs::json::Document::parse(facts.at(changed), "fact")) {
            const auto at = parsed->root()["at"];
            if (check.that(at.is_object() && at.size() > 0, "the change's fact says where the subject's own record has it (`at`)")) {
                const Answered explained = ask(session, probe.explain);
                for (const auto& [key, value] : at.members())
                    check.that(explained.data.contains(std::format("\"{}\":{}", key, value.dump())),
                               std::format("what `explain` answers has the change at the same place ({}: {})", key, value.dump()));
            }
        }
    // Asked by what they are about.
    check.that(on_record(R"({"op":"log","failed":true})").contains(failed) && !on_record(R"({"op":"log","failed":true})").contains(changed), "asked for what failed: the failure, not the change");
    check.that(!on_record(std::format(R"({{"op":"log","since":{}}})", failed)).contains(failed), "asked for what came after a number: not that one");
    check.that(on_record(R"({"op":"log"})") == facts, "asked again with nothing between: the same facts");
    check.equal(hex(subject->state_hash()), hex(before), "reading the record touched nothing");
    check.evidence("facts", std::to_string(facts.size()));
}

struct Entry {
    std::string_view              id;
    Level                         level;
    std::vector<std::string_view> needs;
    void (*body)(const Probe&, Check&);
};

// Where participants are (D-419): one points and selects and another reads it; a person's place is theirs until they
// agree; nothing of it touches the subject; and in a designed subject a request that names an address moves its
// asker's pointer there.
void presence_told(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    const auto book = std::make_shared<Presence>();
    SubjectSession mine({subject.get()}, {.actor = {openas::Kind::agent, std::string(actor_id), {}}, .presence = book});
    SubjectSession other({subject.get()}, {.actor = {openas::Kind::agent, "contract-cts-other", {}}, .presence = book});
    const std::uint64_t before = subject->state_hash();
    const std::string named = json_text(subject->name());
    check.that(ask(mine, std::format(R"({{"op":"point","subject":{},"at":"contract/thing","place":[1,2]}})", named)).exit == 0, "a participant points");
    check.that(ask(mine, std::format(R"({{"op":"select","subject":{},"at":["contract/chosen"]}})", named)).exit == 0, "and selects");
    const Answered seen = ask(other, R"({"op":"presence"})");
    check.that(seen.exit == 0 && seen.data.contains(actor_id) && seen.data.contains("contract/thing") && seen.data.contains("contract/chosen"),
               "another reads where it points and what it has selected");
    book->point("person:contract-cts-person", Pointed{.target = {std::string(subject->name()), "contract/theirs"}, .place = {}, .time = {}, .doing = {}}, 1);
    const Answered unasked = ask(other, R"({"op":"presence"})");
    check.that(!unasked.data.contains("contract/theirs") && unasked.data.contains("\"withheld\":1"), "a person's place is not told unasked, and that it is withheld is said");
    const Answered named_them = ask(other, R"({"op":"presence","of":"person:contract-cts-person"})");
    check.equal(named_them.code, std::string(openas::error_code::needs_answer), "asked for by name it needs their answer");
    check.that(!named_them.next.empty() && named_them.next_whole, "with a way on");
    const Answered agreed = ask(other, R"({"op":"presence","of":"person:contract-cts-person","answer":"yes"})");
    check.that(agreed.exit == 0 && agreed.data.contains("contract/theirs"), "once they agree it is told");
    check.equal(hex(subject->state_hash()), hex(before), "pointing and selecting touch nothing of the subject");
    if (!subject->design()) return;
    const Answered tree = ask(mine, std::format(R"({{"op":"tree","subject":{}}})", named));
    std::string first;
    if (auto parsed = mlibs::json::Document::parse(tree.data, "record"); parsed && parsed->root()["data"]["nodes"].size() > 0)
        first = parsed->root()["data"]["nodes"][0]["address"].text().value_or("");
    if (!check.that(!first.empty(), "a designed subject's tree gives a node to read")) return;
    check.that(ask(mine, std::format(R"({{"op":"props","subject":{},"at":{}}})", named, json_text(first))).exit == 0, "a node is read");
    const Participant* moved = book->of(std::format("agent:{}", actor_id));
    check.that(moved && moved->pointer && moved->pointer->target.at == first && moved->pointer->doing == "props",
               "the request that named an address moved its asker's pointer there");
}

// Who asks is the request's `actor` (D-419): the one named on a connection is the one that selects, and whose a
// transaction is; a person is not named over an agent's connection.
void actor_asked(const Probe& probe, Check& check) {
    const auto subject = probe.make();
    const auto book = std::make_shared<Presence>();
    SubjectSession session({subject.get()}, {.actor = {openas::Kind::agent, std::string(actor_id), {}}, .presence = book});
    const std::string named = json_text(subject->name());
    const auto selects = [&](std::string_view actor) {
        return ask(session, std::format(R"({{"op":"select","actor":{},"subject":{},"at":"contract/chosen"}})", json_text(actor), named));
    };
    check.that(selects("agent:contract-cts-named").exit == 0, "a request names who asks");
    const Participant* one = book->of("agent:contract-cts-named");
    check.that(one && one->selection.size() == 1 && !book->of(std::format("agent:{}", actor_id)), "and what it says is that one's");
    const Answered posed = selects("person:contract-cts-person");
    check.equal(posed.code, std::string(openas::error_code::refused), "a person is not named over an agent's connection");
    check.that(!book->of("person:contract-cts-person"), "nothing is said as them");
    check.that(!posed.next.empty() && posed.next_whole, "with a way on");
    check.that(ask(session, R"({"op":"begin","actor":"agent:contract-cts-named"})").exit == 0, "a transaction is begun by who asks");
    check.equal(ask(session, R"({"op":"commit"})").code, std::string(openas::error_code::not_found), "another does not end it");
    check.that(ask(session, R"({"op":"discard","actor":"agent:contract-cts-named"})").exit == 0, "its own does");
    // A name never raises: over a connection held to observing, a change asked in another's name does not run.
    if (!subject->capabilities().control || probe.change.empty()) return;
    const auto held = probe.make();
    const auto* changing = entry_of(*held, operation_of(probe.change));
    if (!changing || changing->operation.effect == openas::Effect::read) return;
    const auto levels = std::make_shared<meng::agent::control::Levels>();
    levels->agents.emplace(std::format("agent:{}", actor_id), meng::agent::control::Level::observe);
    SubjectSession narrowed({held.get()}, {.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::Policy{}),
                                           .actor = {openas::Kind::agent, std::string(actor_id), {}},
                                           .levels = levels});
    const std::uint64_t before = held->state_hash();
    const Answered raised = ask(narrowed, std::format(R"({{"actor":"agent:contract-cts-named",{})", std::string_view(probe.change).substr(probe.change.find('{') + 1)));
    check.equal(raised.code, std::string(openas::error_code::refused), "a name never raises: what this connection may not do is refused under another's name");
    check.equal(hex(held->state_hash()), hex(before), "and nothing ran");
}

// The eight properties and the norms over them (D-186: 9 it guides itself, 10 every error carries a way out, 11 what was asked is a fact, 12 found by intent), as cases.
const std::vector<Entry>& entries() {
    static const std::vector<Entry> all{
        // 1 one source: what it can do is its catalog; what can be named has a stable address.
        {"agent.catalog.complete", Level::semantic, {}, catalog_complete},
        {"agent.catalog.stable", Level::exact, {}, catalog_stable},
        // 2 transactional: a preview leaves the state; what is taken back is back.
        {"agent.preview.untouched", Level::exact, {"preview"}, preview_untouched},
        {"agent.undo.returns", Level::exact, {"control", "undo"}, undo_returns},
        // 3 deterministic: time is its own; the same requests are the same bits.
        {"agent.time.replays", Level::exact, {"time"}, time_replays},
        // 4 what it puts out is traced to what made it.
        {"agent.source.chain", Level::semantic, {"provenance"}, source_chain},
        // 5 who acted is in the model.
        {"agent.actor.recorded", Level::semantic, {"control", "causes"}, actor_recorded},
        // 6 authority at the core: nothing runs undecided.
        {"agent.authority.first", Level::exact, {}, authority_first},
        // 7 observation made for an agent: a reading is pure, and within the budget asked.
        {"agent.read.pure", Level::exact, {"observation"}, read_pure},
        {"agent.observe.budget", Level::semantic, {"observation", "budget"}, observe_budget},
        // 8 the working details: errors with a code, requests answered in records, a change explained.
        {"agent.errors.structured", Level::semantic, {}, errors_structured},
        {"agent.causes.explained", Level::semantic, {"control", "causes"}, causes_explained},
        // 9 it guides itself (D-186): what it is and the tasks to begin with, each running as written.
        {"agent.guide.runs", Level::semantic, {}, guide_runs},
        // 10 every error carries a way out.
        {"agent.errors.next", Level::semantic, {}, errors_next},
        // 11 what was asked is a fact on record.
        {"agent.log.fact", Level::semantic, {}, log_fact},
        // 12 what it can do is found by intent.
        {"agent.find.own", Level::semantic, {}, find_own},
        // 13 where participants are (D-419).
        {"agent.presence.told", Level::semantic, {}, presence_told},
        {"agent.actor.asked", Level::semantic, {}, actor_asked},
    };
    return all;
}

}  // namespace

bool has(const Capabilities& capabilities, std::string_view capability) noexcept {
    if (capability == "observation") return capabilities.observation;
    if (capability == "budget") return capabilities.budget;
    if (capability == "control") return capabilities.control;
    if (capability == "time") return capabilities.time;
    if (capability == "causes") return capabilities.causes;
    if (capability == "provenance") return capabilities.provenance;
    if (capability == "preview") return capabilities.preview;
    if (capability == "history") return capabilities.history;
    // What it changed is taken back by its history (undo) or by its time (a seek to before it).
    if (capability == "undo") return capabilities.history || capabilities.time;
    return false;
}

std::vector<std::string> unsupported(const Capabilities& capabilities) {
    std::vector<std::string> out;
    for (const Entry& entry : entries())
        if (std::ranges::any_of(entry.needs, [&](std::string_view need) { return !has(capabilities, need); })) out.emplace_back(entry.id);
    return out;
}

std::size_t case_count() noexcept { return entries().size(); }

void declare(const Probe& probe, mlibs::cts::Against who, std::source_location at) {
    // What it cannot do is what it says it cannot: its own capabilities, asked once.
    const Capabilities capabilities = probe.make()->capabilities();
    if (who.subject.empty()) who.subject = std::string(probe.make()->name());
    if (!who.has) who.has = [capabilities](std::string_view capability) { return has(capabilities, capability); };
    mlibs::cts::against(
        std::move(who),
        [&probe, at] {
            for (const Entry& entry : entries())
                mlibs::cts::declare({.id = std::string(entry.id), .contract = std::string(contract), .level = entry.level,
                                     .needs = {entry.needs.begin(), entry.needs.end()},
                                     .body = [&probe, body = entry.body](Check& check) { body(probe, check); }},
                                    at);
        },
        at);
}

void declare_sources(const SourcesProbe& probe, mlibs::cts::Against who, std::source_location at) {
    // Every source's texts with these put over them (an edit as Sources::apply takes it: the whole design).
    const auto with = [](std::map<std::string, std::string> texts, const std::map<std::string, std::string>& over) {
        for (const auto& [path, text] : over) texts[path] = text;
        return texts;
    };
    mlibs::cts::against(
        std::move(who),
        [&probe, with, at] {
            const std::string_view of = sources_contract;
            mlibs::cts::declare({.id = "sources.read.stable", .contract = std::string(of), .level = Level::exact, .body = [&probe](Check& check) {
                                     const auto sources = probe.make();
                                     check.that(sources->texts() == sources->texts(), "its texts read the same twice");
                                     check.equal(sources->state(), sources->state(), "its state, twice");
                                 }},
                                at);
            mlibs::cts::declare({.id = "sources.apply.own", .contract = std::string(of), .level = Level::exact, .body = [&probe](Check& check) {
                                     const auto sources = probe.make();
                                     const auto texts = sources->texts();
                                     const std::string state = sources->state();
                                     check.that(sources->apply(texts, Sources::Reason::edit).has_value(), "its own texts are taken");
                                     check.that(sources->texts() == texts, "and nothing of them changed");
                                     check.equal(sources->state(), state, "nor its state");
                                 }},
                                at);
            mlibs::cts::declare({.id = "sources.apply.change", .contract = std::string(of), .level = Level::exact, .body = [&probe, with](Check& check) {
                                     const auto sources = probe.make();
                                     const auto before = sources->texts();
                                     const std::string state = sources->state();
                                     if (!check.that(!probe.change.empty(), "the probe gives an edit that reads")) return;
                                     const auto applied = sources->apply(with(before, probe.change), Sources::Reason::edit);
                                     if (!check.that(applied.has_value(), applied ? "the edit is taken" : applied.error())) return;
                                     for (const auto& [path, text] : probe.change) check.equal(sources->texts()[path], text, std::format("{} as edited", path));
                                     if (!state.empty()) check.that(sources->state() != state, "what runs is not what ran before");
                                     // Taken back: the texts before, the state before.
                                     check.that(sources->apply(before, Sources::Reason::undo).has_value(), "the texts before are taken back");
                                     check.that(sources->texts() == before, "every text as it was");
                                     check.equal(sources->state(), state, "the state as it was");
                                 }},
                                at);
            mlibs::cts::declare({.id = "sources.apply.refused", .contract = std::string(of), .level = Level::exact, .body = [&probe, with](Check& check) {
                                     const auto sources = probe.make();
                                     const auto before = sources->texts();
                                     const std::string state = sources->state();
                                     if (!check.that(!probe.refused.empty(), "the probe gives an edit that does not read")) return;
                                     const auto applied = sources->apply(with(before, probe.refused), Sources::Reason::edit);
                                     check.that(!applied.has_value() && !applied.error().empty(), "it is refused, saying why");
                                     check.that(sources->texts() == before, "nothing of the texts changed");
                                     check.equal(sources->state(), state, "nor what runs");
                                 }},
                                at);
            mlibs::cts::declare({.id = "sources.files", .contract = std::string(of), .level = Level::exact, .body = [&probe](Check& check) {
                                     const auto sources = probe.make();
                                     const auto files = sources->files();
                                     check.that(files == sources->files(), "the files its texts name, the same twice");
                                     for (const auto& [name, hash] : files) {
                                         const auto bytes = sources->file_bytes(name);
                                         if (!check.that(bytes.has_value(), bytes ? std::format("`{}` is read", name) : bytes.error())) continue;
                                         check.equal("sha256:" + mlibs::hash::sha256_hex(*bytes), hash, std::format("`{}` is the bytes it is said to be", name));
                                     }
                                     check.that(!sources->file_bytes("no-such-file").has_value(), "one its texts do not name is not given");
                                     for (const char* outside : {"../outside.bin", "/outside.bin", ".hidden/outside.bin"})
                                         check.that(!sources->bring_file(outside, "x").has_value(), std::format("`{}` is not kept", outside));
                                 }},
                                at);
            mlibs::cts::declare({.id = "sources.deterministic", .contract = std::string(of), .level = Level::exact, .body = [&probe, with](Check& check) {
                                     const auto first = probe.make();
                                     const auto second = probe.make();
                                     check.equal(first->state(), second->state(), "the same first state");
                                     (void)first->apply(with(first->texts(), probe.change), Sources::Reason::edit);
                                     (void)second->apply(with(second->texts(), probe.change), Sources::Reason::edit);
                                     check.equal(first->state(), second->state(), "the same edit, the same state");
                                 }},
                                at);
        },
        at);
}

}  // namespace meng::agent::cts
