// Work played again, and made into a film (work.cppm).
module mstudio.cli;

import std;
import openas;
import mcpplibs.os;
import mlibs.hash;
import mlibs.i18n;
import mlibs.json;
import mlibs.time;
import meng.agent;
import meng.agent.control;
import hanim.timeline;
import mrender.raster;
import mstudio;
import mstudio.editors;
import mstudio.project;
import omui;
import omui.agent;
import omui.film;
import omui.host.headless;
import :work;

namespace mstudio::cli::work {

namespace {

namespace agent = meng::agent;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using omui::Rect;

// How long before it is done an act is told, so that its pointer can come from anywhere and its hand do its part; and how
// long an answer that comes later is waited for, the window's clock standing still.
constexpr double told_ahead = 1.4;
constexpr std::chrono::seconds answered_within{60};
constexpr std::string_view caption_slot = "work-caption";
// The place of what is not shown.
constexpr Rect nowhere{std::numeric_limits<float>::quiet_NaN(), 0, 0, 0};

std::string named(const fs::path& path) { return os::fs::utf8(path); }

}  // namespace

std::expected<Work, std::string> read(const fs::path& file, fs::path project) {
    const std::string name = named(file);
    // By its own name, however it was written (`.`, `film/`): its window is titled by it.
    std::error_code unresolved;
    if (fs::path resolved = fs::canonical(project, unresolved); !unresolved) project = std::move(resolved);
    Work work{.project = std::move(project), .record = {}, .texts = {}};
    std::string text;
    if (file.extension() == ".jsonl") {
        const auto recorded = os::fs::read(file);
        if (!recorded) return std::unexpected(std::format("{}: {}", name, recorded.error().message()));
        text = std::string(*recorded), work.texts = file.parent_path() / "objects";
    } else {
        auto snapshot = declared_snapshot(file, "requests");
        if (!snapshot) return std::unexpected(to_text(snapshot.error()));
        text = std::move(*snapshot);
    }
    auto record = agent::read_requests(text, name);
    if (!record) return std::unexpected(record.error());
    work.record = std::move(*record);
    std::optional<openas::Actor> person;
    for (std::size_t index = 0; index < work.record.requests.size(); ++index) {
        const agent::Requested& one = work.record.requests[index];
        if (one.by_others() || one.by.kind != openas::Kind::person) continue;
        if (person && openas::format(*person) != openas::format(one.by))
            return std::unexpected(std::format("{}: /requests/{}: a window has one person at it, `{}` here", name, index, openas::format(*person)));
        person = one.by;
    }
    return work;
}

namespace {

// ── the workbench on a copy of the project ─────────────────────────────────

// A directory of the system's for one run, gone with it.
struct Scratch {
    fs::path path = fs::temp_directory_path() / std::format("mstudio-work-{:08x}", std::random_device{}());
    Scratch() = default;
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(os::fs::extended(path), ignored);
    }
};

// What of a project its work is not done on: what was made from it, its repository and the designer's history; and of
// .mstudio, what one person arranged and did in the workbench there.
constexpr std::array<std::string_view, 6> left{"out", "target", "build", "boards", ".git", ".omui"};
constexpr std::array<std::string_view, 7> own{"workbench.json", "facts.jsonl", "history", "trust.json", "following.json", "work", "reviews"};

// What is in `from` copied to `to`: a link into the project as what it leads to, one that leads out of it left behind,
// so that nothing done on the copy reaches past it (D-455).
void copy_within(const fs::path& from, const fs::path& to, const fs::path& project, std::error_code& error, int depth = 0) {
    std::error_code gone;
    if (fs::is_symlink(fs::symlink_status(from, gone))) {
        const fs::path target = fs::weakly_canonical(from, gone);
        const fs::path rest = target.lexically_relative(project);
        if (gone || rest.empty() || *rest.begin() == ".." || depth > 8 || !fs::exists(os::fs::extended(target), gone)) return;
    }
    if (fs::is_directory(os::fs::extended(from), gone)) {
        fs::create_directories(os::fs::extended(to), error);
        for (auto entries = fs::directory_iterator(os::fs::extended(from), error); !error && entries != fs::directory_iterator(); entries.increment(error))
            copy_within(from / entries->path().filename(), to / entries->path().filename(), project, error, depth + 1);
    } else if (fs::is_regular_file(os::fs::extended(from), gone)) {
        fs::copy_file(os::fs::extended(from), os::fs::extended(to), error);
    }
}

// The project copied to work on it.
std::expected<void, std::string> copy_project(const fs::path& from, const fs::path& to) {
    std::error_code error;
    fs::create_directories(os::fs::extended(to), error);
    const fs::path project = fs::weakly_canonical(from, error);
    for (auto entries = fs::directory_iterator(os::fs::extended(from), error); !error && entries != fs::directory_iterator(); entries.increment(error)) {
        if (std::ranges::contains(left, named(entries->path().filename()))) continue;
        copy_within(from / entries->path().filename(), to / entries->path().filename(), project, error);
    }
    if (error) return std::unexpected(std::format("`{}` cannot be copied to be worked on: {}", named(from), error.message()));
    for (const std::string_view name : own) fs::remove_all(os::fs::extended(to / ".mstudio" / name), error);
    return {};
}

// Files as the record has them put into the project: each by its domain, whose name its path begins with.
std::expected<void, std::string> put(Project& project, const agent::FilesPut& files) {
    if (files.empty()) return {};
    agent::Sources& sources = *project.history().sources();
    std::map<std::string, std::string> texts = sources.texts();
    for (const auto& [path, text] : files) {
        if (text) texts.insert_or_assign(path, *text);
        else texts.erase(path);
    }
    if (const auto done = sources.apply(texts, agent::Sources::Reason::switch_to); !done) return std::unexpected(std::format("the files cannot be put as the record has them: {}", done.error()));
    return {};
}

// The workbench on a copy of the project, as the work found it.
class Stage {
public:
    static std::expected<std::unique_ptr<Stage>, std::string> open(const Work& work, const Look& look, const Opens& opens, bool seen_by_none = false) {
        auto stage = std::unique_ptr<Stage>(new Stage(work, look));
        stage->copy_ = stage->scratch_.path / work.project.filename();
        if (const auto copied = copy_project(work.project, stage->copy_); !copied) return std::unexpected(copied.error());
        const auto opened = [&] {
            Opening opening = opens(stage->copy_);
            opening.directory = stage->copy_, opening.record = false, opening.watches = false;
            for (const agent::Requested& one : work.record.requests)
                if (!one.by_others() && one.by.kind == openas::Kind::person) opening.person = one.by;
            return Project::open(std::move(opening));
        };
        // A record says what each file was when the work began: those that are otherwise since are put back.
        if (work.record.recorded) {
            const auto now = opened();
            if (!now) return std::unexpected(now.error());
            const auto files = agent::as_begun(work.record, work.texts, (*now)->history().sources()->texts());
            if (!files) return std::unexpected(files.error());
            if (const auto back = put(**now, *files); !back) return std::unexpected(back.error());
            (*now)->save();  // opened again below, from its files
            // One that came since and is still a source: a module the manifest names (a film of the work itself, say) is
            // left where it is by its domain. Not in the copy.
            for (const auto& [path, text] : (*now)->history().sources()->texts())
                if (std::error_code gone; !work.record.files.contains(path)) fs::remove(os::fs::extended(stage->copy_ / os::fs::from_utf8(path.substr(path.find('/') + 1))), gone);
        }
        auto project = opened();
        if (!project) return std::unexpected(project.error());
        stage->project_ = std::move(*project);
        omui::Runtime& runtime = stage->window.runtime();
        if (auto language = mlibs::i18n::Locale::parse(look.language)) omui::languages().request({std::move(*language)});
        stage->project_->attach(runtime);
        stage->bound();
        // The film's look, whatever the system prefers and the person here has set.
        if (const auto put = editors::set_appearance(runtime, look.theme); !put) return std::unexpected(put.error());
        stage->project_->studio().refresh();  // (the tables of acts go over the look)
        stage->project_->studio().sizes_only = seen_by_none;
        stage->window.mount("main", editors::window(stage->project_->studio()));
        // Who is at work, over the window as its host mounts it; a spectator's: the person here is marked too.
        runtime.set_slot_presented(omui::agent_presence_slot, false);
        runtime.mount(omui::agent_presence_slot, omui::agent_presence({.id = "presence"}));
        runtime.kernel_books().person.clear();
        runtime.set(runtime.find(omui::agent_presence_slot), "pace", omui::Value(look.pace));
        if (!look.acts.is_null()) {
            omui::Theme theme = runtime.theme();
            if (const auto over = omui::put_acts(theme, look.acts); !over)
                return std::unexpected(std::format("the motions of acts: {}: {}", over.error().front().pointer, over.error().front().message));
            runtime.set_theme(std::move(theme));
        }
        stage->show(look.shown);
        // The window as it was laid out when the work began; one that cannot be put is as the project opens.
        if (!work.record.window.empty()) (void)stage->project_->studio().ask(std::format(R"({{"op":"workbench.layout.set","layout":{}}})", work.record.window));
        // What is asked at the start sets the window up: the film begins once it is at rest.
        if (const auto set_up = stage->ask_until(0); !set_up) return std::unexpected(set_up.error());
        (void)stage->window.settle();
        stage->clock_ = stage->window.now().count();
        return stage;
    }
    ~Stage() {
        if (project_) project_->detach(window.runtime());
    }
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;

