// meng.agent:work — see work.cppm.
module meng.agent;

import std;
import mlibs.quote;
import openas;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.log;
import mlibs.xdef;

namespace meng::agent {

namespace {

namespace os = mcpplibs::os;

std::string hash_of(std::string_view text) { return "sha256:" + mlibs::hash::sha256_hex(text); }

FileStates states_of(const std::map<std::string, std::string>& texts) {
    FileStates out;
    for (const auto& [path, text] : texts) out.emplace(path, hash_of(text));
    return out;
}

// What differs from `before` to `now`: each file's hash now, "" for one taken away.
FileStates changed_between(const FileStates& before, const FileStates& now) {
    FileStates out;
    for (const auto& [path, hash] : now)
        if (const auto found = before.find(path); found == before.end() || found->second != hash) out.emplace(path, hash);
    for (const auto& [path, hash] : before)
        if (!now.contains(path)) out.emplace(path, "");
    return out;
}

std::string states_json(const FileStates& files) {
    std::string out = "{";
    for (const auto& [path, hash] : files) out += std::format("{}{}:{}", out.size() > 1 ? "," : "", mlibs::quote::json(path), mlibs::quote::json(hash));
    return out + "}";
}

// (A hash that was read is `hash_of`'s form, so its digits are a file's name.)
std::filesystem::path object_of(const std::filesystem::path& objects, std::string_view hash) {
    return objects / std::string(hash.substr(hash.starts_with("sha256:") ? 7 : 0));
}

// A record comes from anywhere, and what it names is written and removed in a copy of the project.
bool a_hash(std::string_view text) {
    return text.size() == 7 + 64 && text.starts_with("sha256:") &&
           std::ranges::all_of(text.substr(7), [](char digit) { return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f'); });
}

// Inside the project on every system: a record made on one is played on another, so `\` parts a path as `/` does, and
// a name of dots and spaces alone is what Windows makes of `..`.
bool inside_project(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.front() == '\\' || (path.size() > 1 && path[1] == ':')) return false;
    if (std::ranges::any_of(path, [](char letter) { return static_cast<unsigned char>(letter) < 0x20; })) return false;
    while (!path.empty()) {
        const std::size_t end = path.find_first_of("/\\");
        const std::string_view name = path.substr(0, end);
        path = end == std::string_view::npos ? std::string_view{} : path.substr(end + 1);
        if (name.size() > 1 && name.find_first_not_of(". ") == std::string_view::npos) return false;
    }
    return true;
}

std::expected<FileStates, std::string> read_states(const mlibs::json::Node& node) {
    FileStates out;
    if (!node) return out;
    if (!node.is_object()) return std::unexpected("`files` is each file's hash by its path");
    for (const auto& [path, hash] : node.members()) {
        const auto text = hash.text();
        if (!text) return std::unexpected("`files` is each file's hash by its path");
        if (!inside_project(path))
            return std::unexpected(std::format("`files`: {} is not a path inside the project (relative to it, with no `..` and no drive)", mlibs::quote::json(path)));
        if (!text->empty() && !a_hash(*text))
            return std::unexpected(std::format("`files`: `{}`: a hash is `sha256:` and 64 lower-case hex digits (\"\": the file taken away)", path));
        out.emplace(std::string(path), std::string(*text));
    }
    return out;
}

std::expected<Requested, std::string> read_step(const mlibs::json::Node& entry, bool recorded) {
    constexpr std::string_view form = "{ at: seconds from the start, as: \"person:…\" or \"agent:…\", request: { op, … } } (or `act: { kind, … }`, told and not asked)";
    Requested out;
    const auto at = entry["at"].number();
    if (!at || *at < 0) return std::unexpected(std::string(form));
    out.at = *at;
    auto files = read_states(entry["files"]);
    if (!files) return std::unexpected(files.error());
    out.files = std::move(*files);
    out.fact = static_cast<std::uint64_t>(std::max<std::int64_t>(0, entry["fact"].integer().value_or(0)));
    if (recorded && !entry["request"] && !entry["act"] && !entry["as"] && !out.files.empty()) return out;  // another program's write
    const auto who = entry["as"].text();
    const auto op = entry["request"]["op"].text();
    const std::size_t known = 3 + (recorded ? static_cast<std::size_t>(static_cast<bool>(entry["fact"])) + static_cast<std::size_t>(static_cast<bool>(entry["files"])) +
                                                  static_cast<std::size_t>(static_cast<bool>(entry["was"])) + static_cast<std::size_t>(static_cast<bool>(entry["kind"]))
                                            : 0);
    if (const auto was = entry["was"]) out.was = was.dump();
    if (const auto kind = entry["kind"]) {
        out.kind = parse_act_kind(kind.text().value_or(""));
        if (!out.kind) return std::unexpected(std::format("`kind` is a kind of act, not {}", kind.dump()));
    }
    if (!who || (!op && !entry["act"]) || entry.size() != known) return std::unexpected(std::string(form));
    const auto actor = openas::parse(*who);
    if (!actor || (actor->kind != openas::Kind::person && actor->kind != openas::Kind::agent))
        return std::unexpected(std::format("`as` is a person or an agent as openas writes one (person:ana, agent:ada), not `{}`", *who));
    out.by = *actor;
    if (!op) {
        auto act = read_what(entry["act"].dump());
        if (!act) return std::unexpected(act.error());
        out.act = std::move(*act), out.act->actor = openas::short_form(out.by), out.op = out.act->operation;
        return out;
    }
    out.op = std::string(*op);
    out.request = entry["request"].dump();
    return out;
}

// A line `{"at":…,"shown":{"fact":…,"began":…,"ended":…,"place":…}}`: when a window showed a step before it.
std::expected<void, std::string> read_shown(const mlibs::json::Node& entry, std::span<Requested> steps) {
    constexpr std::string_view form = "{ at: seconds, shown: { fact: the step's, began: seconds, ended: seconds at or after it, place: of that place alone } }";
    const mlibs::json::Node shown = entry["shown"];
    const auto at = entry["at"].number(), began = shown["began"].number(), ended = shown["ended"].number();
    const auto fact = shown["fact"].integer();
    const bool place = static_cast<bool>(shown["place"]);
    if (entry.size() != 2 || !at || *at < 0 || !shown.is_object() || !fact || !began || !ended || *began < 0 || *ended < *began ||
        shown.size() != (place ? 4u : 3u) || (place && !shown["place"].text()))
        return std::unexpected(std::string(form));
    const auto step = std::ranges::find_if(steps.rbegin(), steps.rend(), [&](const Requested& one) { return one.fact != 0 && std::cmp_equal(one.fact, *fact); });
    if (step == steps.rend()) return std::unexpected(std::format("`shown`: no step before it is on record as fact {}", *fact));
    step->shown = step->shown ? ShownAt{std::min(step->shown->began, *began), std::max(step->shown->ended, *ended)} : ShownAt{*began, *ended};
    return {};
}

}  // namespace

std::expected<Requests, std::string> read_requests(std::string_view text, std::string_view name) {
    Requests out;
    const auto add = [&](Requested step) -> bool {
        if (!out.requests.empty() && step.at < out.requests.back().at) return false;
        out.requests.push_back(std::move(step));
        return true;
    };
    // A list's snapshot: one object with its requests.
    if (const auto whole = mlibs::json::Document::parse(text, std::string(name)); whole && whole->root()["requests"]) {
        const auto root = whole->root();
        if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "requests", 1)) return std::unexpected(std::format("{}: {}", name, *wrong));
        if (!root["requests"].is_array() || root["requests"].size() == 0) return std::unexpected(std::format("{}: /requests: a list of {{ at, as, request }}, at least one", name));
        for (const auto& entry : root["requests"].items()) {
            auto step = read_step(entry, false);
            if (!step) return std::unexpected(std::format("{}: /requests/{}: {}", name, out.requests.size(), step.error()));
            if (!add(std::move(*step))) return std::unexpected(std::format("{}: /requests/{}: `at` is before the entry before it", name, out.requests.size()));
        }
        return out;
    }
    std::size_t number = 0;
    bool headed = false;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        ++number;
        if (line.empty() || line == "\r") continue;
        const auto parsed = mlibs::json::Document::parse(line, std::string(name));
        // A session that ended while a line was being written: what is whole stands.
        if (!parsed && text.empty() && headed) break;
        if (!parsed || !parsed->root().is_object()) return std::unexpected(std::format("{}: line {}: not a JSON object", name, number));
        const auto root = parsed->root();
        if (!headed) {
            if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "requests", 1)) return std::unexpected(std::format("{}: {}", name, *wrong));
            out.began = root["work"]["began"].text().value_or("");
            if (const auto window = root["work"]["window"]; window.is_object()) out.window = window.dump();
            auto files = read_states(root["work"]["files"]);
            if (!files) return std::unexpected(std::format("{}: line {}: {}", name, number, files.error()));
            out.files = std::move(*files);
            headed = out.recorded = true;
            continue;
        }
        if (root["shown"]) {
            if (const auto read = read_shown(root, out.requests); !read) return std::unexpected(std::format("{}: line {}: {}", name, number, read.error()));
            continue;
        }
        auto step = read_step(root, true);
        if (!step) return std::unexpected(std::format("{}: line {}: {}", name, number, step.error()));
        if (!add(std::move(*step))) return std::unexpected(std::format("{}: line {}: `at` is before the line before it", name, number));
    }
    if (!headed) return std::unexpected(std::format("{}: a record begins with its {{\"$format\":\"requests@1\",\"work\":…}}", name));
    return out;
}

