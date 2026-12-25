module mstudio.project;

import std;
import openas;
import meng.agent;
import meng.agent.documents;
import meng.agent.documents.code;
import mlibs.json;
import mlibs.project;
import mlibs.rhi;
import mcpplibs.os;
import omui.view;
import hanim.studio;
import meng.audio;
import meng.video;
import hanim.timeline.tool;
import hanim.machine.tool;
import hanim.rig.tool;
import :notice;

namespace mstudio {

namespace {

// hanim's documents as a built-in domain plugin: what the workbench's editors open.
struct AnimationDomain final : Plugin {
    hanim::studio::Documents documents;
    std::shared_ptr<const Shots> shots;          // its documents drawn for whoever borrows them (Shared::shots)
    hanim::timeline::tool::Timelines timelines;  // the project's timelines, designed (`timeline`)
    hanim::machine::tool::Machines machines;     // the project's state machines, designed (`machine`)
    hanim::rig::tool::Rigs rigs;                 // the project's two-dimensional rigs, designed (`rig`)
    // A project's code imports what the owners of its kinds offer (D-420): carried here, since a project of its own is in no
    // workspace that offers them.
    AnimationDomain(const std::filesystem::path& directory, TimelinePictures cuts, meng::agent::documents::code::Projects* projects)
        : documents(directory, {{"meng/audio", std::string(meng::audio::typescript())}, {"meng/video", std::string(meng::video::typescript())}}, projects), timelines(directory, std::move(cuts.draw), std::move(cuts.look)), machines(directory),
          rigs(directory) {
        documents.write_behind(true);  // a window's frame does not wait for the disk
        timelines.write_behind(true);
    }
    std::vector<meng::agent::Subject*> subjects() override { return {&documents, &timelines, &machines, &rigs}; }
};

// The project's history as a plugin of the workbench: one subject, over the domains' sources.
struct HistoryService final : Plugin {
    ProjectHistory* history;
    explicit HistoryService(ProjectHistory* of) : history(of) {}
    std::vector<meng::agent::Subject*> subjects() override { return {history}; }
};

}  // namespace

namespace {

// A project is called what its directory is.
std::string called(const std::filesystem::path& directory) {
    std::error_code error;
    std::filesystem::path whole = std::filesystem::weakly_canonical(directory, error);
    if (error) whole = directory;
    return mcpplibs::os::fs::utf8((whole.has_filename() ? whole : whole.parent_path()).filename());
}

// What a project starts from, as its manifest names it (`[package.metadata.openmui.entries]`: its film, its page): the
// addresses its modules export them at.
std::vector<std::string> starts_from(const std::filesystem::path& directory) {
    std::vector<std::string> out;
    const auto project = mlibs::project::read(directory);
    if (!project) return out;
    for (const mlibs::project::Package& package : project->packages)
        if (package.relative.empty())
            for (const mlibs::project::Entry& entry : package.entries) out.push_back(entry.value.empty() ? entry.file : std::format("{}#{}", entry.file, entry.value));
    return out;
}

// Whether a step only looks at the record, or at what is made of it: the subject `work`'s. Told when the record is played
// and not asked again (D-445): the copy it is played on has no record of itself to look at.
bool looks_at_the_record(const meng::agent::Act& act) {
    return act.operation.starts_with("work.") || std::ranges::any_of(act.targets, [](const auto& one) { return one.subject == "work"; });
}

// Whether its motions are shown, their pace (the settings `participants.*`): a person's view of the work and no work,
// so no step of its record (D-438). Nor is looking at what was missed (D-445): what asks for the passing cut.
bool of_the_view(const meng::agent::Act& act) {
    if (act.request.contains(std::format("\"{}", passing_cut))) return true;
    if (act.operation != "workbench.settings.set") return false;
    const auto request = mlibs::json::Document::parse(act.request, "request");
    return request && request->root()["name"].text().value_or("").starts_with("participants.");
}

}  // namespace

Manifest domain_manifest(std::string name) {
    Manifest manifest;
    manifest.name = std::move(name);
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

namespace {

// A moment of a document in vectors.
std::expected<editors::Drawing, std::string> drawing_of(hanim::studio::Documents& documents, std::string_view of, double time) {
    auto drawn = documents.drawn(of, time);
    if (!drawn) return std::unexpected(drawn.error());
    return editors::Drawing{.list = drawn->list, .width = drawn->width, .height = drawn->height, .background = drawn->background, .sharp = drawn->sharp, .world = std::move(drawn->world)};
}

// The middle of a picture, `width` × `height` of it; none: it is smaller.
std::optional<meng::agent::Picture> middle_of(meng::agent::Picture whole, std::uint32_t width, std::uint32_t height) {
    if (whole.width < width || whole.height < height) return std::nullopt;
    if (whole.width == width && whole.height == height) return whole;
    std::string bytes;
    bytes.reserve(std::size_t{width} * height * 4);
    const std::size_t left = (whole.width - width) / 2, top = (whole.height - height) / 2;
    for (std::size_t row = 0; row < height; ++row) bytes.append(whole.bytes, ((top + row) * whole.width + left) * 4, std::size_t{width} * 4);
    whole.bytes = std::move(bytes), whole.width = width, whole.height = height;
    return whole;
}

std::shared_ptr<const Shots> shots_of(hanim::studio::Documents& documents) {
    auto shots = std::make_shared<Shots>();
    shots->picture = [&documents](std::string_view shot, double time, std::uint32_t width, std::uint32_t height, const meng::agent::PreviewAsk& asked) -> std::optional<std::expected<meng::agent::Picture, std::string>> {
        const auto stage = documents.extent(shot);
        if (!stage) return std::nullopt;
        const double wide = stage->width, high = stage->height;
        // Of the film's shape, as a film's own source asks: a pixel or so over is left off.
        if (std::abs(width * high - height * wide) > wide) return std::nullopt;
        auto picture = documents.preview({.at = std::string(shot), .time = time, .scale = std::max(width / wide, height / high), .moving = asked.moving, .let_go = asked.let_go});
        if (!picture) return std::unexpected(picture.error());
        auto middle = middle_of(std::move(*picture), width, height);
        if (!middle) return std::nullopt;
        return std::move(*middle);
    };
    shots->drawing = [&documents](std::string_view shot, double time) { return drawing_of(documents, shot, time); };
    return shots;
}

}  // namespace

Domain animation(std::function<mlibs::rhi::Device*()> draws_on, std::function<TimelinePictures(const std::filesystem::path& project)> cuts,
                 std::shared_ptr<Shared> shared) {
    return {.manifest = domain_manifest("hanim.documents"),
            .make = [draws_on = std::move(draws_on), cuts = std::move(cuts), shared = std::move(shared)](const std::filesystem::path& project) -> std::unique_ptr<Plugin> {
                auto domain = std::make_unique<AnimationDomain>(project, cuts ? cuts(project) : TimelinePictures{}, shared ? &shared->code : nullptr);
                if (draws_on) domain->documents.draw_on(draws_on);
                if (shared) {
                    domain->shots = shots_of(domain->documents);
                    shared->shots[meng::agent::documents::directory_of(project)] = domain->shots;
                }
                return domain;
            },
            // hanim's moments in vectors: what the preview draws on the window's device (its display list, no picture read back).
            .draws = Domain::Drawer{"document", [](Plugin& served) -> editors::Drawer {
                                        auto& documents = static_cast<AnimationDomain&>(served).documents;
                                        return [&documents](std::string_view of, double time) { return drawing_of(documents, of, time); };
                                    },
                                    [](Plugin& served) { static_cast<AnimationDomain&>(served).documents.device_leaves(); }},
            .pictured = {"document"},
            .unsaved = [](Plugin& served) -> Unsaved {
                auto& domain = static_cast<AnimationDomain&>(served);
                auto documents = domain.documents.waiting();
                auto timelines = domain.timelines.waiting();
                return {.files = documents.files + timelines.files, .why = std::move(documents.why.empty() ? timelines.why : documents.why)};
            },
            .save = [](Plugin& served) {
                auto& domain = static_cast<AnimationDomain&>(served);
                domain.documents.flush();
                domain.timelines.flush();
            },
            .clock = [](Plugin& served, std::function<double()> now) { static_cast<AnimationDomain&>(served).documents.clock(std::move(now)); }};
}

namespace {

// The files of the project's own plugins, as one of its domains.
struct PluginFilesDomain final : Plugin {
    PluginFiles files;
    PluginFilesDomain(PluginHost& host, const std::filesystem::path& directory) : files(host, directory, {".view.xdef.ts", ".view.xdef.json"}) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&files}; }
};

// The domains whose pictures are drawn on the pictures' thread, made there over the project's files as they are.
struct Pictured final : editors::PictureSource {
    std::vector<std::unique_ptr<Plugin>> made;
    Pictured(const std::filesystem::path& directory, std::vector<Domain> domains) {
        for (const Domain& domain : domains)
            if (!domain.pictured.empty()) made.push_back(domain.make(directory));
    }
    meng::agent::Design* design(std::string_view subject) override {
        for (const auto& plugin : made)
            for (meng::agent::Subject* each : plugin->subjects())
                if (each->name() == subject) return each->design();
        return nullptr;
    }
};

}  // namespace

