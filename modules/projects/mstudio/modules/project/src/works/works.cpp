// mstudio.project.works, implementation (works.cppm): the subject over the records, what it asks of the processes that
// play the work, and a cut's picture.
module mstudio.project.works;

import std;
import meng.agent;
import meng.agent.control;
import meng.agent.documents;
import mlibs.json;
import mlibs.hash;
import mlibs.image;
import hanim.timeline;
import omui.view;
import omui.ui.base;
import omui.lang.ts;
import mstudio;
import mcpplibs.os;
import openas;
import :record;

namespace mstudio::work {

namespace {
namespace agent = meng::agent;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;
namespace timeline = hanim::timeline;
using Clock = std::chrono::steady_clock;

inline constexpr std::string_view cut_suffix = ".timeline.xdef.json";
inline constexpr std::string_view table_suffix = ".acts.xdef.json";

// A text, and a path, as a JSON string.
std::string quoted_json(std::string_view text) { return agent::json_text(text); }
std::string path_json(const fs::path& path) { return agent::json_text(utf8(path)); }

std::optional<std::string> text_of(const fs::path& file) {
    const auto bytes = os::fs::read(file);
    if (!bytes) return std::nullopt;
    return std::string(*bytes);
}
// What a file holds, as an undo names it ("": no file).
std::string left_of(const std::optional<std::string>& text) { return text ? std::format("{:016x}", mlibs::hash::fnv1a(*text)) : std::string(); }

bool cut_name(std::string_view name) {
    return !name.empty() && std::ranges::all_of(name, [](char letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '_';
    });
}

std::string joined(std::span<const std::string> items, std::string_view between) {
    std::string out;
    for (const std::string& item : items) out += (out.empty() ? "" : std::string(between)) + item;
    return out;
}

// A request and why to send it, as an answer's `next` has them.
std::string ways(std::initializer_list<std::pair<std::string_view, std::string>> list) {
    std::vector<std::string> out;
    for (const auto& [why, request] : list) out.push_back(agent::way_out(why, request));
    return std::format("[{}]", joined(out, ","));
}
const std::string see_records = R"({"op":"work.list"})";

void refuse(agent::Answer& answer, std::string_view code, std::string_view text, std::string_view next = {}) {
    answer.fail(code, text, openas::exit_code::failed, next);
}

// A stretch of a record, in its seconds (from the start and to the end where not given).
struct Stretch {
    std::optional<double> from, to;
};

// ── A first cut from the record alone ──────────────────────────────────
// What a record says was done in a stretch of it, with nothing played: no place is known, and each act that changes
// something is held as long as its motion takes to be seen.
std::vector<Shown> shown_of(const Read& record, const Stretch& stretch) {
    static const omui::Theme theme = omui::Theme::light();
    std::vector<Shown> out;
    for (const Done& done : record.acts) {
        // (What set the window up is before the film; what was only looked at is passed by.)
        if (done.at <= 0 || (stretch.from && done.at < *stretch.from) || (stretch.to && done.at > *stretch.to)) continue;
        const auto kind = agent::parse_act_kind(done.kind);
        if (kind == agent::ActKind::look || (kind == agent::ActKind::refuse && done.places.empty())) continue;
        const omui::ActMotion& motion = theme.act(done.kind, done.operation, done.actor, {}, done.number);
        if (motion.hidden) continue;
        out.push_back({.at = done.at, .ended = done.at, .seen = omui::seen_for(motion), .who = done.actor,
                       .subject = done.places.empty() ? std::string() : done.places.front().substr(0, done.places.front().find('/')),
                       .words = kind == agent::ActKind::say && done.why.empty() ? done.said : done.why, .regions = {}});
        if (done.shown) out.back().shown = timeline::Showing{done.shown->began, done.shown->ended};
    }
    return out;
}

// What a director is told happened: a participant's burst one thing, but at the window's own pace, where each act has
// its own moment.
std::vector<timeline::Happening> happened_of(std::span<const Shown> acts, timeline::Pace pace) {
    if (pace != timeline::Pace::shown) return bursts(acts, 0);
    std::vector<timeline::Happening> out;
    for (const Shown& act : acts) out.append_range(bursts({&act, 1}, 0));
    return out;
}

// The film no longer than `seconds` (0: as long as it comes to): where it would be, all of it goes faster.
timeline::Timeline no_longer_than(timeline::Timeline cut, double seconds) {
    const double whole = mlibs::time::to_seconds(cut.duration());
    if (seconds <= 0 || whole <= seconds) return cut;
    const double factor = seconds / whole;
    const auto sooner = [factor](mlibs::time::Flicks at) { return static_cast<mlibs::time::Flicks>(std::floor(static_cast<double>(at) * factor)); };
    for (timeline::Track& track : cut.tracks)
        for (timeline::Clip& clip : track.clips) {
            const mlibs::time::Flicks at = sooner(clip.at), length = std::max<mlibs::time::Flicks>(1, sooner(clip.end()) - at);
            clip = timeline::stretched(std::move(clip), at, length);
        }
    for (timeline::Marker& marker : cut.markers) marker.at = sooner(marker.at);
    return cut;
}

// ── What a process answers ──────────────────────────────────────────────
struct Heard {
    std::string data, code, text, next;
    bool        finished = false, done = false;
};

// One request asked of a process; what it says is heard at a later `poll` of it (or at once).
std::shared_ptr<Heard> ask(agent::Session& session, const std::string& line) {
    auto heard = std::make_shared<Heard>();
    session.request(line, [kept = std::weak_ptr<Heard>(heard)](std::string_view record) {
        const auto one = kept.lock();
        if (!one || one->finished) return;
        const auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const mlibs::json::Node root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && one->data.empty()) one->data = root["data"].dump();
        if (kind == "error") {
            one->code = root["code"].text().value_or(""), one->text = root["text"].text().value_or("");
            if (root["next"]) one->next = root["next"].dump();
        }
        if (kind == "result") one->done = root["exitCode"].integer().value_or(-1) == 0, one->finished = true;
    });
    return heard;
}

// A process of its own for one piece of work, and what it has said of it.
struct Asked {
    std::unique_ptr<agent::Session> session;
    std::shared_ptr<Heard>          heard;
};
std::optional<Asked> start(const Processes& processes, const fs::path& project, const Need& need, const std::string& line) {
    Asked out{.session = processes ? processes(project, need) : nullptr, .heard = {}};
    if (!out.session) return std::nullopt;
    out.heard = ask(*out.session, line);
    return out;
}

// ── A cut's files ───────────────────────────────────────────────────────
// The project's cuts, by their file names: in it, or in its `data/` (D-453).
agent::documents::Folder cuts_of(const fs::path& project) {
    return {.directory = project, .holds = [](std::string_view name) { return name.ends_with(cut_suffix) && name.size() > cut_suffix.size(); }};
}
fs::path cut_file(const fs::path& project, std::string_view name) { return cuts_of(project).file(std::string(name) + std::string(cut_suffix)); }
// A file of the project as its answers and its cuts name it: its path from there, '/' between.
std::string in_project(const fs::path& project, const fs::path& file) { return os::fs::generic_utf8(file.lexically_relative(project)); }
// The table of what one cut shows otherwise: beside the cut, or below `data/`, whose own tables of acts are the window's
// (D-436).
fs::path table_file(const fs::path& project, std::string_view cut) {
    const fs::path directory = cut_file(project, cut).parent_path();
    return (directory == project ? directory : directory / "cuts") / path_of(std::string(cut) + std::string(table_suffix));
}

struct Cut {
    fs::path            file;
    std::string         text;
    timeline::Timeline  timeline;
};

// The record or list a timeline's track `work` names, beside it in `directory`; none: it is no cut of work.
std::optional<fs::path> record_of(const timeline::Timeline& cut, const fs::path& directory) {
    const auto track = std::ranges::find(cut.tracks, "work", &timeline::Track::name);
    if (track == cut.tracks.end() || track->clips.empty() || track->clips.front().source.empty()) return std::nullopt;
    const fs::path file = (directory / path_of(track->clips.front().source)).lexically_normal();
    const std::string name = utf8(file.filename());
    const bool named = name.ends_with(record_suffix) || std::ranges::any_of(list_suffixes, [&](std::string_view suffix) { return name.ends_with(suffix); });
    std::error_code error;
    if (!named || !fs::is_regular_file(os::fs::extended(file), error)) return std::nullopt;
    return file;
}

// What a change here writes, and what taking one back writes, is one of these wherever in the project it is: a cut, or a
// table of acts.
bool is_table(std::string_view file) { return agent::documents::below(file) && file.ends_with(table_suffix); }
bool is_ours(std::string_view file) { return is_table(file) || (agent::documents::below(file) && file.ends_with(cut_suffix)); }

// A file a change wrote: what it held before and holds after (none: no file).
struct Written {
    std::string                name;  // in the project
    std::optional<std::string> before, after;
};

std::string restore_request(std::span<const Written> files) {
    std::vector<std::string> out;
    for (const Written& file : files)
        out.push_back(std::format(R"({{"file":{},"text":{},"left":{}}})", quoted_json(file.name), file.before ? quoted_json(*file.before) : std::string("null"), quoted_json(left_of(file.after))));
    return std::format(R"({{"op":"work.restore","files":[{}]}})", joined(out, ","));
}

// Each file made what `after` says, or taken away.
std::optional<std::string> write(const fs::path& project, std::span<const Written> files) {
    for (const Written& file : files) {
        const fs::path at = project / path_of(file.name);
        if (file.after) {
            if (const auto written = agent::documents::write_through(nullptr, at, *file.after); !written) return std::format("{}: {}", file.name, written.error());
        } else {
            std::error_code error;
            fs::remove(os::fs::extended(at), error);
            if (error) return std::format("{}: {}", file.name, error.message());
        }
    }
    return std::nullopt;
}


// The part of a first cut that shows the stretch: every track's clips and the markers between the film's moments that
// reach its ends, moved to start at 0. Error: why an edit could not be made.
std::expected<timeline::Timeline, std::string> stretch_of(timeline::Timeline cut, const Stretch& stretch) {
    const mlibs::time::Flicks whole = cut.duration();
    const mlibs::time::Flicks begin = stretch.from ? timeline::film_time(cut, mlibs::time::from_seconds(*stretch.from)).value_or(0) : 0;
    const mlibs::time::Flicks end = stretch.to ? timeline::film_time(cut, mlibs::time::from_seconds(*stretch.to)).value_or(whole) : whole;
    if (end <= begin) return std::unexpected(std::string("the film shows nothing of that stretch of the record"));
    const auto edit = [&cut](std::expected<timeline::Change, timeline::EditFailure> change) -> std::optional<std::string> {
        if (!change) return change.error().text();
        const auto made = timeline::apply(cut, *change);
        return made ? std::nullopt : std::optional(made.error().text());
    };
    for (std::size_t track = 0; track < cut.tracks.size(); ++track) {
        // Left to right: each clip moved lands before the ones not yet moved, which stay where they were.
        for (std::size_t index = 0; index < cut.tracks[track].clips.size();) {
            const timeline::Clip clip = cut.tracks[track].clips[index];
            const mlibs::time::Flicks at = std::max(clip.at, begin), length = std::min(clip.end(), end) - at;
            if (length <= 0) {
                if (const auto failed = edit(timeline::remove(cut, track, index))) return std::unexpected(*failed);
                continue;
            }
            if (at != clip.at || length != clip.length)
                if (const auto failed = edit(timeline::trim(cut, track, index, at, length))) return std::unexpected(*failed);
            if (begin != 0)
                if (const auto failed = edit(timeline::move(cut, track, index, track, at - begin))) return std::unexpected(*failed);
            ++index;
        }
    }
    std::erase_if(cut.markers, [&](const timeline::Marker& marker) { return marker.at < begin || marker.at >= end; });
    for (timeline::Marker& marker : cut.markers) marker.at -= begin;
    return cut;
}

enum class JobState : std::uint8_t { running, done, failed, cancelled };
constexpr std::string_view job_state_name(JobState state) {
    switch (state) {
        case JobState::running: return "running";
        case JobState::done: return "done";
        case JobState::failed: return "failed";
        case JobState::cancelled: return "cancelled";
    }
    return "";
}

struct Job {
    std::int64_t         number = 0;
    std::string          cut, out;  // `out` in the project
    JobState             state = JobState::running;
    std::string          error, wrote;  // why it failed; what the film's answer says
    Clock::time_point    started;
    double               seconds = 0;  // how long it ran, once ended
    std::optional<Asked> asked;
};

// A record as last read, and what its file was then.
struct Kept {
    std::uintmax_t     size = 0;
    fs::file_time_type time{};
    Read               read;
};
}  // namespace