    // Asks everything up to `moment` of the work not asked yet. Error: what was refused, its place in the work first.
    std::expected<void, std::string> ask_until(double moment) {
        const std::vector<agent::Requested>& requests = work_.record.requests;
        const std::size_t first = next;
        for (; next < requests.size() && requests[next].at <= moment; ++next) {
            const agent::Requested& one = requests[next];
            asking = next;
            reach(one.at);
            if (const auto done = one.act ? tell(one) : one.by_others() ? write(one) : ask(one); !done)
                return std::unexpected(std::format("/requests/{} (at {} s, {}, {}) {}", next, one.at, one.by_others() ? "another program" : openas::format(one.by),
                                                   one.by_others() ? "a file written" : one.op, done.error()));
        }
        // Written before a frame is drawn: what the window says of its files is not how fast a disk was.
        if (next != first) project_->save();
        if (std::isfinite(moment)) reach(moment);
        return {};
    }
    // Of a record: the file the request asked last left otherwise than it did then.
    [[nodiscard]] std::optional<agent::Differs> differs() const {
        if (refused_) return std::nullopt;  // the copy is what this film may do to it
        return work_.record.recorded ? agent::differs(work_.record, asking, project_->history().sources()->texts()) : std::nullopt;
    }
    void show(std::string_view shown) { window.runtime().set(window.runtime().find(omui::agent_presence_slot), "shown", omui::Value(std::string(shown))); }