struct Project::Impl {
    std::filesystem::path directory;
    std::string name;
    // What each domain serves while it is active, by its name: a drawer asks it, or says it is not active.
    std::map<std::string, Plugin*, std::less<>> served;
    std::unique_ptr<PluginHost> plugins;
    std::unique_ptr<Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    std::vector<Domain> domains;
    std::optional<Keeping> store;
    // What was laid over the project, as its file has it, as it was a moment ago, and why it was not written.
    std::string personal, resting, personal_why;
    std::unique_ptr<ProjectHistory> history;
    std::unique_ptr<meng::agent::remote::Authority> authority;
    std::optional<editors::Following::Options> follows;
    std::unique_ptr<editors::Following> following;
    bool watches = true;             // Opening::watches
    std::unique_ptr<Notice> notice;  // the project's files, told of as they are saved, while a window shows it
    struct {
        std::uint64_t look = 0;  // meng.agent.documents' `Look`
        std::chrono::steady_clock::time_point at;
    } looked;                         // the last the frames looked at the files in, and when it began
    std::string link;   // how it follows, as the status bar last said it
    std::string trust;  // what its file has of the keys the authority decided about, and when it is looked at again
    double trust_at = 0;
    omui::Runtime* runtime = nullptr;
    std::shared_ptr<int> alive = std::make_shared<int>(0);  // what the runtime's timer checks
    bool record = true, record_pointer = false;
    std::function<void(std::string_view)> told;
    std::unique_ptr<meng::agent::Recorder> recorder;  // the session's work, while a window shows the project