struct Works::State {
    fs::path                    project;
    Processes                   processes;
    std::map<std::string, Kept> read;
    std::vector<Job>            jobs;

    const Read& of(const Found& found) {
        std::error_code error;
        const auto size = fs::file_size(os::fs::extended(found.file), error);
        const auto time = fs::last_write_time(os::fs::extended(found.file), error);
        auto [at, added] = read.try_emplace(utf8(found.file));
        if (added || at->second.size != size || at->second.time != time) at->second = {.size = size, .time = time, .read = read_record(found)};
        return at->second.read;
    }
    // The record or list `name` names; none: the project has none.
    const Read* named(std::string_view name) {
        for (const Found& found : found_in(project))
            if (found.name == name) return &of(found);
        return nullptr;
    }
    // A cut of the project that is one of work, with its record; else why not, answered.
    std::optional<std::pair<Cut, const Read*>> work_cut(const std::string& name, agent::Answer& answer) {
        const std::string none = ways({{"cut a record", see_records}});
        Cut out{.file = cut_file(project, name), .text = {}, .timeline = {}};
        const auto text = cut_name(name) ? text_of(out.file) : std::nullopt;
        if (!text) return refuse(answer, openas::error_code::not_found, std::format("the project has no timeline `{}{}`", name, cut_suffix), none), std::nullopt;
        out.text = *text;
        auto read_cut = timeline::read_timeline(out.text, utf8(out.file.filename()));
        if (!read_cut)
            return refuse(answer, openas::error_code::invalid_argument, std::format("{}{}: {}: {}", name, cut_suffix, read_cut.error().front().at, read_cut.error().front().message)), std::nullopt;
        out.timeline = std::move(*read_cut);
        const auto record = record_of(out.timeline, project);
        if (record)
            for (const Found& found : found_in(project))
                if (found.file.lexically_normal() == *record) return std::pair{std::move(out), &of(found)};
        return refuse(answer, openas::error_code::invalid_argument, std::format("`{}` is no cut of work: its track `work` names no record or list of the project", name), none), std::nullopt;
    }