// ── recording ──

struct Recorder::State {
    std::shared_ptr<Acts> acts;
    RecordOptions         options;
    std::filesystem::path file, objects;
    std::ofstream         out;
    std::map<std::string, std::string> texts;     // the files as last looked at (compared as they are: nothing hashed that did not change)
    std::set<std::string>              of_start;  // those there were at the start and have not changed since
    std::map<std::string, std::string> aside;     // what a looking step left, by path, not in the record yet
    std::set<std::uint64_t>            facts;     // those a step's line has: what may be said to be shown
    std::string           failed;
    std::size_t           lines = 0;  // written, the header the first
    double                last = 0;   // the latest `at` written
    std::shared_ptr<void> followed;

    void fail(std::string why) {
        if (failed.empty()) failed = std::move(why);
    }
    void keep(const std::string& hash, std::string_view text) {
        const std::filesystem::path object = object_of(objects, hash);
        std::error_code ignored;
        if (std::filesystem::exists(os::fs::extended(object), ignored)) return;
        if (const auto written = os::fs::write_atomic(object, text); !written) fail(written.error().message());
    }
    void line(std::string_view written) {
        ++lines;
        out << written << '\n';
        out.flush();
        if (!out) fail("the record cannot be written");
    }
    // What changed since the files were last looked at, each file's hash now; a start's text is kept before it goes.
    FileStates changes() {
        std::map<std::string, std::string> now = options.texts();
        FileStates changed;
        for (const auto& [path, text] : now)
            if (const auto was = texts.find(path); was == texts.end() || was->second != text) changed.emplace(path, hash_of(text));
        for (const auto& [path, text] : texts)
            if (!now.contains(path)) changed.emplace(path, "");
        for (const auto& [path, hash] : changed)
            if (of_start.erase(path) > 0) keep(hash_of(texts.at(path)), texts.at(path));
        texts = std::move(now);
        return changed;
    }
    void outside(double at) {
        const FileStates changed = changes();
        if (changed.empty()) return;
        for (const auto& [path, hash] : changed)
            if (!hash.empty()) keep(hash, texts.at(path));
        last = std::max(last, at);
        line(std::format("{{\"at\":{:.3f},\"files\":{}}}", last, states_json(changed)));
    }
    // What a looking step left that this one reaches for, written before it: its file changed by it, or named in it.
    void reached(const Act& act, const FileStates& changed) {
        for (auto one = aside.begin(); one != aside.end();) {
            const std::string_view path = one->first, file = path.substr(path.rfind('/') + 1), name = file.substr(0, file.find('.'));
            if (!changed.contains(one->first) && !act.request.contains(std::format("\"{}\"", name)) && !act.request.contains(std::format("\"{}/", name))) {
                ++one;
                continue;
            }
            const std::string hash = hash_of(one->second);
            keep(hash, one->second);
            line(std::format("{{\"at\":{:.3f},\"files\":{}}}", last, states_json(FileStates{{one->first, hash}})));
            one = aside.erase(one);
        }
    }
    void told(const Act& act) {
        // What changes no file costs no look at them.
        const bool reading = act.kind == ActKind::look || act.kind == ActKind::point || act.kind == ActKind::select || act.kind == ActKind::hold || act.kind == ActKind::say;
        if (act.ended < 0) {
            if (!reading && !options.watched) outside(act.at);
            return;
        }
        if (act.kind == ActKind::point && act.actor.starts_with("person") && !options.persons_pointer) return;
        const Act* undone = act.undoes ? acts->of_batch(act.undoes) : nullptr;
        if (options.view && (options.view(act) || (undone && options.view(*undone)))) return;
        last = std::max(last, act.ended);
        if (options.looking && (options.looking(act) || (undone && options.looking(*undone)))) {
            // (What it wrote is no part of the next step's: kept aside.)
            if (!reading)
                for (const auto& [path, hash] : changes()) {
                    if (hash.empty()) aside.erase(path);
                    else aside.insert_or_assign(path, texts.at(path));
                }
            return line(std::format("{{\"at\":{:.3f},\"as\":{},\"act\":{}}}", last, mlibs::quote::json(act.actor), what_of(act)));
        }
        // What changed nothing is not done again when the record is played: kept as the act it was.
        if (act.kind == ActKind::look || act.kind == ActKind::refuse || act.kind == ActKind::ask || act.operation == "approve")
            return line(std::format("{{\"at\":{:.3f},\"as\":{},\"act\":{}}}", last, mlibs::quote::json(act.actor), what_of(act)));
        const FileStates changed = reading ? FileStates{} : changes();
        reached(act, changed);
        std::string written = std::format("{{\"at\":{:.3f},\"as\":{},\"request\":{},\"kind\":\"{}\"", last, mlibs::quote::json(act.actor), act.request, act_kind_name(act.kind));
        if (act.fact) written += std::format(",\"fact\":{}", act.fact), facts.insert(act.fact);
        if (!changed.empty()) written += std::format(",\"files\":{}", states_json(changed));
        if (!act.before.empty()) written += std::format(",\"was\":{}", act.before);
        line(written + "}");
    }
};