    omui::Headless window;
    std::size_t next = 0, asking = 0;  // the first not asked yet, and the one asked last

private:
    // The work's time goes on to `moment`. A film presses a wait and slows a stretch, its window's clock with it; what is
    // held for a while (a claim's lease) is held as long as it was in the work: the difference goes off it here.
    void reach(double moment) {
        const double clock = window.now().count();
        if (const auto& claims = window.runtime().kernel_books().claims) claims->passed((moment - work_time_) - (clock - clock_));
        work_time_ = moment, clock_ = clock;
    }

    // (Painted in the first run too, whose pixels nobody asks for: an editor knows where a thing is once it has painted it.
    // The documents' pictures in it are blanks of their size.)
    Stage(const Work& work, const Look& look)
        : window([&] {
              omui::HeadlessOptions options;
              options.size = look.window;
              options.scale = static_cast<float>(look.scale);
              options.app = "dev.meng.studio";
              static const auto fonts = omui::headless_fonts();  // read once for the runs of one process
              options.fonts = fonts.get();
              return options;
          }()),
          work_(work) {}

    // What another program wrote while the work was done.
    std::expected<void, std::string> write(const agent::Requested& one) {
        const auto files = agent::written_by_others(one, work_.texts);
        if (!files) return std::unexpected(files.error());
        if (const auto done = put(*project_, *files); !done) return done;
        project_->studio().refresh();
        return {};
    }

    // What changed nothing then changes nothing now: the act is told, a look costing no reading.
    std::expected<void, std::string> tell(const agent::Requested& one) {
        auto& books = window.runtime().kernel_books();
        agent::Acts& book = *books.acts;
        agent::Act act = *one.act;
        act.at = window.now().count();
        if (books.presence) books.presence->come(act.actor, act.at);
        act.number = book.begin(act);
        act.ended = act.at;
        book.end(act);
        return {};
    }