    void list(agent::Answer& answer) {
        std::vector<std::string> out;
        for (const Found& found : found_in(project)) {
            const Read& read_one = of(found);
            if (read_one.idle()) continue;
            std::vector<std::string> by;
            for (const std::string& actor : read_one.actors) by.push_back(std::format("{}:{}", quoted_json(actor), read_one.count_of(actor)));
            out.push_back(std::format(R"({{"name":{},"kind":"{}","began":{},"seconds":{:.1f},"acts":{},"by":{{{}}}{}}})", quoted_json(read_one.name), read_one.record ? "record" : "list",
                                      quoted_json(read_one.began), read_one.length, read_one.acts.size(), joined(by, ","),
                                      read_one.problem.empty() ? std::string() : std::format(R"(,"problem":{})", quoted_json(read_one.problem))));
        }
        answer.data(std::format(R"({{"records":[{}]}})", joined(out, ",")));
        answer.result();
    }

    // What others changed since a participant's last act, by the latest session or the record named.
    void since(const agent::Request& request, agent::Answer& answer) {
        const std::string participant = request["participant"].text().value_or("");
        const Read* read_one = nullptr;
        if (const auto record = request["record"].text()) read_one = named(*record);
        else
            for (const Found& found : found_in(project)) {
                if (found.record) read_one = &of(found);
                break;
            }
        if (!read_one) return refuse(answer, openas::error_code::not_found, "the project has no such session on record", ways({{"see the records", see_records}}));
        const auto found_last = read_one->last.find(participant);
        const bool acted = found_last != read_one->last.end();
        // From a moment given (when they left), else from their last act.
        const std::optional<double> from = request["from"] ? std::optional(request["from"].number().value_or(0)) : std::nullopt;
        const double last = from ? *from : acted ? found_last->second.second : 0;
        std::vector<std::string> out;
        for (const Changed& change : read_one->changes)
            if (change.actor != participant && (from ? change.at > *from : !acted || change.step > found_last->second.first))
                out.push_back(std::format(R"({{"at":{},"by":{},"act":{},"operation":{}}})", change.at, quoted_json(change.actor), change.number == 0 ? std::string("null") : std::to_string(change.number),
                                          quoted_json(change.operation)));
        answer.data(std::format(R"({{"record":{},"participant":{},"since":{},"length":{},"count":{},"changes":[{}]}})", quoted_json(read_one->name), quoted_json(participant), last, read_one->length, out.size(),
                                joined(out, ",")));
        answer.result();
    }

    // The first cut of a record, from the record alone: its times, kinds and places' names, nothing played, so it is
    // answered at once. Where the camera goes is worked out as it is played.
    void cut(const agent::Request& request, agent::Answer& answer) {
        const std::string record = request["record"].text().value_or("");
        const Read* const of_record = named(record);
        if (!of_record) return refuse(answer, openas::error_code::not_found, std::format("the project has no record or list `{}`", record), ways({{"see the records", see_records}}));
        if (!of_record->problem.empty()) return refuse(answer, openas::error_code::invalid_argument, std::format("`{}` does not read: {}", record, of_record->problem));
        const std::string name = request["name"].text().value_or(record);
        // (The passing one is looked at and thrown away: made again over what is there.)
        const bool passing = name == passing_cut;
        if (!passing && !cut_name(name)) return refuse(answer, openas::error_code::invalid_argument, std::format("`{}` is no cut's name: letters, digits, `-` and `_`", name));
        const fs::path file = cut_file(project, name);
        Stretch stretch;
        if (request["from"]) stretch.from = request["from"].number();
        if (request["to"]) stretch.to = request["to"].number();
        if (stretch.from.value_or(0) < 0 || (stretch.to && *stretch.to <= stretch.from.value_or(0)))
            return refuse(answer, openas::error_code::invalid_argument, "`from` and `to` are seconds into the record, `to` after `from`");
        const double within = request["within"] ? request["within"].number().value_or(-1) : 0;
        if (request["within"] && !(within >= 1)) return refuse(answer, openas::error_code::invalid_argument, "`within` is the film's length at most, in seconds: 1 or more");
        std::error_code error;
        if (!passing && fs::exists(os::fs::extended(file), error))
            return refuse(answer, openas::error_code::refused, std::format("a cut `{}` is there already: open it in the timeline editor, or name another (`name`)", name),
                          ways({{"cut it under another name", std::format(R"({{"op":"work.cut","record":{},"name":{}}})", quoted_json(record), quoted_json(name + "-2"))}}));
        timeline::Direction rules;
        if (const auto asked = request["rules"].text()) {
            const fs::path direction = project / path_of(*asked);
            if (!agent::documents::below(*asked) || !fs::is_regular_file(os::fs::extended(direction), error)) return refuse(answer, openas::error_code::not_found, std::format("the project has no `{}`", *asked));
            const auto snapshot = declared_snapshot(direction, "direction", omui::lang::ts::data_options());
            if (!snapshot) return refuse(answer, openas::error_code::invalid_argument, snapshot.error().empty() ? std::format("{} does not read", *asked) : snapshot.error().front().message);
            auto read_rules = timeline::read_direction(*snapshot, *asked);
            if (!read_rules) return refuse(answer, openas::error_code::invalid_argument, std::format("{}: {}", *asked, read_rules.error().front().message));
            rules = std::move(*read_rules);
        }
        auto pace = timeline::Pace::directed;
        if (request["pace"]) {
            const auto asked = timeline::parse_pace(request["pace"].text().value_or(""));
            if (!asked) return refuse(answer, openas::error_code::invalid_argument, "`pace` is `real` (as made), `shown` (as the window showed it) or `even` (every shot as long as the next)");
            pace = *asked;
        }
        const std::vector<Shown> acts = shown_of(*of_record, stretch);
        if (acts.empty()) return refuse(answer, openas::error_code::invalid_argument, std::format("nothing was done in that stretch of `{}`", record), ways({{"see the records", see_records}}));
        const std::vector<timeline::Happening> happened = happened_of(acts, pace);
        const double length = (stretch.to ? std::min(*stretch.to, of_record->length) : of_record->length) + 1.5;
        timeline::Timeline made = timeline::first_cut(happened, length, 1152, 648, rules, pace);
        made.name = name;
        // (A camera track with nothing on it: the film's camera follows what is done.)
        std::erase_if(made.tracks, [](const timeline::Track& track) { return track.name == "camera"; });
        made.tracks.push_back({.name = "camera", .kind = timeline::Kind::animation, .muted = false, .clips = {}});
        const std::string source = utf8(of_record->file.lexically_relative(project));
        for (timeline::Track& track : made.tracks)
            if (track.name == "work")
                for (timeline::Clip& clip : track.clips) clip.source = source;
        if (stretch.from || stretch.to) {
            auto part = stretch_of(std::move(made), stretch);
            if (!part) return refuse(answer, openas::error_code::failed, part.error());
            made = std::move(*part);
        }
        made = no_longer_than(std::move(made), within);
        const Written written{.name = in_project(project, file), .before = text_of(file), .after = timeline::write_timeline(made)};
        if (const auto wrong = write(project, {&written, 1})) return refuse(answer, openas::error_code::failed, *wrong);
        // The passing cut is no change of the work: nothing to take back, and it is taken away by what it holds (`hash`).
        if (!passing) {
            answer.changed(name, {}, written.before ? "set" : "insert");
            answer.undo(restore_request({&written, 1}));
        }
        answer.data(std::format(R"({{"cut":{},"file":{},"subject":"timeline","seconds":{:.2f},"happenings":{},"hash":{}}})", quoted_json(name), quoted_json(written.name),
                                mlibs::time::to_seconds(made.duration()), happened.size(), quoted_json(left_of(written.after))));
        answer.result();
    }