Recorder::Recorder(std::unique_ptr<State> state) : state_(std::move(state)) {}
// A session in which no step was written leaves no record. (No text was put into `objects` for it either: one is put
// only with the step that says it.)
Recorder::~Recorder() {
    state_->followed.reset();
    if (state_->lines > 1) return;
    state_->out.close();
    std::error_code error;
    std::filesystem::remove(os::fs::extended(state_->file), error);
    if (error) mlibs::log::warn("meng.agent", "`{}` holds no step and is left: {}", os::fs::utf8(state_->file), error.message());
}

std::expected<std::unique_ptr<Recorder>, std::string> Recorder::start(std::shared_ptr<Acts> acts, RecordOptions options) {
    auto state = std::make_unique<State>();
    state->file = options.directory / (options.name + ".requests.jsonl");
    state->objects = options.directory / "objects";
    std::error_code error;
    std::filesystem::create_directories(os::fs::extended(state->objects), error);
    if (error) return std::unexpected(std::format("`{}`: {}", os::fs::utf8(state->objects), error.message()));
    state->out.open(os::fs::extended(state->file), std::ios::binary | std::ios::trunc);
    if (!state->out) return std::unexpected(std::format("`{}` cannot be written", os::fs::utf8(state->file)));
    state->texts = options.texts();
    for (const auto& [path, content] : state->texts) state->of_start.insert(path);
    state->line(std::format(R"({{"$format":"requests@1","work":{{"began":{}{},"files":{}}}}})", mlibs::quote::json(options.began), options.window.empty() ? std::string() : std::format(",\"window\":{}", options.window),
                            states_json(states_of(state->texts))));
    state->options = std::move(options);
    state->acts = std::move(acts);
    State* const raw = state.get();
    state->followed = state->acts->on_act([raw](const Act& act) { raw->told(act); });
    return std::unique_ptr<Recorder>(new Recorder(std::move(state)));
}