    // The person asks through the window's studio, each agent through a session of its own on the books the window keeps.
    // What the work's requests may do here is what its actors could do inside the copy (D-455): a record or a list is a
    // claim about what was done, whoever it names. Nothing asks a person; what is refused is said once and left out.
    std::expected<void, std::string> ask(const agent::Requested& asked) {
        if (const std::string outside = leaves(asked.request); !outside.empty()) return refuse(asked, std::format("`{}` names a path outside the project's copy", outside));
        if (asked.by.kind == openas::Kind::person) {
            const auto reply = project_->studio().ask(asked.request);
            if (reply.later) return std::unexpected(std::string("not answered at once"));
            if (!reply.done && (reply.code == openas::error_code::refused || reply.code == openas::error_code::needs_answer)) return refuse(asked, reply.text);
            if (!reply.done) return std::unexpected(std::format("refused ({}): {}", reply.code, reply.text));
            return {};
        }
        // What one says they are about to do is the window's to show; nothing else is done to the window by its own operations.
        if (asked.op.starts_with("ui.") && asked.op != "ui.intend") return refuse(asked, "an operation on the window itself, not on the project");
        auto& session = agents_[openas::format(asked.by)];
        auto& books = window.runtime().kernel_books();
        if (!session) {
            const Governance rule = project_->workbench().governance();
            std::vector<agent::Subject*> held = project_->studio().held();
            held.push_back(&interface_);
            session = std::make_unique<agent::SubjectSession>(std::move(held),
                                                              agent::SessionOptions{.access = rule.access, .actor = asked.by, .facts = rule.facts, .changes = rule.changes, .annotations = rule.annotations,
                                                                                    .claims = rule.claims, .clock = rule.clock, .presence = rule.presence, .acts = rule.acts,
                                                                                    .wake = books.wake, .role_of = books.role_of});
        }
        std::optional<std::int64_t> ended;
        std::string code, text;
        session->request(asked.request, [&](std::string_view record) {
            const auto parsed = mlibs::json::Document::parse(record, "record");
            if (!parsed) return;
            const auto root = parsed->root();
            const auto kind = root["kind"].text().value_or("");
            if (kind == "error") code = root["code"].text().value_or(""), text = root["text"].text().value_or("");
            if (kind == "result") ended = root["exitCode"].integer().value_or(-1);
        });
        // What is answered later is waited for with the clock held: how long it takes here is not in the picture.
        if (!ended) (void)window.wait([&] { return session->poll(), ended.has_value(); }, answered_within);
        if (!ended) return std::unexpected(std::format("not answered within {}", answered_within));
        if (*ended != 0 && (code == openas::error_code::refused || code == openas::error_code::needs_answer)) return refuse(asked, text);
        if (*ended != 0) return std::unexpected(std::format("refused ({}): {}", code, text));
        return {};
    }

    // Left out, and said in the answer.
    std::expected<void, std::string> refuse(const agent::Requested& asked_of, std::string_view why) {
        refused_ = true;
        work_.left_out->insert(std::format("/requests/{} ({}, {}) is left out of this film, which reads and changes only its own copy of the project: {}", asking,
                                           openas::format(asked_of.by), asked_of.op, why));
        return {};
    }

    // A path a request names that does not stay in the copy (the members that name files, wherever in it they are).
    static std::string leaves(std::string_view request) {
        const auto parsed = mlibs::json::Document::parse(request, "request");
        return parsed ? leaves(parsed->root()) : std::string();
    }
    static std::string leaves(const mlibs::json::Node& node) {
        constexpr std::array<std::string_view, 12> names_files{"file", "path", "out", "dir", "directory", "from", "to", "source", "script", "replay", "work", "bundle"};
        for (const auto& item : node.items())
            if (std::string outside = leaves(item); !outside.empty()) return outside;
        for (const auto& [member, one] : node.members()) {
            if (std::string outside = leaves(one); !outside.empty()) return outside;
            if (!std::ranges::contains(names_files, std::string_view(member))) continue;
            const std::string value = one.text().value_or("");
            if (value.empty()) continue;
            std::string parted = value;
            std::ranges::replace(parted, '\\', '/');
            const bool whole = parted.front() == '/' || (parted.size() > 1 && parted[1] == ':');
            if (whole || std::ranges::any_of(std::views::split(parted, '/'), [](const auto& part) { return std::string_view(part.begin(), part.end()) == ".."; })) return value;
        }
        return {};
    }