    [[nodiscard]] std::filesystem::path personal_file() const { return directory / ".mstudio" / "workbench.json"; }
    // Written once two looks find it the same (a drag, a moment that plays, is one write when it ends), or now.
    void keep_personal(bool now) {
        std::string text = write_personal(workbench->personal());
        const bool rests = text == resting;
        resting = text;
        if (text == personal || !(rests || now)) return;
        std::error_code error;
        std::string why;
        if (text.empty()) std::filesystem::remove(mcpplibs::os::fs::extended(personal_file()), error);
        else std::filesystem::create_directories(mcpplibs::os::fs::extended(personal_file().parent_path()), error);
        if (error) why = error.message();
        else if (!text.empty())
            if (const auto written = mcpplibs::os::fs::write_atomic(personal_file(), text); !written) why = written.error().message();
        personal_why = why.empty() ? std::string() : std::format("workbench.json: {}", why);
        if (why.empty()) personal = std::move(text);
    }
    // The session's record (D-438): from the book of acts every session here shares, with every domain's sources as
    // they are (the project's, one composition). The notice of files tells it of another program's writes.
    void start_record() {
        if (!record) return;
        const auto when = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        const std::filesystem::path kept = directory / ".mstudio" / "work";
        std::string name = std::format("{:%Y-%m-%dT%H-%M-%SZ}", when);
        std::error_code ignored;
        for (int again = 2; std::filesystem::exists(mcpplibs::os::fs::extended(kept / (name + ".requests.jsonl")), ignored); ++again) name = std::format("{:%Y-%m-%dT%H-%M-%SZ}-{}", when, again);
        // (On one line: a record is lines.)
        std::string laid_out = write_layout(workbench->layout());
        std::erase(laid_out, '\n');
        auto started = meng::agent::Recorder::start(workbench->governance().acts, {.directory = kept,
                                                                                  .texts = [this] { return history->sources()->texts(); },
                                                                                  .name = std::move(name),
                                                                                  .began = std::format("{:%Y-%m-%dT%H:%M:%SZ}", when),
                                                                                  .window = std::move(laid_out),
                                                                                  .persons_pointer = record_pointer,
                                                                                  .watched = true,
                                                                                  .view = [this](const meng::agent::Act& act) {
                                                                                      // The person's arranging of areas while what was missed plays is of the view too.
                                                                                      return of_the_view(act) || (studio->catching_up() && act.operation.starts_with("workbench.") && act.actor.starts_with("person"));
                                                                                  },
                                                                                  .looking = looks_at_the_record});
        if (started) recorder = std::move(*started);
        else if (told) told(std::format("the session is not recorded: {}", started.error()));
    }
    // When the window showed what a design change changed goes on record with the step it came of: the last of its maker's
    // before it (D-487: a film may take either moment).
    void record_shown(omui::Runtime& runtime) {
        const auto places = runtime.take_shown_places();
        if (places.empty()) return;
        const std::vector<meng::agent::Act> acts = workbench->governance().acts->read(0, {}, std::numeric_limits<std::size_t>::max());
        const auto latest = acts | std::views::reverse;
        for (const auto& shown : places) {
            const auto step = std::ranges::find_if(latest, [&](const meng::agent::Act& act) {
                return act.fact != 0 && act.at <= shown.made && meng::agent::participant_of(act.actor) == shown.who;
            });
            if (step != latest.end()) recorder->shown(step->fact, shown.began, shown.ended, shown.place);
        }
    }
    void follow(omui::Runtime& runtime) {
        // (While what was missed plays, the areas are arranged for it and put back: none of that is the person's to keep,
        // and a window that falls over meanwhile is opened as it was.)
        if (!studio->catching_up()) keep_personal(false);
        if (recorder) record_shown(runtime);
        runtime.ambient_after(omui::seconds(0.25), [this, &runtime, still = std::weak_ptr<int>(alive)] {
            if (!still.expired()) follow(runtime);
        });
    }
    // Each frame while the project is shared or follows one: what came over the network is served, or taken in.
    void beat(omui::Runtime& on) {
        if (authority) {
            authority->serve(studio->subjects());
            (void)authority->poll();
            if (const double now = on.now().count(); now >= trust_at) keep_trust(), trust_at = now + 1;
        }
        if (following) {
            following->poll();
            tell_link();
        }
        on.ambient_after(omui::seconds(1.0 / 120.0), [this, &on, still = std::weak_ptr<int>(alive)] {
            if (!still.expired()) beat(on);
        });
    }
    // The keys it bound to codes, those revoked, the invitations withdrawn: kept with the project, so that they hold when it
    // is shared again.
    [[nodiscard]] std::filesystem::path trust_file() const { return directory / ".mstudio" / "trust.json"; }
    void keep_trust() {
        std::string now = authority->trust().json();
        if (now == trust) return;
        std::error_code error;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(trust_file().parent_path()), error);
        if (mcpplibs::os::fs::write_atomic(trust_file(), now + "\n")) trust = std::move(now);
    }
    // What `workbench.shared` answers.
    [[nodiscard]] std::string shared() const {
        using meng::agent::json_text;
        if (authority)
            return std::format(R"({{"role":"authority","at":{},"authority":{},"participants":{}}})", json_text(authority->local().to_string()), json_text(authority->public_key().hex()),
                               authority->connected());
        if (!following) return R"({"role":"none"})";
        const auto now = following->link();
        return std::format(R"({{"role":"participant","state":{},"as":{},"round_trip":{},"waiting":{}{}{}}})", json_text(name_of(now.state)), json_text(now.as),
                           now.round_trip ? std::format("{:.3f}", *now.round_trip) : std::string("null"), now.waiting,
                           now.offered.empty() ? std::string() : std::format(R"(,"offered":{})", json_text(now.offered)),
                           now.why.empty() ? std::string() : std::format(R"(,"why":{})", json_text(now.why)));
    }
    void tell_link() {
        const auto now = following->link();
        omui::Value args = omui::Value{}.set("as", now.as).set("why", now.why).set("branch", now.offered);
        std::string key(name_of(now.state));
        if (now.state == editors::Following::State::here && now.round_trip) key = "here_trip", args.set("trip", std::format("{:.0f}", *now.round_trip));
        if (now.state == editors::Following::State::here && !now.offered.empty()) key = "offered";
        if (std::string said = editors::words("window." + key, args); said != link) studio->followed.set(link = std::move(said));
    }
    // The window's clock (none: no window shows it), for each domain there is or for one just made.
    [[nodiscard]] std::function<double()> now() const {
        return runtime ? std::function<double()>([runtime = runtime] { return runtime->now().count(); }) : std::function<double()>();
    }
    void tell_time() const {
        for (const Domain& domain : domains)
            if (const auto active = served.find(domain.manifest.name); active != served.end() && domain.clock) domain.clock(*active->second, now());
    }
    // What the domains have under way in other processes, as one JSON list.
    [[nodiscard]] std::string jobs() const {
        std::string out;
        for (const Domain& domain : domains)
            if (const auto active = served.find(domain.manifest.name); active != served.end() && domain.jobs)
                for (const std::string& job : domain.jobs(*active->second)) out += (out.empty() ? "" : ",") + job;
        return std::format("[{}]", out);
    }
    [[nodiscard]] Unsaved unsaved() const {
        Unsaved out{.files = (personal_why.empty() ? 0u : 1u) + plugins->unsaved(), .why = personal_why};
        const auto add = [&out](Unsaved one) {
            out.files += one.files;
            if (out.why.empty()) out.why = std::move(one.why);
        };
        for (const Domain& domain : domains)
            if (const auto active = served.find(domain.manifest.name); active != served.end() && domain.unsaved) add(domain.unsaved(*active->second));
        if (store && store->unsaved) add(store->unsaved());
        return out;
    }
    void save() {
        keep_personal(true);
        plugins->save();
        for (const Domain& domain : domains)
            if (const auto active = served.find(domain.manifest.name); active != served.end() && domain.save) domain.save(*active->second);
        if (store && store->save) store->save();
    }

    // The plugins of this project whose files were written — by an agent through the subject `view` or `plugin`, by an
    // editor beside the window —: read again, their state kept. One that does not read stops, and why is told.
    void reload_written() {
        std::vector<std::string> written;
        for (const PluginEntry* each : plugins->plugins()) {
            if (each->builtin || each->directory.empty() || each->state == PluginState::found) continue;
            const std::filesystem::path within = each->directory.lexically_normal().lexically_relative(directory);
            if (!within.empty() && *within.begin() != ".." && plugins->changed(each->manifest.name)) written.push_back(each->manifest.name);
        }
        for (const std::string& name : written)
            if (const auto again = plugins->reload(name); !again && studio) studio->say(again.error());
    }

    // What a script plugin asks unasked is answered by a session over what the window holds now (the workbench and the
    // active plugins' subjects, asked at each request: a stopped plugin's are gone), as the program it is, under the
    // workbench's rules.
    [[nodiscard]] std::string answered(const Manifest& plugin, std::string_view request) const {
        std::vector<meng::agent::Subject*> held;
        if (workbench) held.push_back(workbench.get());
        if (plugins) std::ranges::copy(plugins->subjects(), std::back_inserter(held));
        meng::agent::SessionOptions books;
        if (workbench) {
            const Governance& rule = workbench->governance();
            books = {.access = rule.access, .facts = rule.facts, .changes = rule.changes, .annotations = rule.annotations, .claims = rule.claims, .clock = rule.clock,
                     .presence = rule.presence, .acts = rule.acts, .levels = rule.levels};
        }
        return answer_plugin(plugin, request, std::move(held), std::move(books));
    }
};