const std::filesystem::path& Recorder::file() const noexcept { return state_->file; }
void Recorder::look(double now) { state_->outside(now); }
std::string_view Recorder::failed() const noexcept { return state_->failed; }
void Recorder::shown(std::uint64_t fact, double began, double ended, std::string_view place) {
    if (!state_->facts.contains(fact) || !(began >= 0) || !(ended >= began) || !std::isfinite(ended)) return;
    std::string where;
    if (!place.empty()) where = std::format(",\"place\":{}", mlibs::quote::json(place));
    state_->line(std::format("{{\"at\":{:.3f},\"shown\":{{\"fact\":{},\"began\":{:.3f},\"ended\":{:.3f}{}}}}}", ended, fact, began, ended, where));
}

namespace {

// The texts of these hashes, from the record's objects ("": the file taken away). Error: one not kept.
std::expected<FilesPut, std::string> kept_texts(const FileStates& files, const std::filesystem::path& objects, std::string_view what) {
    FilesPut out;
    for (const auto& [path, hash] : files) {
        if (hash.empty()) {
            out.emplace(path, std::nullopt);
            continue;
        }
        auto text = os::fs::read(object_of(objects, hash));
        if (!text) return std::unexpected(std::format("`{}`: {} is not kept", path, what));
        if (hash_of(*text) != hash) return std::unexpected(std::format("`{}`: what is kept as {} is not that text", path, what));
        out.emplace(path, std::string(std::move(*text)));
    }
    return out;
}

}  // namespace