    void act(const agent::Request& request, agent::Answer& answer) {
        const std::string name = request["cut"].text().value_or("");
        auto of_cut = work_cut(name, answer);
        if (!of_cut) return;
        auto& [cut_read, record] = *of_cut;
        const std::int64_t number = request["act"].integer().value_or(0);
        if (number < 1 || std::cmp_greater(number, record->acts.size()))
            return refuse(answer, openas::error_code::not_found, std::format("`{}` has acts #1 to #{}, not #{}", record->name, record->acts.size(), number),
                          ways({{"see its acts", std::format(R"({{"op":"tree","subject":"work","at":{},"depth":2}})", quoted_json(record->name))}}));
        const Done& done = record->acts[static_cast<std::size_t>(number - 1)];

        // The entry: hidden, or how it moves; nothing given takes the entry out.
        std::vector<std::string> fields;
        if (const auto hand = request["hand"].text()) fields.push_back(std::format(R"("hand":{})", quoted_json(*hand)));
        if (const auto pieces = request["pieces"]) fields.push_back(std::format(R"("pieces":{})", pieces.dump()));
        if (const auto reversed = request["reversed"].boolean()) fields.push_back(std::format(R"("reversed":{})", *reversed));
        if (const auto sound = request["sound"].text()) fields.push_back(std::format(R"("sound":{})", quoted_json(*sound)));
        const bool hidden = request["hidden"].boolean().value_or(false);
        if (hidden && !fields.empty()) return refuse(answer, openas::error_code::invalid_argument, "an act that is hidden moves no way: give `hidden`, or how it moves");
        const std::string entry = hidden ? std::string(R"("none")") : fields.empty() ? std::string() : std::format("{{{}}}", joined(fields, ","));
        const std::string key = std::format("#{}", number);
        if (!entry.empty()) {
            const auto table = omui::parse_json(std::format("{{{}:{}}}", quoted_json(key), entry));
            omui::Theme theme = omui::Theme::light();
            if (!table) return refuse(answer, openas::error_code::invalid_argument, "what is given does not read as a motion");
            if (const auto put = omui::put_acts(theme, *table); !put)
                return refuse(answer, openas::error_code::invalid_argument, std::format("{}: {}", put.error().front().pointer, put.error().front().message));
        }

        // The table that holds while the act is seen: the one its track `acts` names there, else the cut's own, on a new
        // clip over the stretch no other holds.
        timeline::Timeline& cut_timeline = cut_read.timeline;
        const auto at = timeline::film_time(cut_timeline, mlibs::time::from_seconds(done.at)).value_or(0);
        auto track = std::ranges::find(cut_timeline.tracks, "acts", &timeline::Track::name);
        std::string table_name = in_project(project, table_file(project, name));
        const timeline::Clip* holding = nullptr;
        if (track != cut_timeline.tracks.end())
            for (const timeline::Clip& clip : track->clips)
                if (clip.covers(at)) holding = &clip;
        bool clip_added = false;
        if (holding) {
            table_name = holding->source;
            if (!is_table(table_name))
                return refuse(answer, openas::error_code::refused, std::format("the acts seen there move as `{}` says, which is not a table this writes (a `{}` of the project): change it there", table_name, table_suffix));
        } else if (!entry.empty()) {
            const mlibs::time::Flicks duration = cut_timeline.duration();
            mlibs::time::Flicks from = 0, to = duration;
            if (track == cut_timeline.tracks.end()) {
                cut_timeline.tracks.push_back({.name = "acts", .kind = timeline::Kind::events, .muted = false, .clips = {}});
                track = std::prev(cut_timeline.tracks.end());
            }
            for (const timeline::Clip& clip : track->clips) {
                if (clip.end() <= at) from = std::max(from, clip.end());
                else if (clip.at > at) to = std::min(to, clip.at);
            }
            timeline::Clip clip{.name = "", .source = table_name, .at = from, .length = std::max(to, at + 1) - from};
            track->clips.insert(std::ranges::upper_bound(track->clips, from, {}, &timeline::Clip::at), std::move(clip));
            clip_added = true;
        }

        std::vector<Written> written;
        const auto old_table = text_of(project / path_of(table_name));
        std::vector<std::string> members{R"("$format":"acts@1")"}, entries;
        bool had = false;
        if (old_table) {
            const auto parsed = mlibs::json::Document::parse(*old_table, table_name);
            if (!parsed) return refuse(answer, openas::error_code::invalid_argument, std::format("{}: {}", table_name, parsed.error().message));
            for (const auto& [member, value] : parsed->root().members())
                if (member != "$format" && member != "acts") members.push_back(std::format("{}:{}", quoted_json(member), value.dump()));
            for (const auto& [member, value] : parsed->root()["acts"].members()) {
                if (member != key) entries.push_back(std::format("{}:{}", quoted_json(member), value.dump()));
                else had = true;
            }
        }
        if (entry.empty() && !had) return refuse(answer, openas::error_code::invalid_argument, std::format("`{}` shows act {} as the theme has it already", name, key));
        if (!entry.empty()) entries.push_back(std::format("{}:{}", quoted_json(key), entry));
        members.push_back(std::format(R"("acts":{{{}}})", joined(entries, ",")));
        written.push_back({.name = table_name, .before = old_table, .after = std::format("{{{}}}\n", joined(members, ","))});
        if (clip_added) {
            if (const std::vector<std::string> broken = timeline::check(cut_timeline); !broken.empty()) return refuse(answer, openas::error_code::invalid_argument, broken.front());
            written.push_back({.name = in_project(project, cut_read.file), .before = cut_read.text, .after = timeline::write_timeline(cut_timeline)});
        }
        if (const auto failed = write(project, written)) return refuse(answer, openas::error_code::failed, *failed);
        answer.changed(std::format("{}/{}", name, key), "shown", entry.empty() ? "remove" : "set", entry);
        answer.undo(restore_request(written));
        answer.data(std::format(R"({{"cut":{},"act":{},"table":{},"entry":{}}})", quoted_json(name), number, quoted_json(table_name), entry.empty() ? std::string("null") : entry));
        answer.result();
    }