Project::Project(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Project::~Project() {
    impl_->recorder.reset();  // before what it reads the files of
    impl_->alive.reset();
    impl_->notice.reset();
    // The studio names the workbench, and it the plugins; what shares or follows them names all three.
    impl_->following.reset();
    impl_->authority.reset();
    impl_->studio.reset();
    impl_->workbench.reset();
}

std::filesystem::path Project::record() const { return impl_->recorder ? impl_->recorder->file() : std::filesystem::path(); }
const std::filesystem::path& Project::directory() const noexcept { return impl_->directory; }
const std::string& Project::name() const noexcept { return impl_->name; }
PluginHost& Project::plugins() noexcept { return *impl_->plugins; }
Workbench& Project::workbench() noexcept { return *impl_->workbench; }
editors::Studio& Project::studio() noexcept { return *impl_->studio; }

std::expected<std::unique_ptr<Project>, std::string> Project::open(Opening opening) {
    std::error_code error;
    if (!std::filesystem::is_directory(mcpplibs::os::fs::extended(opening.directory), error))
        return std::unexpected(std::format("`{}` is no directory: name a project's (`--dir`)", mcpplibs::os::fs::utf8(opening.directory)));
    // As one path, wherever the program was started (`mstudio open` inside a project gives `.`).
    const std::filesystem::path dir = meng::agent::documents::directory_of(std::filesystem::absolute(opening.directory));
    const auto told = [&opening](std::string_view what) {
        if (opening.told) opening.told(what);
    };
    // A passing cut a window left behind (closed, or fallen over) goes with the next opening.
    for (const std::filesystem::path& where : {dir, dir / "data"}) std::filesystem::remove(mcpplibs::os::fs::extended(where / std::format("{}.timeline.xdef.json", passing_cut)), error);
    std::unique_ptr<Project> out(new Project(std::make_unique<Impl>()));
    Impl& impl = *out->impl_;
    impl.directory = dir;
    impl.name = opening.name.empty() ? called(dir) : opening.name;
    impl.record = opening.record;
    impl.record_pointer = opening.record_pointer;
    impl.watches = opening.watches;
    impl.told = opening.told;
    impl.plugins = std::make_unique<PluginHost>(HostOptions{.workbench_major = workbench_major,
                                                                  .request = [&impl](const Manifest& plugin, std::string_view request) { return impl.answered(plugin, request); },
                                                                  .limits = {},
                                                                  .service_limits = {},
                                                                  .project = dir,
                                                                  .agreements = opening.agreements,
                                                                  .shipped = opening.carried,
                                                                  .told = {},
                                                                  .author_cap = {}});
    PluginHost& plugins = *impl.plugins;
    plugins.on_change([&impl](std::string_view what, const PluginEntry& plugin) {
        if (what == "deactivated" || what == "disabled") impl.served.erase(plugin.manifest.name);
    });
    // The domains, enabled as they come (nothing in particular activates one: at once).
    for (const Domain& domain : opening.domains) {
        const std::string name = domain.manifest.name;
        plugins.add_builtin(domain.manifest, [&impl, dir, make = domain.make, clock = domain.clock, name](const Manifest&) {
            auto made = make(dir);
            impl.served[name] = made.get();
            if (clock && impl.runtime) clock(*made, impl.now());
            return made;
        });
        if (auto enabled = plugins.enable(name); !enabled) return std::unexpected(enabled.error());
    }
    impl.follows = std::move(opening.follows);
    const bool theirs = impl.follows.has_value();
    // The files of the plugins inside the project are its sources too (the views are their domain's already).
    plugins.add_builtin(domain_manifest("mstudio.plugin.files"), [&impl, dir, theirs](const Manifest&) {
        auto made = std::make_unique<PluginFilesDomain>(*impl.plugins, dir);
        if (theirs) made->files.by({}, true);  // what comes is the authority's
        impl.served["mstudio.plugin.files"] = made.get();
        return made;
    });
    if (auto enabled = plugins.enable("mstudio.plugin.files"); !enabled) return std::unexpected(enabled.error());
    // Every domain's sources under one history — the authority's, where this project follows another's.
    impl.history = std::make_unique<ProjectHistory>([&impl] { return impl.plugins ? impl.plugins->subjects() : std::vector<meng::agent::Subject*>{}; }, dir / ".mstudio" / "history");
    impl.history->on_ask([&impl, theirs](const meng::agent::Request& request) {
        if (const auto files = impl.served.find("mstudio.plugin.files"); files != impl.served.end()) static_cast<PluginFilesDomain&>(*files->second).files.by(request.actor, request.joined || theirs);
    });
    if (!impl.follows) {
        Manifest manifest = domain_manifest("mstudio.history");
        manifest.role = Role::service;
        manifest.design.clear();
        plugins.add_builtin(manifest, [&impl](const Manifest&) { return std::make_unique<HistoryService>(impl.history.get()); });
        if (auto enabled = plugins.enable("mstudio.history"); !enabled) return std::unexpected(enabled.error());
    }
    // Script plugins: a directory's, each enabled (what activates it, activates it); those installed in the project
    // (`mstudio install`, held to the suite as they were installed), the ones its record says are enabled.
    const auto discover = [&](const std::filesystem::path& directory) {
        for (const mlibs::json::Problem& problem : plugins.discover(directory)) told(problem.message);
    };
    const auto enable = [&](const std::string& name) {
        if (auto enabled = plugins.enable(name); !enabled) told(enabled.error());
    };
    for (const std::filesystem::path& directory : opening.plugins) {
        discover(directory);
        std::vector<std::string> found;
        for (const PluginEntry* entry : plugins.plugins())
            if (!entry->builtin) found.push_back(entry->manifest.name);
        // Given by who opens it: that is their agreement to run them.
        for (const std::string& name : found) {
            if (auto kept = plugins.agree(name); !kept) told(kept.error());
            enable(name);
        }
    }
    // What the project lists as installed is its own say: enabled where this user agreed to it (D-455).
    std::string unagreed;
    if (const auto installed = dir / ".mstudio" / "plugins"; std::filesystem::is_directory(mcpplibs::os::fs::extended(installed), error)) {
        discover(installed);
        for (const std::string& name : opening.installed) {
            if (!plugins.find(name) || plugins.agreed(name)) enable(name);
            else unagreed += std::format("{}`{}`", unagreed.empty() ? "" : ", ", name);
        }
    }
    if (!unagreed.empty())
        told(std::format("this project lists {} as installed and you have not agreed to run it: found, not enabled. Enabling it in the window (Plugins) is the agreement, or "
                         "{{\"op\":\"workbench.plugin.enable\",\"name\":…,\"answer\":\"yes\"}} asked as a person",
                         unagreed));
    // The plugins the project is made of are there to be designed and enabled: found, and run only once a person enables them.
    if (const auto own = dir / "plugins"; std::filesystem::is_directory(mcpplibs::os::fs::extended(own), error) &&
                                          std::ranges::none_of(opening.plugins, [&](const auto& given) { return std::filesystem::equivalent(mcpplibs::os::fs::extended(given), mcpplibs::os::fs::extended(own), error); }))
        discover(own);
    if (!opening.carried.empty())
        for (const auto& folder : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(opening.carried), error)) {
            if (!folder.is_directory()) continue;
            const bool there = std::ranges::any_of(std::filesystem::directory_iterator(folder.path()), [&](const auto& file) {
                const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
                const auto end = name.find(".plugin.xdef.");
                return end != std::string::npos && plugins.find(name.substr(0, end)) != nullptr;
            });
            if (there) continue;
            if (auto found = plugins.discover_plugin(opening.carried / folder.path().filename())) enable(*found);
            else
                for (const mlibs::json::Problem& problem : found.error()) told(problem.message);
        }
    // The domains the project declares (its mcpp.toml's `[package.metadata.openmui] domains`): each activates the
    // plugins that serve it.
    if (std::filesystem::exists(mcpplibs::os::fs::extended(dir / "mcpp.toml"), error))
        if (auto activated = plugins.open_project(dir); !activated) told(activated.error());
    std::vector<meng::agent::Subject*> domains = plugins.subjects();
    // The document asked for, in the subject it names (`timeline:film`), else in the first that has it.
    std::string document = opening.document, subject;
    if (const auto colon = document.find(':'); colon != std::string::npos && std::ranges::contains(domains, std::string_view(document).substr(0, colon), &meng::agent::Subject::name))
        subject = document.substr(0, colon), document.erase(0, colon + 1);
    // What the project starts from (its manifest's entries), where one of its domains shows it: that domain's subject
    // comes first, in the outline and where none is named.
    const auto seen = [](meng::agent::Subject* each) {
        meng::agent::Design* const design = each->design();
        return design && design->facets().structure && design->facets().preview ? design : nullptr;
    };
    std::string starting, starting_in;
    for (const std::string& entry : starts_from(dir))
        for (meng::agent::Subject* each : domains)
            if (meng::agent::Design* const design = starting.empty() ? seen(each) : nullptr; design && design->properties(entry)) starting = entry, starting_in = each->name();
    // The layout: the project's, or one made for its first document (or the one named).
    Layout layout;
    if (const auto kept = dir / "studio.workbench.xdef.json"; std::filesystem::exists(mcpplibs::os::fs::extended(kept), error)) {
        auto loaded = load_layout(kept);
        if (!loaded) return std::unexpected(to_text(loaded.error()));
        layout = std::move(*loaded);
    } else {
        std::string shown = document;
        // What the project starts from, where one of its domains shows it; else the first document there is.
        if (shown.empty() && !starting.empty()) shown = starting, subject = starting_in;
        for (meng::agent::Subject* each : domains)
            if (meng::agent::Design* const design = shown.empty() ? seen(each) : nullptr)
                if (const auto first = design->children(""); first && !first->empty()) shown = first->front().address;
        // Its timeline too, where what is shown has a time.
        const auto timed = [&](meng::agent::Subject* each) {
            meng::agent::Design* const design = subject.empty() || each->name() == subject ? each->design() : nullptr;
            return design && design->facets().time && design->properties(shown).has_value();
        };
        // One document asked for (or panes): that beside its outline and its properties. The project itself: all of it on the canvas.
        if (document.empty() && !opening.panes) layout = editors::canvas_layout(impl.name);
        else layout = editors::first_layout({.document = shown, .subject = subject, .title = impl.name, .timeline = !shown.empty() && std::ranges::any_of(domains, timed), .properties = true});
    }
    // What was laid over it the last time; a document asked for is what the preview shows of it.
    Personal personal;
    if (const auto text = mcpplibs::os::fs::read(impl.personal_file())) {
        if (auto read = read_personal(std::string(*text), ".mstudio/workbench.json")) personal = std::move(*read);
        else told(std::format("the layout and settings kept here are left out, they do not read: {}", read.error()));
    }
    if (!document.empty()) {
        Layout arranged = overlay(layout, personal);
        for (const Area* area : areas_of(arranged))
            if (area->editor == "preview") {
                Area& preview = *find_area(arranged, area->id);
                if (preview.of != document || preview.subject != subject) preview.of = document, preview.subject = subject, preview.state.clear();
                break;
            }
        auto settings = std::move(personal.settings);
        personal = personal_of(layout, arranged);
        personal.settings = std::move(settings);
    }
    impl.workbench = std::make_unique<Workbench>(std::move(layout), plugins);
    editors::add_editors(*impl.workbench);
    impl.workbench->personalize(personal);
    impl.personal = impl.resting = write_personal(impl.workbench->personal());
    impl.store = std::move(opening.store);
    impl.workbench->keep({.where = impl.store ? impl.store->where : std::string("disk"), .unsaved = [&impl] { return impl.unsaved(); }, .save = [&impl] { impl.save(); }});
    impl.workbench->sharing([&impl] { return impl.shared(); });
    impl.workbench->status_tells("branch", [&impl] { return meng::agent::json_text(impl.history->branch()); });
    impl.workbench->status_tells("jobs", [&impl] { return impl.jobs(); });
    const openas::Actor person = impl.follows ? impl.follows->invitation.grant.actor : opening.person.value_or(openas::Actor{openas::Kind::person, "you", {}});
    impl.studio = std::make_unique<editors::Studio>(*impl.workbench, std::move(domains), person);
    impl.studio->leads(starting_in);
    if (!unagreed.empty()) impl.studio->say(std::format("Not enabled, you have not agreed to run it: {} (enable it in Plugins)", unagreed));
    for (const Domain& domain : opening.domains) {
        if (!domain.draws) continue;
        // Asked of what serves the domain then: a plugin stopped and started again is another.
        impl.studio->draws(domain.draws->subject, [&impl, name = domain.manifest.name, of = domain.draws->of](std::string_view what, double time) -> std::expected<editors::Drawing, std::string> {
            const auto served = impl.served.find(name);
            if (served == impl.served.end()) return std::unexpected(std::format("`{}` is not active (workbench.plugin.enable {})", name, name));
            return of(*served->second)(what, time);
        }, [&impl, name = domain.manifest.name, leaves = domain.draws->device_leaves] {
            if (const auto served = impl.served.find(name); leaves && served != impl.served.end()) leaves(*served->second);
        });
    }
    if (opening.pictures) {
        std::vector<std::string> pictured;
        for (const Domain& domain : opening.domains) std::ranges::copy(domain.pictured, std::back_inserter(pictured));
        impl.studio->draws_apart(std::move(pictured), [dir, make = std::move(opening.pictures)] { return std::make_unique<Pictured>(dir, make()); }, dir / ".mstudio" / "pictures");
    }
    impl.domains = std::move(opening.domains);
    return out;
}