std::expected<FilesPut, std::string> as_begun(const Requests& record, const std::filesystem::path& objects, const std::map<std::string, std::string>& now) {
    if (!record.recorded) return FilesPut{};
    return kept_texts(changed_between(states_of(now), record.files), objects, "what it was at the start");
}

std::expected<FilesPut, std::string> written_by_others(const Requested& step, const std::filesystem::path& objects) {
    return kept_texts(step.files, objects, "what another program wrote");
}

std::optional<Differs> differs(const Requests& record, std::size_t step, const std::map<std::string, std::string>& now) {
    if (!record.recorded) return std::nullopt;
    FileStates then = record.files;
    for (std::size_t index = 0; index < std::min(step + 1, record.requests.size()); ++index)
        for (const auto& [path, hash] : record.requests[index].files) {
            if (hash.empty()) then.erase(path);
            else then.insert_or_assign(path, hash);
        }
    const FileStates other = changed_between(then, states_of(now));
    if (other.empty()) return std::nullopt;
    return Differs{step, other.begin()->first, "it is not what it was then"};
}

std::expected<void, Differs> replayed(const Requests& record, const std::filesystem::path& objects, const Replayer& copy) {
    const auto back = as_begun(record, objects, copy.texts());
    if (!back) return std::unexpected(Differs{0, {}, back.error()});
    if (!back->empty())
        if (const auto put = copy.put(*back); !put) return std::unexpected(Differs{0, {}, put.error()});
    for (std::size_t index = 0; index < record.requests.size(); ++index) {
        const Requested& step = record.requests[index];
        if (step.act) continue;
        if (step.by_others()) {
            const auto written = written_by_others(step, objects);
            if (!written) return std::unexpected(Differs{index, {}, written.error()});
            if (const auto put = copy.put(*written); !put) return std::unexpected(Differs{index, {}, put.error()});
        } else if (const auto done = copy.ask(step); !done) {
            return std::unexpected(Differs{index, {}, done.error()});
        }
        if (auto other = differs(record, index, copy.texts())) return std::unexpected(std::move(*other));
    }
    return {};
}

}  // namespace meng::agent