    // The window's sessions bounded to the copy: reading and reversible changes, no question to anyone, no agreement
    // to run what this user has not agreed to.
    void bound() {
        namespace control = agent::control;
        control::Policy policy;
        policy.mode = control::Mode::dual_user;
        policy.cap = openas::Cap{openas::Effect::reversible};
        policy.source = "a film of work";
        Governance rule = project_->workbench().governance();
        rule.access = std::make_shared<control::Access>(std::move(policy));
        rule.levels = nullptr;
        rule.approvals = nullptr;
        rule.binds_person = true;
        project_->workbench().govern(rule);
        project_->studio().share(rule);
        project_->plugins().agrees_to_nothing();
    }

    const Work& work_;
    double work_time_ = 0, clock_ = 0;  // the moment of the work it is at, and the window's clock then
    Scratch scratch_;
    fs::path copy_;
    bool refused_ = false;
    std::unique_ptr<Project> project_;
    omui::agent::Protocol protocol_{window.runtime(), {.app = "dev.meng.studio"}};
    omui::agent::InterfaceSubject interface_{window.runtime(), protocol_};
    std::map<std::string, std::unique_ptr<agent::SubjectSession>> agents_;
};

}  // namespace

std::uint64_t state_of(const fs::path& project) {
    std::string files;
    std::error_code error;
    for (auto entries = fs::recursive_directory_iterator(os::fs::extended(project), fs::directory_options::skip_permission_denied, error); !error && entries != fs::recursive_directory_iterator(); entries.increment(error)) {
        const std::string name = named(entries->path().filename());
        const bool aside = entries.depth() == 0 ? std::ranges::contains(left, name) : entries.depth() == 1 && entries->path().parent_path().filename() == ".mstudio" && std::ranges::contains(own, name);
        if (aside) entries.disable_recursion_pending();
        else if (entries->is_regular_file(error)) files += std::format("{}|{}|{}\n", named(entries->path()), entries->file_size(error), entries->last_write_time(error).time_since_epoch().count());
    }
    return mlibs::hash::fnv1a(files);
}

// ── a first run ────────────────────────────────────────────────────────────

namespace {

// What is shown of a stretch: the run itself, unseen, its acts and where their places were.
class FirstRun final : public Seeing {
public:
    FirstRun(const Work& work) : work_(work) {}  // (its own copy: whoever asks may let theirs go)

    std::expected<void, std::string> open(const Look& look, const Opens& opens, double from) {
        Look unseen = look;
        unseen.shown = "off";
        auto opened = Stage::open(work_, unseen, opens, true);
        if (!opened) return std::unexpected(opened.error());
        stage_ = std::move(*opened);
        const std::vector<agent::Requested>& requests = work_.record.requests;
        out_ = {.acts = {}, .length = requests.empty() ? 0 : requests.back().at};
        // The window's clock is the work's.
        began_ = stage_->window.now().count();
        // What came before the stretch sets it up, with nothing stepped between.
        if (from > 0 && stage_->next < requests.size() && requests[stage_->next].at < from) {
            if (const auto skipped = ask(std::nextafter(from, 0.0)); !skipped) return skipped;
            (void)stage_->window.settle(omui::seconds(2));
            began_ = stage_->window.now().count() - from;
        }
        omui::Runtime& runtime = stage_->window.runtime();
        told_ = runtime.kernel_books().acts->on_act([this](const agent::Act& act) {
            if (act.ended < 0) {
                began_at_[act.number] = places_of(act);
                return;
            }
            std::vector<Rect> before = began_at_[act.number];
            began_at_.erase(act.number);
            // (One that names its places only once it is done: as they still are in the last frame.)
            if (before.size() != act.targets.size()) before = places_of(act);
            out_.acts.push_back({.act = act, .asked = stage_->asking, .before = std::move(before), .places = {}, .role = stage_->window.runtime().role_of(act.actor)});
        });
        return {};
    }