void Project::attach(omui::Runtime& runtime) {
    runtime.kernel_books().facts = meng::agent::Facts::kept_in(impl_->directory / ".mstudio" / "facts.jsonl");
    editors::attach(*impl_->studio, runtime, impl_->directory);
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(impl_->directory / "roles"), ignored))
        if (mcpplibs::os::fs::utf8(entry.path().filename()).ends_with(".role.xdef.json"))
            if (const auto text = mcpplibs::os::fs::read(entry.path())) (void)impl_->studio->ask(std::format(R"({{"op":"workbench.role.define","role":{}}})", std::string(*text)));
    impl_->follow(runtime);
    impl_->runtime = &runtime;
    // A frame asks the same of the same files for every picture and every list: it looks at them once; told of what
    // changes there (`watches`), once a second whatever it is told.
    impl_->looked = {};
    runtime.around_frames([look = std::make_shared<std::optional<meng::agent::documents::Look>>(), impl = impl_.get()](bool begins) {
        const auto here = std::chrono::steady_clock::now();
        if (begins) {
            const bool stands = impl->notice && here - impl->looked.at < std::chrono::seconds(1);
            if (!stands) impl->looked.at = here;
            look->emplace(stands ? impl->looked.look : 0);
        } else {
            impl->looked.look = meng::agent::documents::Look::here();
            look->reset();
        }
    });
    impl_->tell_time();
    // A file another program saves is on the window at its next frame.
    if (impl_->watches) impl_->notice = std::make_unique<Notice>(impl_->directory, [impl = impl_.get(), &runtime, still = std::weak_ptr<int>(impl_->alive), owed = std::make_shared<std::atomic<bool>>(false)] {
        if (owed->exchange(true)) return;  // what is owed reads this too
        runtime.queue().post([impl, still, owed, &runtime] {
            *owed = false;
            if (still.expired()) return;
            if (impl->recorder) impl->recorder->look(runtime.now().count());  // what another program wrote is a step of the record
            impl->looked = {};  // looked at again
            meng::agent::documents::Look::again();
            impl->reload_written();
            impl->studio->refresh();
        });
    });
    impl_->start_record();
    if (impl_->follows) {
        editors::Following::Options options = std::move(*std::exchange(impl_->follows, std::nullopt));
        if (options.kept.empty()) options.kept = impl_->directory / ".mstudio" / "following.json";
        impl_->following = std::make_unique<editors::Following>(*impl_->studio, *impl_->history, std::move(options));
        impl_->beat(runtime);
    }
}