    void restore(const agent::Request& request, agent::Answer& answer) {
        std::vector<Written> files;
        for (const mlibs::json::Node& one : request["files"].items()) {
            const std::string name = one["file"].text().value_or("");
            if (!is_ours(name)) return refuse(answer, openas::error_code::invalid_argument, std::format("`{}` is no cut or table of acts of the project", name));
            const auto now = text_of(project / path_of(name));
            if (left_of(now) != one["left"].text().value_or(""))
                return refuse(answer, openas::error_code::stale, std::format("`{}` has changed since: it is left as it is", name));
            files.push_back({.name = name, .before = now, .after = one["text"].text()});
        }
        if (const auto failed = write(project, files)) return refuse(answer, openas::error_code::failed, *failed);
        const bool passing = std::ranges::all_of(files, [](const Written& file) { return utf8(path_of(file.name).filename()).starts_with(std::format("{}.", passing_cut)); });
        if (!passing) {
            for (const Written& file : files) answer.changed(file.name, {}, !file.after ? "remove" : !file.before ? "insert" : "set");
            answer.undo(restore_request(files));
        }
        answer.result();
    }

    std::string job_json(const Job& job) const {
        const double seconds = job.state == JobState::running ? std::chrono::duration<double>(Clock::now() - job.started).count() : job.seconds;
        std::string out = std::format(R"({{"job":{},"cut":{},"out":{},"state":"{}","seconds":{:.1f})", job.number, quoted_json(job.cut), quoted_json(job.out), job_state_name(job.state), seconds);
        if (!job.error.empty()) out += std::format(R"(,"error":{})", quoted_json(job.error));
        if (!job.wrote.empty()) out += std::format(R"(,"wrote":{})", job.wrote);
        return out + '}';
    }

    void film(const agent::Request& request, agent::Answer& answer) {
        const std::string name = request["cut"].text().value_or("");
        const auto of_cut = work_cut(name, answer);
        if (!of_cut) return;
        const std::string asked_out = request["out"].text().value_or(std::format("out/{}.webp", name));
        const fs::path out = path_of(asked_out);
        if (!agent::documents::below(asked_out) || (out.extension() != ".webp" && out.extension() != ".webm"))
            return refuse(answer, openas::error_code::invalid_argument, std::format("`{}` is no film's file: a `.webp` or `.webm` in the project", asked_out));
        for (const Job& job : jobs)
            if (job.state == JobState::running && job.out == utf8(out))
                return refuse(answer, openas::error_code::refused, std::format("job {} is making `{}`", job.number, job.out), ways({{"end it", std::format(R"({{"op":"work.cancel","job":{}}})", job.number)}}));
        std::string line = std::format(R"({{"op":"mstudio.work.film","work":{},"dir":{},"out":{})", path_json(of_cut->first.file), path_json(project), path_json(project / out));
        std::int64_t frames_a_second = out.extension() == ".webm" ? 60 : 10;
        if (const auto rate = request["fps"].integer()) {
            if (*rate < 1 || *rate > 120) return refuse(answer, openas::error_code::invalid_argument, "`fps` is from 1 to 120");
            line += std::format(R"(,"fps":{})", *rate);
            frames_a_second = *rate;
        }
        line += '}';
        std::error_code error;
        fs::create_directories(os::fs::extended((project / out).parent_path()), error);
        const timeline::Timeline& shown = of_cut->first.timeline;
        const Need need{.width = static_cast<std::uint32_t>(shown.width), .height = static_cast<std::uint32_t>(shown.height),
                        .frames = static_cast<std::size_t>(std::ceil(mlibs::time::to_seconds(shown.duration()) * static_cast<double>(frames_a_second)))};
        auto asked = start(processes, project, need, line);
        if (!asked) return refuse(answer, openas::error_code::failed, "no process could be started to make the film");
        jobs.push_back({.number = static_cast<std::int64_t>(jobs.size() + 1), .cut = name, .out = utf8(out), .state = JobState::running, .error = {}, .wrote = {}, .started = Clock::now(), .seconds = 0, .asked = std::move(asked)});
        answer.next(ways({{"see how it goes", std::format(R"({{"op":"work.job","job":{}}})", jobs.back().number)}}));
        answer.data(job_json(jobs.back()));
        answer.result();
    }

    Job* job_of(const agent::Request& request, agent::Answer& answer) {
        const std::int64_t number = request["job"].integer().value_or(0);
        for (Job& job : jobs)
            if (job.number == number) return &job;
        refuse(answer, openas::error_code::not_found, std::format("there is no job {}", number), ways({{"see the jobs", R"({"op":"work.job"})"}}));
        return nullptr;
    }

    void poll() {
        for (Job& job : jobs) {
            if (job.state != JobState::running) continue;
            job.asked->session->poll();
            const Heard& heard = *job.asked->heard;
            if (!heard.finished) continue;
            job.state = heard.done ? JobState::done : JobState::failed;
            job.seconds = std::chrono::duration<double>(Clock::now() - job.started).count();
            if (heard.done) job.wrote = heard.data;
            else job.error = heard.text.empty() ? std::string("the process gave no reason") : heard.text;
            job.asked.reset();
        }
    }
};