    // What is due at one moment, then a frame to lay out what came of it: where its places are now.
    std::expected<void, std::string> until(double moment) override {
        const std::vector<agent::Requested>& requests = work_.record.requests;
        while (stage_->next < requests.size() && requests[stage_->next].at <= moment) {
            const double at = requests[stage_->next].at;
            if (began_ + at > stage_->window.now().count()) (void)stage_->window.step({}, omui::seconds(began_ + at));
            if (const auto asked = ask(at); !asked) return asked;
            (void)stage_->window.step();
            for (; placed_ < out_.acts.size(); ++placed_) {
                Done& done = out_.acts[placed_];
                done.places = places_of(done.act);
                const double lasted = std::max(0.0, done.act.ended - done.act.at);
                done.act.at = requests[done.asked].at, done.act.ended = done.act.at + lasted;
            }
        }
        return {};
    }
    const Seen& seen() const noexcept override { return out_; }
    Seen take() && { return std::move(out_); }

private:
    std::expected<void, std::string> ask(double moment) {
        if (const auto asked = stage_->ask_until(moment); !asked) return asked;
        if (const auto differs = stage_->differs())
            return std::unexpected(std::format("/requests/{} (at {} s, {}) left `{}` otherwise than when it was recorded: {}", differs->step, work_.record.requests[differs->step].at,
                                               work_.record.requests[differs->step].op, differs->file, differs->why));
        return {};
    }
    std::vector<Rect> places_of(const agent::Act& act) const {
        std::vector<Rect> places;
        for (std::size_t each = 0; each < act.targets.size(); ++each)
            places.push_back(omui::place_shown(stage_->window.runtime(), act.targets[each], each == 0 && act.place.count ? &act.place : nullptr).value_or(nowhere));
        return places;
    }

    const Work work_;
    Seen out_;
    std::map<std::uint64_t, std::vector<Rect>> began_at_;  // of those under way
    std::size_t placed_ = 0;
    double began_ = 0;  // the window's clock at the work's 0
    std::unique_ptr<Stage> stage_;
    std::shared_ptr<void> told_;  // (after the stage: gone before it)
};

}  // namespace

std::expected<std::unique_ptr<Seeing>, std::string> seeing(const Work& work, const Look& look, const Opens& opens, double from) {
    auto run = std::make_unique<FirstRun>(work);
    if (const auto opened = run->open(look, opens, from); !opened) return std::unexpected(opened.error());
    return run;
}

std::expected<Seen, std::string> seen(const Work& work, const Look& look, const Opens& opens) {
    FirstRun run(work);
    if (const auto opened = run.open(look, opens, 0); !opened) return std::unexpected(opened.error());
    if (const auto done = run.until(std::numeric_limits<double>::infinity()); !done) return std::unexpected(done.error());
    return std::move(run).take();
}

hanim::timeline::Timeline whole(const Seen& seen, const Look& look, double after) {
    using namespace hanim::timeline;
    Timeline cut{.name = "work"};
    cut.width = static_cast<std::int32_t>(std::lround(look.window.width)), cut.height = static_cast<std::int32_t>(std::lround(look.window.height));
    cut.tracks.push_back({.name = "work", .kind = Kind::video, .muted = false, .clips = {}});
    cut.tracks.back().clips.push_back({.name = "", .source = "work", .at = 0, .length = mlibs::time::from_seconds(seen.length + after)});
    return cut;
}

hanim::timeline::Timeline first(const Seen& seen, const omui::Theme& theme, const Look& look, const hanim::timeline::Direction& rules, double after) {
    const auto happened = happenings(seen, theme, look);
    auto cut = hanim::timeline::first_cut(happened, seen.length + after, static_cast<std::int32_t>(std::lround(look.window.width)), static_cast<std::int32_t>(std::lround(look.window.height)), rules);
    cut.name = "work";
    return cut;
}

// ── the film ───────────────────────────────────────────────────────────────

namespace {

class Played final : public Film {
public:
    Played(const Work& work, const Seen& seen, hanim::timeline::Timeline cut, const Look& look, mlibs::time::Rate rate, const Opens& opens, Seeing* seeing)
        : work_(work), seen_(seen), cut_(std::move(cut)), look_(look), rate_(rate), opens_(opens), frames_(window_, cut_, rate, std::string(caption_slot), Step{this}), seeing_(seeing),
          follows_(follows_camera(cut_)) {}