std::expected<meng::agent::remote::Authority*, std::string> Project::share(meng::agent::remote::AuthorityOptions options) {
    if (!impl_->runtime) return std::unexpected(std::string("a project is shared from its window: attach it first"));
    if (impl_->following) return std::unexpected(std::string("this project follows another's: its authority shares it"));
    if (impl_->authority) return std::unexpected(std::format("it is shared already, at {}", impl_->authority->local().to_string()));
    if (const auto listed = impl_->studio->ask(R"({"op":"project.history","limit":1})"); listed.data.contains(R"("log":[])"))
        (void)impl_->studio->ask(R"({"op":"project.history.commit","message":"as it was shared"})");
    if (const auto text = mcpplibs::os::fs::read(impl_->trust_file())) {
        auto kept = meng::agent::remote::read_trust(*text);
        if (!kept) return std::unexpected(std::format("what was decided about its participants does not read ({}): {}", mcpplibs::os::fs::utf8(impl_->trust_file()), kept.error()));
        options.trust = std::move(*kept);
        impl_->trust = options.trust.json();
    }
    auto started = editors::authority_for(*impl_->studio, std::move(options));
    if (!started) return std::unexpected(started.error());
    impl_->authority = std::move(*started);
    impl_->beat(*impl_->runtime);
    return impl_->authority.get();
}
editors::Following* Project::following() noexcept { return impl_->following.get(); }
ProjectHistory& Project::history() noexcept { return *impl_->history; }
void Project::save() { impl_->save(); }

void Project::detach(omui::Runtime& runtime) {
    if (impl_->recorder) impl_->recorder->look(runtime.now().count());
    impl_->recorder.reset();  // the session's record closed
    impl_->studio->stop_catching_up();  // the areas as they were, before they are kept
    impl_->alive = std::make_shared<int>(0);
    impl_->notice.reset();
    impl_->following.reset();
    if (impl_->authority) {
        impl_->keep_trust();
        impl_->studio->remove_subject(&impl_->authority->subject());
        impl_->authority.reset();
    }
    runtime.around_frames({});
    impl_->runtime = nullptr;
    impl_->tell_time();
    impl_->save();
    editors::detach(*impl_->studio, runtime);
}

}  // namespace mstudio