Works::Works(std::filesystem::path project, Processes processes)
    : agent::Carded<agent::DesignSubject>({.name = "work", .interface_name = "mstudio.work@1", .capabilities = {.observation = true, .control = true}, .operations = ops::catalog, .listing = ops::listing, .guide = ops::guide}),
      state_(std::make_unique<State>()) {
    std::error_code error;
    const fs::path whole = fs::absolute(project, error);
    state_->project = (error ? project : whole).lexically_normal();
    state_->processes = std::move(processes);
}
Works::~Works() = default;

std::uint64_t Works::state_hash() const {
    mlibs::hash::Fnv1a hash;
    for (const Found& found : found_in(state_->project)) {
        std::error_code error;
        hash.text(std::format("{} {} {}\n", utf8(found.file), fs::file_size(os::fs::extended(found.file), error), fs::last_write_time(os::fs::extended(found.file), error).time_since_epoch().count()));
    }
    return hash.value();
}

void Works::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    State& state = *state_;
    state.poll();
    if (operation == "work.list") return state.list(answer);
    if (operation == "work.since") return state.since(request, answer);
    if (operation == "work.cut") return state.cut(request, answer);
    if (operation == "work.act") return state.act(request, answer);
    if (operation == "work.film") return state.film(request, answer);
    if (operation == "work.restore") return state.restore(request, answer);
    if (operation == "work.job") {
        if (request["job"]) {
            if (const Job* job = state.job_of(request, answer)) answer.data(state.job_json(*job)), answer.result();
            return;
        }
        std::vector<std::string> out;
        for (const Job& job : state.jobs) out.push_back(state.job_json(job));
        answer.data(std::format(R"({{"jobs":[{}]}})", joined(out, ",")));
        return answer.result();
    }
    if (operation == "work.cancel") {
        Job* const job = state.job_of(request, answer);
        if (!job) return;
        if (job->state != JobState::running) return refuse(answer, openas::error_code::refused, std::format("job {} is {}", job->number, job_state_name(job->state)));
        job->state = JobState::cancelled;
        job->seconds = std::chrono::duration<double>(Clock::now() - job->started).count();
        job->asked.reset();  // its process ends with it; a film is written whole or not at all
        answer.data(state.job_json(*job));
        return answer.result();
    }
    refuse(answer, openas::error_code::not_found, std::format("`work` has no operation `{}`", operation));
}

void Works::poll() { state_->poll(); }
bool Works::owes() const { return std::ranges::contains(state_->jobs, JobState::running, &Job::state); }
std::vector<std::string> Works::jobs() const {
    std::vector<std::string> out;
    for (const Job& job : state_->jobs) {
        const double seconds = job.state == JobState::running ? std::chrono::duration<double>(Clock::now() - job.started).count() : job.seconds;
        // (By whole seconds: what tells it tells it again as they go.)
        out.push_back(std::format(R"({{"name":{},"state":"{}","seconds":{:.0f}{}}})", quoted_json(job.out), job_state_name(job.state), std::floor(seconds), job.error.empty() ? std::string() : std::format(R"(,"why":{})", quoted_json(job.error))));
    }
    return out;
}

// ── The design ──────────────────────────────────────────────────────────
namespace {

struct Address {
    std::string_view record, actor;
    std::size_t      number = 0;  // 0: no act
};
std::optional<Address> parsed(std::string_view address) {
    Address out;
    const std::size_t first = address.find('/');
    out.record = address.substr(0, first);
    if (first == std::string_view::npos) return out;
    std::string_view rest = address.substr(first + 1);
    if (const std::size_t act = rest.rfind("/#"); act != std::string_view::npos) {
        const std::string_view digits = rest.substr(act + 2);
        const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), out.number);
        if (read.ec != std::errc{} || read.ptr != digits.data() + digits.size() || out.number == 0) return std::nullopt;
        rest = rest.substr(0, act);
    }
    out.actor = rest;
    return out;
}

std::string what_of(const Done& done) { return done.operation.empty() ? done.kind : done.operation; }
// An act in a line, as the activity editor says one: its number, what was asked and where, how it ended.
std::string line_of(const Done& done) {
    const std::string where = joined(done.places, ", ");
    return std::format("#{} · {}{}{} → {}", done.number, what_of(done), where.empty() ? "" : " ", where, done.ended);
}

agent::DesignProperty said(std::string name, agent::ValueType type, std::string value, std::string unit = {}) {
    return {.name = std::move(name), .type = type, .value = std::move(value), .values = type == agent::ValueType::list ? "text" : "", .unit = std::move(unit), .minimum = {}, .maximum = {}, .write = {}, .computed = {}};
}
// A value as the record has it: JSON where it is, else the words.
std::string as_json(const std::string& value) { return mlibs::json::Document::parse(value, "value") ? value : quoted_json(value); }

std::string acts_counted(std::size_t count) { return std::format("{} {}", count, count == 1 ? "act" : "acts"); }

}  // namespace