    std::expected<void, std::string> open() {
        auto opened = Stage::open(work_, look_, opens_);
        if (!opened) return std::unexpected(opened.error());
        window_.of = &(*opened)->window;
        stage_ = std::move(*opened);
        clip_.reset(), told_ = 0, said_.clear();
        if (const auto written = rewrite(); !written) return written;
        // Where an act's places will be: as the first run saw them, by the number every run gives it.
        stage_->window.runtime().kernel_books().foreseen = [this](std::uint64_t number) -> std::vector<Rect> {
            const auto found = std::ranges::find(seen_.acts, number, [](const Done& done) { return done.act.number; });
            return found == seen_.acts.end() ? std::vector<Rect>{} : found->places;
        };
        follow();
        return {};
    }
    std::size_t count() const override { return frames_.count(); }
    std::expected<const mrender::raster::Surface*, std::string> frame(std::size_t index) override { return frames_.frame(index); }

private:
    // The window of the moment: a cut that goes back in the work opens it anew.
    struct Window {
        omui::Headless* of = nullptr;
        [[nodiscard]] omui::Runtime& runtime() const { return of->runtime(); }
        [[nodiscard]] const mrender::raster::Surface& pixels() const { return of->pixels(); }
        [[nodiscard]] auto framed(Rect shown, std::string_view fixed) const { return of->framed(shown, fixed); }
    };
    // The camera of a cut that follows: on what was done, as far as it has been seen.
    void follow() {
        if (!follows_ || followed_ == seen_.acts.size()) return;
        followed_ = seen_.acts.size();
        const auto framed = hanim::timeline::framed_on(cut_, happenings(seen_, omui::Theme::light(), look_));
        if (const auto track = std::ranges::find(framed.tracks, "camera", &hanim::timeline::Track::name); track != framed.tracks.end()) frames_.camera(*track);
    }
    struct Step {
        Played* film;
        std::expected<void, std::string> operator()(const hanim::timeline::Moment& moment, double at) const { return film->step(moment, at); }
    };

    // The acts the cut shows otherwise (put_cut_acts) over the window's theme.
    std::expected<void, std::string> rewrite() {
        omui::Runtime& runtime = stage_->window.runtime();
        omui::Theme theme = runtime.theme();
        const auto put = put_cut_acts(theme, cut_, look_, seen_);
        if (!put) return std::unexpected(put.error());
        if (*put) runtime.set_theme(std::move(theme));
        return {};
    }

    // A frame `at` seconds into the film: the window where the work is then, its clock there.
    std::expected<void, std::string> step(const hanim::timeline::Moment& moment, double at) {
        if (moment.record)
            if (const auto there = go_to(at, mlibs::time::to_seconds(*moment.record)); !there) return there;
        if (said_ != moment.words || level_ != moment.words_level) {
            said_ = moment.words, level_ = moment.words_level;
            omui::Runtime& runtime = stage_->window.runtime();
            if (said_.empty()) runtime.unmount(caption_slot);
            else runtime.mount(caption_slot, omui::film_caption(look_.window, said_, level_));
        }
        (void)stage_->window.step({}, omui::seconds(offset_ + at));
        return {};
    }

