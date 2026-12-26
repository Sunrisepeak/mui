// mstudio.project.works:record — a project's records and lists read as who did what (D-442): each act by its number,
// as a film numbers it, with its participant, kind, places, the value before and after, why and how it ended. Read off
// the record alone: nothing is run.
module mstudio.project.works:record;

import std;
import openas;
import meng.agent;
import mlibs.json;
import mstudio;
import mcpplibs.os;

namespace mstudio::work {

namespace {
namespace agent = meng::agent;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;
}  // namespace

inline constexpr std::string_view record_suffix = ".requests.jsonl";
inline constexpr std::array<std::string_view, 2> list_suffixes{".requests.xdef.ts", ".requests.xdef.json"};

std::string utf8(const fs::path& path) { return os::fs::utf8(path); }
fs::path path_of(std::string_view text) { return os::fs::from_utf8(text); }

// A record or a list of the project, by its name.
struct Found {
    std::string name;
    fs::path    file;
    bool        record = true;
};

// The records, the latest first, then the lists (the project's own and its boards'), by name.
std::vector<Found> found_in(const fs::path& project) {
    std::vector<Found> records, lists;
    const auto files = [](const fs::path& directory, const auto& take) {
        std::error_code error;
        for (fs::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error))
            if (std::error_code other; entry->is_regular_file(other)) take(entry->path(), utf8(entry->path().filename()));
    };
    files(project / ".mstudio" / "work", [&](const fs::path& file, const std::string& name) {
        if (name.ends_with(record_suffix)) records.push_back({name.substr(0, name.size() - record_suffix.size()), file, true});
    });
    for (const fs::path& directory : {project, project / "boards"})
        files(directory, [&](const fs::path& file, const std::string& name) {
            for (const std::string_view suffix : list_suffixes)
                if (name.ends_with(suffix)) lists.push_back({name.substr(0, name.size() - suffix.size()), file, false});
        });
    std::ranges::sort(records, std::greater{}, &Found::name);
    std::ranges::sort(lists, {}, &Found::name);
    records.append_range(lists);
    return records;
}

// One act of a record.
struct Done {
    std::size_t              number = 0;  // from 1, as a film numbers it
    double                   at = 0;      // seconds into the session
    std::string              actor, kind, operation;
    std::vector<std::string> places;           // `<subject>/<address>`, as the request names them
    std::string              property, was, to;  // of a value set: which, before and after (JSON; "": not said)
    std::string              why;
    std::string              ended;  // "done", or the error's code
    std::string              said;   // what the refusal or the question said
    std::optional<meng::agent::ShownAt> shown;  // when the window showed it (none: not shown, or nobody measured it)
};

// What left a file changed: a participant's act, or another program's write.
struct Changed {
    double      at = 0;
    std::string actor, operation;
    std::size_t number = 0;  // its act (0: none, another program's)
    std::size_t step = 0;    // its place among the record's steps
};

struct Read {
    std::string              name;
    fs::path                 file;
    bool                     record = true;
    std::string              began;
    double                   length = 0;  // to the last act, seconds
    std::vector<Done>        acts;
    std::vector<std::string> actors;  // in the order they first acted
    std::vector<Changed>     changes;  // in order
    std::map<std::string, std::pair<std::size_t, double>> last;  // each participant's last act: its step, its second
    std::string              problem;  // why it does not read ("": it does)
    std::size_t              steps = 0;
    // A session in which nothing has been done: not one to list (one that ends so takes its file away itself).
    [[nodiscard]] bool idle() const { return record && problem.empty() && steps == 0; }
    [[nodiscard]] std::size_t count_of(std::string_view actor) const {
        return static_cast<std::size_t>(std::ranges::count(acts, actor, &Done::actor));
    }
};

// What a request names: its subject and where in it.
void places_of(const mlibs::json::Node& request, std::string_view operation, Done& out) {
    std::string subject = request["subject"].text().value_or("");
    if (subject.empty())
        if (const auto dot = operation.find('.'); dot != std::string_view::npos) subject = std::string(operation.substr(0, dot));
    const auto add = [&](const std::string& at) {
        if (!at.empty()) out.places.push_back(subject.empty() ? at : std::format("{}/{}", subject, at));
    };
    const mlibs::json::Node node = request["node"], at = request["at"];
    if (node) add(node.text().value_or(""));
    else if (at.is_array())
        for (const auto& one : at.items()) add(one.text().value_or(""));
    else add(at.text().value_or(""));
}

Done done_of(const agent::Requested& step, std::size_t number) {
    Done out{.number = number, .at = step.at, .actor = openas::short_form(step.by), .kind = {}, .operation = step.op, .places = {}, .property = {}, .was = {}, .to = {}, .why = {}, .ended = "done", .said = {}};
    if (step.act) {
        // An act that changed nothing is on record whole.
        const agent::Act& act = *step.act;
        out.kind = std::string(agent::act_kind_name(act.kind));
        for (const agent::Target& target : act.targets) out.places.push_back(std::format("{}/{}", target.subject, target.at));
        out.property = act.property, out.was = act.before, out.to = act.after, out.why = act.intent, out.said = act.text;
        if (!act.code.empty()) out.ended = act.code;
        return out;
    }
    const std::optional<agent::ActKind> kind = step.kind ? step.kind : agent::parse_act_kind(step.op);
    out.kind = std::string(agent::act_kind_name(kind.value_or(agent::ActKind::run)));
    out.was = step.was;
    const auto parsed = mlibs::json::Document::parse(step.request, "request");
    if (!parsed) return out;
    const mlibs::json::Node request = parsed->root();
    places_of(request, step.op, out);
    out.why = request["intent"].text().value_or("");
    out.property = request["property"].text().value_or("");
    for (const std::string_view key : {"value", "to", "text"})
        if (const auto value = request[key]) {
            out.to = value.dump();
            break;
        }
    return out;
}

Read read_record(const Found& found) {
    Read out{.name = found.name, .file = found.file, .record = found.record, .began = {}, .length = 0, .acts = {}, .actors = {}, .changes = {}, .last = {}, .problem = {}};
    std::string text;
    if (utf8(found.file).ends_with(".ts")) {
        const auto snapshot = declared_snapshot(found.file, "requests");
        if (!snapshot) return out.problem = snapshot.error().empty() ? std::string("does not read") : snapshot.error().front().message, out;
        text = *snapshot;
    } else {
        const auto bytes = os::fs::read(found.file);
        if (!bytes) return out.problem = bytes.error().message(), out;
        text = std::string(*bytes);
    }
    const auto read = agent::read_requests(text, utf8(found.file.filename()));
    if (!read) return out.problem = read.error(), out;
    out.began = read->began;
    out.steps = read->requests.size();
    for (const agent::Requested& step : read->requests) {
        out.length = step.at;
        const std::size_t place = static_cast<std::size_t>(&step - read->requests.data());
        if (step.by_others()) {  // what another program wrote is no participant's act
            out.changes.push_back({.at = step.at, .actor = openas::short_form(step.by), .operation = {}, .number = 0, .step = place});
            continue;
        }
        out.acts.push_back(done_of(step, out.acts.size() + 1));
        out.acts.back().shown = step.shown;
        out.last.insert_or_assign(out.acts.back().actor, std::pair{place, step.at});
        if (!step.files.empty()) out.changes.push_back({.at = step.at, .actor = out.acts.back().actor, .operation = step.op, .number = out.acts.size(), .step = place});
        if (!std::ranges::contains(out.actors, out.acts.back().actor)) out.actors.push_back(out.acts.back().actor);
    }
    return out;
}

}  // namespace mstudio::work