std::expected<std::vector<meng::agent::DesignNode>, std::string> Works::children(std::string_view address) {
    State& state = *state_;
    std::vector<agent::DesignNode> out;
    if (address.empty()) {
        for (const Found& found : found_in(state.project)) {
            const Read& read = state.of(found);
            if (read.idle()) continue;
            out.push_back({.address = read.name, .kind = read.record ? "record" : "list",
                           .label = read.problem.empty() ? std::format("{} · {}", read.name, acts_counted(read.acts.size())) : std::format("{}: {}", read.name, read.problem), .children = read.actors.size()});
        }
        return out;
    }
    const auto at = parsed(address);
    const Read* const read = at ? state.named(at->record) : nullptr;
    if (!read) return std::unexpected(std::format("there is no `{}` here: a record, `<record>/<participant>` or `<record>/<participant>/#<number>`", address));
    if (at->actor.empty()) {
        for (const std::string& actor : read->actors) {
            const std::size_t count = read->count_of(actor);
            out.push_back({.address = std::format("{}/{}", read->name, actor), .kind = "participant", .label = std::format("{} · {}", actor, acts_counted(count)), .children = count});
        }
        return out;
    }
    if (at->number != 0) return out;
    for (const Done& done : read->acts)
        if (done.actor == at->actor) out.push_back({.address = std::format("{}/{}/#{}", read->name, done.actor, done.number), .kind = "act", .label = line_of(done), .children = 0});
    if (out.empty()) return std::unexpected(std::format("`{}` did nothing in `{}`", at->actor, read->name));
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> Works::properties(std::string_view address) {
    using enum agent::ValueType;
    State& state = *state_;
    const auto at = parsed(address);
    const Read* const read = at && !address.empty() ? state.named(at->record) : nullptr;
    if (!read) return std::unexpected(std::format("there is no `{}` here: a record, `<record>/<participant>` or `<record>/<participant>/#<number>`", address));
    std::vector<agent::DesignProperty> out;
    const auto listed = [](std::span<const std::string> items) {
        std::vector<std::string> words;
        for (const std::string& item : items) words.push_back(quoted_json(item));
        return std::format("[{}]", joined(words, ","));
    };
    if (at->actor.empty()) {
        out.push_back(said("began", text, quoted_json(read->began)));
        out.push_back(said("length", duration, std::format("{}", read->length), "s"));
        out.push_back(said("acts", integer, std::format("{}", read->acts.size())));
        out.push_back(said("participants", agent::ValueType::list, listed(read->actors)));
        out.push_back(said("file", text, path_json(read->file.lexically_relative(state.project))));
        if (!read->problem.empty()) out.push_back(said("problem", text, quoted_json(read->problem)));
        return out;
    }
    if (at->number == 0) {
        const std::size_t count = read->count_of(at->actor);
        if (count == 0) return std::unexpected(std::format("`{}` did nothing in `{}`", at->actor, read->name));
        out.push_back(said("acts", integer, std::format("{}", count)));
        return out;
    }
    if (at->number > read->acts.size() || read->acts[at->number - 1].actor != at->actor)
        return std::unexpected(std::format("`{}` has no act #{} of `{}`", read->name, at->number, at->actor));
    const Done& done = read->acts[at->number - 1];
    out.push_back(said("kind", text, quoted_json(done.kind)));
    out.push_back(said("at", duration, std::format("{}", done.at), "s"));
    if (!done.operation.empty()) out.push_back(said("operation", text, quoted_json(done.operation)));
    out.push_back(said("places", agent::ValueType::list, listed(done.places)));
    if (!done.property.empty()) out.push_back(said("property", text, quoted_json(done.property)));
    if (!done.was.empty()) out.push_back(said("from", json, as_json(done.was)));
    if (!done.to.empty()) out.push_back(said("to", json, as_json(done.to)));
    if (!done.why.empty()) out.push_back(said("why", text, quoted_json(done.why)));
    out.push_back(said("ended", text, quoted_json(done.ended)));
    if (!done.said.empty()) out.push_back(said("said", text, quoted_json(done.said)));
    return out;
}

std::expected<meng::agent::DesignTime, std::string> Works::time(std::string_view at) {
    State& state = *state_;
    const auto place = parsed(at);
    const Read* read = place && !at.empty() ? state.named(place->record) : nullptr;
    if (at.empty())
        for (const Found& found : found_in(state.project)) {
            read = &state.of(found);
            break;
        }
    if (!read) return std::unexpected(at.empty() ? std::string("the project has no record and no list") : std::format("there is no `{}` here", at));
    agent::DesignTime out{.duration = read->length, .rate = 60, .markers = {}, .spans = {}, .rows = {}};
    for (const std::string& actor : read->actors) out.rows.push_back({.address = std::format("{}/{}", read->name, actor), .label = actor, .kind = "participant"});
    for (const Done& done : read->acts) {
        const std::string row = std::format("{}/{}", read->name, done.actor);
        out.markers.push_back({.name = std::format("#{} {}", done.number, what_of(done)), .time = done.at, .address = std::format("{}/#{}", row, done.number), .row = row});
    }
    return out;
}

// ── A cut's picture ─────────────────────────────────────────────────────
namespace {

struct Drawing {
    struct Key {
        std::uint64_t text = 0;  // the cut and the tables it names
        std::int64_t  at = 0;  // thousandths
        bool operator==(const Key&) const = default;
    };
    struct Want {
        Key         key;
        std::string cut;  // as the process reads it: its sources whole paths
        double      at = 0;
    };
    using Result = std::expected<agent::Picture, std::string>;
    static constexpr std::size_t most = 32;
    static constexpr double      unasked_for = 600;  // no moment asked this long: the process ends

    fs::path                            project, scratch;
    Processes                           processes;
    std::function<double()>             clock;
    std::string                         asked;  // the cut asked last, its file's name
    double                              asked_at = 0;
    bool                                asked_there = false;  // that file was in the project then
    std::unique_ptr<agent::Session>     session;  // one, kept: what it played it goes on from
    std::shared_ptr<Heard>              heard;
    std::optional<Want>                 drawing, wanted;
    std::deque<std::pair<Key, Result>>  kept;
    std::optional<agent::Picture>       latest;
    std::string                         latest_of;  // whose it is

    ~Drawing() {
        session.reset();
        std::error_code error;
        if (!scratch.empty()) fs::remove_all(os::fs::extended(scratch), error);
    }

    const Result* have(const Key& key) const {
        const auto found = std::ranges::find(kept, key, &std::pair<Key, Result>::first);
        return found == kept.end() ? nullptr : &found->second;
    }
    void keep(const Key& key, Result result) {
        kept.emplace_front(key, std::move(result));
        if (kept.size() > most) kept.pop_back();
    }

    // `need`: what drawing this cut takes, for the process made for it.
    void send(const std::string& stem, const Need& need) {
        if (drawing || !wanted) return;
        Want want = std::move(*wanted);
        wanted.reset();
        std::error_code error;
        if (scratch.empty()) {
            std::random_device random;
            scratch = fs::temp_directory_path(error) / std::format("mstudio-work-{:08x}{:08x}", random(), random());
            fs::create_directories(os::fs::extended(scratch), error);
        }
        if (!session) session = processes ? processes(project, need) : nullptr;
        if (!session) return keep(want.key, std::unexpected(std::string("no process could be started to play the work")));
        const fs::path cut = scratch / path_of("still" + std::string(cut_suffix)), picture = scratch / "still.png";
        if (!os::fs::write_atomic(cut, want.cut)) return keep(want.key, std::unexpected(std::format("{} cannot be written", utf8(cut))));
        fs::remove(os::fs::extended(picture), error);
        latest_next = stem;
        heard = ask(*session, std::format(R"({{"op":"mstudio.work.still","work":{},"dir":{},"at":{},"out":{}}})", path_json(cut), path_json(project), want.at, path_json(picture)));
        drawing = std::move(want);
    }
    std::string latest_next;  // whose the picture on its way is

    void pump() {
        if (!session) return;
        session->poll();
        if (!drawing || !heard->finished) return;
        if (!heard->done) keep(drawing->key, std::unexpected(heard->text.empty() ? std::string("the work could not be played") : heard->text));
        else if (auto image = mlibs::image::load_png(scratch / "still.png"); image && !image->empty()) {
            agent::Picture picture{.format = std::string(agent::rgba8), .width = static_cast<std::uint32_t>(image->width), .height = static_cast<std::uint32_t>(image->height),
                                   .bytes = std::string(reinterpret_cast<const char*>(image->rgba.data()), image->rgba.size()), .sharp = false};
            latest = picture, latest_of = latest_next;
            keep(drawing->key, std::move(picture));
        } else keep(drawing->key, std::unexpected(std::string("the picture drawn does not read")));
        drawing.reset();
    }

    Result picture(std::string_view stem, std::string_view text, const agent::PreviewAsk& ask_of) {
        const std::string name(stem);
        auto cut = timeline::read_timeline(text, name + std::string(cut_suffix));
        if (!cut) return std::unexpected(std::format("`{}` does not read as a timeline: {}", name, cut.error().front().message));
        const auto record = record_of(*cut, project);
        if (!record) return std::unexpected(std::format("`{}` is no cut of work: its track `work` names no record or list of the project", name));
        // Read beside the scratch directory, not the project: its sources are whole paths.
        mlibs::hash::Fnv1a hash;
        hash.text(text);
        for (timeline::Track& track : cut->tracks) {
            if (track.name != "work" && track.name != "acts") continue;
            for (timeline::Clip& clip : track.clips) {
                if (clip.source.empty()) continue;
                const fs::path whole = (project / path_of(clip.source)).lexically_normal();
                if (track.name == "acts") hash.text(text_of(whole).value_or(""));
                clip.source = utf8(whole);
            }
        }
        std::error_code error;
        asked = name, asked_at = clock(), asked_there = fs::exists(os::fs::extended(cut_file(project, name)), error);
        const double at = std::clamp(ask_of.time, 0.0, mlibs::time::to_seconds(cut->duration()));
        // (At the cut's own size, whatever scale is asked: another size is another film to the process, its window's
        // pixels, begun again each time the two are asked in turn. Who shows it fits it to its place.)
        const Key key{.text = hash.value(), .at = std::llround(at * 1000)};
        pump();
        if (!have(key)) {
            if (drawing && drawing->key == key) wanted.reset();
            else wanted = Want{.key = key, .cut = timeline::write_timeline(*cut), .at = at};
            // A moment is reached by stepping the film to it, at its own rate.
            send(name, {.width = static_cast<std::uint32_t>(cut->width), .height = static_cast<std::uint32_t>(cut->height),
                        .frames = static_cast<std::size_t>(std::ceil(mlibs::time::to_seconds(cut->duration()) * 60))});
            pump();
        }
        if (const Result* found = have(key)) return *found;
        // Not drawn yet: the last one drawn of it, else nothing.
        if (latest && latest_of == name) {
            agent::Picture out = *latest;
            out.pending = true;
            return out;
        }
        const auto width = static_cast<std::uint32_t>(cut->width), height = static_cast<std::uint32_t>(cut->height);
        return agent::Picture{.format = std::string(agent::rgba8), .width = width, .height = height, .bytes = std::string(std::size_t{width} * height * 4, '\0'), .pending = true};
    }

    // Once a pump: the process ends where nobody wants its pictures any more, and what it was drawing is not waited for.
    void look() {
        if (!session) return;
        std::error_code error;
        const bool gone = asked_there && !fs::exists(os::fs::extended(cut_file(project, asked)), error);
        if (!gone && clock() - asked_at < unasked_for) return;
        session.reset(), heard.reset(), drawing.reset(), wanted.reset();
        kept.clear();
        // (The last one drawn stays while the cut does: what a moment asked again shows until it is drawn.)
        if (gone) latest.reset();
    }
};

}  // namespace

std::vector<hanim::timeline::Happening> bursts(std::span<const Shown> acts, double reach) {
    constexpr double together = 0.5;
    struct Burst {
        std::size_t                   index = 0;  // in the list
        std::string_view              subject;
        std::vector<std::string_view> said;  // each once
    };
    // The space between two rectangles (0 where they meet).
    const auto between = [](const hanim::timeline::Region& one, const hanim::timeline::Region& other) {
        const double across = std::max({0.0, one.x - (other.x + other.width), other.x - (one.x + one.width)});
        const double down = std::max({0.0, one.y - (other.y + other.height), other.y - (one.y + one.height)});
        return std::hypot(across, down);
    };
    std::vector<hanim::timeline::Happening> out;
    std::map<std::string_view, Burst> last;  // by participant
    for (const Shown& act : acts) {
        const auto found = last.find(act.who);
        bool joins = false;
        if (found != last.end()) {
            const hanim::timeline::Happening& into = out[found->second.index];
            joins = act.at - (into.at + into.lasts) <= together &&
                    (into.regions.empty() || act.regions.empty() ? into.regions.empty() && act.regions.empty() && found->second.subject == act.subject
                                                                 : std::ranges::any_of(act.regions, [&](const hanim::timeline::Region& one) {
                                                                       return std::ranges::any_of(into.regions, [&](const hanim::timeline::Region& other) { return between(one, other) <= reach; });
                                                                   }));
        }
        if (!joins) {
            last[act.who] = {.index = out.size(), .subject = act.subject, .said = {}};
            out.push_back({.at = act.at, .lasts = 0, .words = {}, .who = act.who, .regions = {}, .seen = 0, .times = 0});
        }
        Burst& burst = last.at(act.who);
        hanim::timeline::Happening& into = out[burst.index];
        ++into.times;
        into.lasts = std::max(into.lasts, act.ended - into.at);
        into.seen = std::max(into.seen, act.seen);
        if (act.shown)
            into.shown = into.shown ? hanim::timeline::Showing{std::min(into.shown->began, act.shown->began), std::max(into.shown->ended, act.shown->ended)} : *act.shown;
        into.regions.insert(into.regions.end(), act.regions.begin(), act.regions.end());
        if (!act.words.empty() && !std::ranges::contains(burst.said, std::string_view(act.words))) {
            into.words += std::format("{}{}", into.words.empty() ? "" : "\n", act.words);
            burst.said.push_back(act.words);
        }
    }
    return out;
}

Pictures pictures(std::filesystem::path project, Processes processes, std::function<double()> clock) {
    auto drawing = std::make_shared<Drawing>();
    drawing->clock = clock ? std::move(clock) : [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    std::error_code error;
    const fs::path whole = fs::absolute(project, error);
    drawing->project = (error ? project : whole).lexically_normal();
    drawing->processes = std::move(processes);
    return {.draw = [drawing](std::string_view stem, std::string_view text, const meng::agent::PreviewAsk& ask_of) { return drawing->picture(stem, text, ask_of); },
            .look = [drawing] { drawing->look(); }};
}

}  // namespace mstudio::work

namespace mstudio {

namespace {

struct WorksDomain final : Plugin {
    work::Works designed;
    WorksDomain(const std::filesystem::path& directory, work::Processes processes) : designed(directory, std::move(processes)) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&designed}; }
    bool owes() const override { return designed.owes(); }
};

}  // namespace

Domain works(work::Processes processes) {
    return {.manifest = domain_manifest("mstudio.work"),
            .make = [processes = std::move(processes)](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<WorksDomain>(project, processes); },
            .draws = {},
            .jobs = [](Plugin& served) { return static_cast<WorksDomain&>(served).designed.jobs(); }};
}

}  // namespace mstudio