    // The stage brought to where the work is at a moment of the film: what a cut leaves out is asked unseen, what lies
    // before the moment it is at is worked anew; then what comes next is told, and what is due asked.
    std::expected<void, std::string> go_to(double at, double record) {
        const hanim::timeline::Track& track = *std::ranges::find(cut_.tracks, "work", &hanim::timeline::Track::name);
        // The frame it is, and that frame's moment as the cut's frames count it.
        const double fps = static_cast<double>(rate_.num) / static_cast<double>(rate_.den);
        const mlibs::time::Flicks film = std::llround(at * fps) * mlibs::time::flicks_per_second * rate_.den / rate_.num;
        const auto clip = static_cast<std::size_t>(std::ranges::find_if(track.clips, [&](const hanim::timeline::Clip& one) { return one.covers(film); }) - track.clips.begin());
        const auto ends = [&](std::size_t index) { return track.clips[index].source_at(track.clips[index].end()); };
        // Clips that follow one another in the record too are one stretch of it.
        const auto follows = [&](std::size_t index) { return index > 0 && std::abs(track.clips[index].in - ends(index - 1)) <= 1; };
        if (clip_ != clip && !(clip_ && clip == *clip_ + 1 && follows(clip))) {
            const double from = mlibs::time::to_seconds(track.clips[clip].in);
            const std::vector<agent::Requested>& requests = work_.record.requests;
            if (stage_->next > 0 && requests[stage_->next - 1].at > from)
                if (const auto anew = open(); !anew) return anew;
            // Up to where the stretch begins, but not what is asked just then.
            if (stage_->next < requests.size() && requests[stage_->next].at < from) {
                stage_->show("off");
                if (const auto skipped = stage_->ask_until(std::nextafter(from, 0.0)); !skipped) return skipped;
                (void)stage_->window.settle(omui::seconds(2));
                stage_->show(look_.shown);
            }
            offset_ = stage_->window.now().count() + 1.0 / fps - at;
            told_ = static_cast<std::size_t>(std::ranges::find_if(seen_.acts, [&](const Done& done) { return done.act.at >= from && done.act.at > 0; }) - seen_.acts.begin());
        }
        clip_ = clip;
        std::size_t last = clip;
        while (last + 1 < track.clips.size() && follows(last + 1)) ++last;
        const double until = mlibs::time::to_seconds(ends(last));
        // Seen as far as what is told now: the film's moment `told_ahead` on.
        if (seeing_) {
            const auto ahead = hanim::timeline::record_time(cut_, film + mlibs::time::from_seconds(told_ahead));
            if (const auto seen = seeing_->until(ahead ? mlibs::time::to_seconds(*ahead) : until); !seen) return seen;
            follow();
        }
        for (; told_ < seen_.acts.size() && seen_.acts[told_].act.at < until; ++told_) {
            agent::Act act = seen_.acts[told_].act;
            const auto due = hanim::timeline::film_time(cut_, mlibs::time::from_seconds(act.at));
            if (!due) continue;
            // The frame it is first seen done in.
            const double seen_at = std::ceil(mlibs::time::to_seconds(*due) * fps - 1e-6) / fps;
            if (seen_at - at > told_ahead) break;
            if (seen_at <= at) continue;
            act.ended = offset_ + seen_at + std::max(0.0, act.ended - act.at);
            act.at = offset_ + seen_at;
            stage_->window.runtime().kernel_books().acts->expect(act);
        }
        return stage_->ask_until(record);
    }

    const Work& work_;
    const Seen& seen_;
    hanim::timeline::Timeline cut_;
    Look look_;
    mlibs::time::Rate rate_;
    Opens opens_;
    std::unique_ptr<Stage> stage_;
    Window window_;
    omui::CutFrames<Window, Step> frames_;
    std::string said_;                 // the words over it, and how much they are there
    double level_ = 0;
    std::optional<std::size_t> clip_;  // of the track `work`, the one it is in
    double offset_ = 0;                // the window's clock when the film begins
    std::size_t told_ = 0;             // the acts told, those before this one
    Seeing* seeing_ = nullptr;
    bool follows_ = false;             // the camera is the film's to work out, from what was done
    std::size_t followed_ = 0;         // the acts it is framed on
};

}  // namespace

bool follows_camera(const hanim::timeline::Timeline& cut) {
    const auto camera = std::ranges::find(cut.tracks, "camera", &hanim::timeline::Track::name);
    return camera != cut.tracks.end() && camera->clips.empty() && !camera->muted;
}

std::expected<std::unique_ptr<Film>, std::string> film(const Work& work, const Seen& seen, hanim::timeline::Timeline cut, const Look& look, mlibs::time::Rate rate, const Opens& opens, Seeing* seeing) {
    if (const auto wrong = hanim::timeline::check(cut); !wrong.empty()) return std::unexpected(std::format("the cut does not hold together: {}", wrong.front()));
    if (std::ranges::find(cut.tracks, "work", &hanim::timeline::Track::name) == cut.tracks.end()) return std::unexpected(std::string("the cut shows nothing of the work: it has no track `work`"));
    auto played = std::make_unique<Played>(work, seen, std::move(cut), look, rate, opens, seeing);
    if (const auto opened = played->open(); !opened) return std::unexpected(opened.error());
    return played;
}

}  // namespace mstudio::cli::work
