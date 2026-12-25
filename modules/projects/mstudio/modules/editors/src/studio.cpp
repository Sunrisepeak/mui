// mstudio.editors: the window's model, the person's session (editors.cppm).
module mstudio.editors;

import std;
import mlibs.geom;
import mlibs.hash;
import mlibs.trace;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mrender.raster;
import openas;
import omui.viewdoc;
import omui.lang.ts;
import mlibs.ts;
import omui.ui.base;
import omui.ui.viewport;
import omui.ui.graph;
import omui.ui.manipulate;
import omui.ui.curve;
import omui.ui.timeline;
import omui.ui.palette;
import mcpplibs.os;
import mlibs.quote;

namespace mstudio::editors {

// Of a view's quick pictures: how large the first is, how small they get, and how long one may take (a film's frame).
constexpr double first_share = 0.25, least_share = 0.125, moving_within = 1.0 / 24;

// The window's interface as places alone: agents work with it at the window's endpoint (`ui.*`), where the same addresses
// are its nodes'.
struct InterfacePlaces final : meng::agent::Subject {
    [[nodiscard]] std::string_view name() const noexcept override { return "ui"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "openmui.tree@0.1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return {}; }
    void operate(std::string_view operation, const meng::agent::Request&, meng::agent::Answer& answer) override {
        answer.fail("not-found", std::format("`{}` is asked at the window's endpoint", operation), openas::exit_code::failed);
    }
};

struct Studio::Impl {
    InterfacePlaces interface;
    Workbench* workbench = nullptr;
    std::string commands = [] {
        static int count = 0;
        return std::format("workbench.{}", ++count);  // one a studio: two in one program have each its own
    }();
    omui::Watch commanded;  // makes them again
    omui::Watch played;     // moves the plugins' views with what plays
    // Where each domain comes from, in order: a subject given (whose owner keeps it), or an active plugin's, kept by
    // the plugin's name — a built-in plugin's subjects are made again when it activates and gone once it stops.
    struct Origin {
        meng::agent::Subject* given = nullptr;
        std::string plugin;
    };
    std::vector<Origin> origins;
    std::vector<meng::agent::Subject*> domains;  // the origins' subjects now (rebuild)
    std::vector<meng::agent::Subject*> beside;   // held beside them (add_subject): a shared workbench's authority
    openas::Actor person;
    std::unique_ptr<meng::agent::SubjectSession> session;
    std::map<std::string, std::unique_ptr<meng::agent::SubjectSession>, std::less<>> theirs;  // the others' (`ask_as`), by actor
    bool stale = false;  // the domains changed since the session was made: made again before its next request
    int asking = 0;      // the person's requests under way
    // Sessions made again while a request of theirs was under way (a plugin it activated, asked of inside it): kept
    // until the outermost request returns.
    std::vector<std::unique_ptr<meng::agent::SubjectSession>> retired;
    // The pictures read, by what they show and their scale: each with the domain's state and the moment it was drawn at.
    struct Drawn {
        std::uint64_t state = 0;
        double time = 0, scale = 0;
        std::shared_ptr<const mrender::raster::Surface> surface;
        bool sharp = false;  // the whole one is owed
        std::uint64_t read = 0;
    };
    std::map<std::string, Drawn, std::less<>> pictures;
    std::uint64_t reading = 0;
    // As many as a window shows at once, by their bytes: the one read the longest ago goes first.
    void keep_picture(const std::string& key, Drawn drawn) {
        const auto bytes = [](const Drawn& one) { return static_cast<std::size_t>(one.surface->width()) * static_cast<std::size_t>(one.surface->height()) * 4; };
        drawn.read = ++reading;
        pictures.insert_or_assign(key, std::move(drawn));
        std::size_t held = 0;
        for (const auto& [name, one] : pictures) held += bytes(one);
        while (held > (std::size_t{256} << 20) && pictures.size() > 1) {
            const auto oldest = std::ranges::min_element(pictures, {}, [](const auto& one) { return one.second.read; });
            held -= bytes(oldest->second);
            pictures.erase(oldest);
        }
    }
    // A picture answered `sharp` (drawn while the design was being changed) is asked again once it has stood a moment:
    // the timer waiting; what tells the views to read again is the studio's `settled`.
    std::uint64_t settling = 0;
    void settle(omui::Signal<std::uint64_t>& settled) {
        if (!services) return;
        if (settling) services->cancel(settling);
        settling = services->after(omui::seconds(0.35), [this, settled, still = std::weak_ptr<int>(alive)]() mutable {
            if (still.expired()) return;
            settling = 0;
            std::erase_if(pictures, [](const auto& one) { return one.second.sharp; });
            settled.set(settled.peek() + 1);
        });
    }
    // A picture still owed (`pending`) is not kept: the views ask again at the next frame, one timer for all of them,
    // and a run does not wait for it (what never draws leaves the window at rest).
    std::uint64_t again_timer = 0;
    void again(omui::Signal<std::uint64_t>& settled) {
        if (!services || again_timer) return;
        again_timer = services->ambient_after(omui::seconds(1.0 / 60), [this, settled, still = std::weak_ptr<int>(alive)]() mutable {
            if (still.expired()) return;
            again_timer = 0;
            settled.set(settled.peek() + 1);
        });
    }
    // What the views show of the subjects drawn apart: the last picture drawn for each, the one it asked, how large its quick
    // ones are (a share of the scale asked), and how long a whole one takes, by its scale (none: not known).
    struct Viewed {
        std::string subject, of;
        std::optional<DrawnPicture> last;
        std::optional<PictureAsk> asked;
        double share = first_share;
        std::optional<std::pair<double, double>> whole;  // its scale, its seconds
        std::uint64_t state = 0;  // what it is to show, and since when, on the window's clock
        double time = 0, scale = 0, since = 0;
        std::uint64_t standing = 0;  // the timer that waits until it has stood
    };
    std::map<std::string, Viewed, std::less<>> viewed;
    std::vector<std::string> drawn_apart;
    std::unique_ptr<PictureThread> apart;
    std::optional<KeptPictures> kept_pictures;
    // What was drawn since, each to the view that asked it: whether there were pictures, and boxes.
    std::pair<bool, bool> take_pictures();
    [[nodiscard]] bool drawn_elsewhere(const meng::agent::Subject* subject) const;
    // A view, asked for this moment of this document now; whether it has asked for it long enough (else `settled` tells);
    // what it wants next asked of the thread, once.
    [[nodiscard]] Viewed& viewed_by(std::string_view view, const meng::agent::Subject& subject, std::string_view of, double time, double scale);
    [[nodiscard]] bool stood(Viewed& held, std::string_view view, omui::Signal<std::uint64_t>& settled);
    void ask_apart(Viewed& held, PictureAsk next);
    // Each area's image in the window's store, and the picture it holds now.
    struct Shown {
        mrender::ImageStore* store = nullptr;
        mrender::ImageRef image;
        const mrender::raster::Surface* from = nullptr;
    };
    std::map<std::string, Shown, std::less<>> images;
    // The states the history compares with, by subject.
    std::map<std::string, meng::agent::DesignState, std::less<>> marked;
    // The domains that draw their moments in vectors, by subject.
    std::map<std::string, Drawer, std::less<>> drawers;
    std::vector<std::function<void()>> device_leaves;
    ActsLayers acts;  // how others' work is shown (shows_in)
    // The window whose look is the person's setting, and the one it has.
    omui::Runtime* runtime = nullptr;
    // Its time, for who may outlive it (clock): the last it had, once none shows this.
    struct WindowTime {
        const omui::Runtime* runtime = nullptr;
        double last = 0;
        [[nodiscard]] double now() const { return runtime ? runtime->now().count() : last; }
    };
    std::shared_ptr<WindowTime> time = std::make_shared<WindowTime>();
    std::string appearance;
    void dress();
    Alongside along;
    // The window's runtime (attach), and each plugin view shown: by area, the plugin, its file, the code it was read
    // at and the view running it. The plugins' operations registered as the runtime's verbs, by name.
    omui::Services* services = nullptr;
    // What the services serve to the window's agents: the workbench, the domains, and the active plugins' subjects as
    // they activate (each left out again once its plugin stops).
    std::vector<meng::agent::Subject*> served;
    void serve_subjects(const std::vector<meng::agent::Subject*>& own);
    struct PluginShown {
        Area area;  // of the layout, or lying on the canvas
        std::string plugin, file;
        std::uint64_t code = 0;
        std::optional<omui::viewdoc::View> view;
        std::string error;
        // What the view is given: the area's `of` and moment (its provided signals), and the rows of each model it
        // declares, read from the plugin's operation of that name — read again when they would differ.
        omui::Signal<omui::Value> of = omui::signal<omui::Value>(omui::Value(std::string()));
        omui::Signal<omui::Value> moment = omui::signal<omui::Value>(omui::Value(0.0));
        // To a view that declares it, what the person has selected: its buttons hand it on, and its reads are asked of
        // it — a plugin never reads a person's selection for itself (D-148).
        omui::Signal<omui::Value> selection = omui::signal<omui::Value>(omui::Value(omui::Value::List{}));
        // Whether it is worked on: false for one that lies on the canvas, seen there and entered to be changed.
        omui::Signal<omui::Value> entered = omui::signal<omui::Value>(omui::Value(true));
        std::string read;  // what the rows were read for: the plugin's code, the domains' states, of, moment, selection
        // Why rows are not shown, said in the area with what to do; empty: every row is.
        omui::Signal<std::string> refused = omui::signal(std::string());
    };
    // Reads a plugin view's models again when what they were read for changed (or always, `again`).
    void fill(PluginShown& shown, Studio& studio, bool again);
    std::map<std::string, PluginShown, std::less<>> plugin_views;
    // The forms nodes have themselves, as a viewport shows them, by node: the last of each.
    struct Form {
        std::string name;
        std::uint64_t state = 0;
        std::shared_ptr<const mlibs::geom::Shape> shape;
    };
    std::map<std::string, Form, std::less<>> forms;
    std::shared_ptr<const mlibs::geom::Shape> form_of(std::string_view name);
    std::uint64_t bar_code = 0;  // the code the bar's plugin had when its document was read (Studio::take_bar)
    // What areas' views keep (`Studio::kept`), by "<area>/<editor>".
    std::map<std::string, std::shared_ptr<void>, std::less<>> kept;
    // Lets go of what is kept for areas the layout no longer has, in a window or as a card on the canvas.
    void forget_closed() {
        const Layout& layout = workbench->layout();
        std::set<std::string_view> open;
        for (const Area* each : areas_of(layout)) open.insert(each->id);
        for (const Card& each : layout.canvas.cards) open.insert(each.id);
        std::erase_if(kept, [&](const auto& one) { return !open.contains(std::string_view(one.first).substr(0, one.first.rfind('/'))); });
    }
    std::uint64_t domains_state = 0;  // the domains' states as the last refresh read them
    std::map<const meng::agent::Subject*, std::uint64_t> states;  // each one's
    std::map<std::string, omui::Signal<std::uint64_t>, std::less<>> followed;  // each that an area follows, by name (Studio::reads)
    // The subject a document named without one is in, found once until something changes.
    struct Holder {
        std::uint64_t state = 0;
        std::string subject;
    };
    std::map<std::string, Holder, std::less<>> holders;
    // The subjects a change was made in since the last refresh: at the next frame theirs alone are read again.
    std::set<std::string, std::less<>> changed;
    bool owed = false;
    std::optional<double> unsaved_since;  // since when something is not saved, on the window's clock
    std::uint64_t saying = 0;             // the last thing said (Studio::say)
    // Whether what a subject says it changed is all its change moved: a domain built in. The project's history moves every
    // domain, and a script asks the others in its own name.
    [[nodiscard]] bool moves_itself_alone(std::string_view name) const {
        for (const Origin& origin : origins)
            for (meng::agent::Subject* each : origin.given ? std::vector{origin.given} : workbench->plugins().subjects(origin.plugin)) {
                if (each->name() != name) continue;
                const PluginEntry* entry = origin.given ? nullptr : workbench->plugins().find(origin.plugin);
                const meng::agent::Design* design = each->design();
                return (!entry || entry->builtin) && design && design->facets().structure;
            }
        return false;
    }
    void read_states(const std::set<std::string, std::less<>>* only);
    std::set<std::string, std::less<>> verbs;
    std::shared_ptr<int> alive = std::make_shared<int>(0);  // what the host's listener checks: this studio is still here
    // Readings asked by views (look): the last answer to each, and whether the view is made again because one came.
    struct Looked {
        Reply reply;
        bool asking = false, fresh = false;
    };
    std::map<std::string, std::shared_ptr<Looked>, std::less<>> looks;
    std::shared_ptr<void> told_of_changes;  // while it is held: anyone's, as they are made (follow_changes)
    std::shared_ptr<void> hears;      // what is done is kept as acts, shown or not: where a value came from is read of them
    std::optional<Governance> governance;                  // what the person's session shares (share), kept to make it again
    // Who is not marked here: the person at the window, as its books name them; none where the window names none (a
    // spectator's: everyone is marked). With no window, the person the session is.
    [[nodiscard]] std::string self() const {
        return services ? std::string(services->window_person()) : meng::agent::participant_of(openas::format(person));
    }
    // The domains from their origins, as the plugins are now; the session made again before its next request when
    // they differ.
    void rebuild() {
        std::vector<meng::agent::Subject*> now;
        for (const Origin& origin : origins) {
            const std::vector<meng::agent::Subject*> each = origin.given ? std::vector<meng::agent::Subject*>{origin.given} : workbench->plugins().subjects(origin.plugin);
            for (meng::agent::Subject* subject : each)
                if (!std::ranges::contains(now, subject)) now.push_back(subject);
        }
        std::ranges::stable_partition(now, [&](const meng::agent::Subject* subject) { return subject->name() == leading; });
        if (now == domains) return;
        domains = std::move(now);
        stale = true;
    }
    // A session over the workbench and the domains, sharing the governance's books (or its own).
    [[nodiscard]] meng::agent::SessionOptions options_for(const openas::Actor& actor) const {
        const Governance rule = governance.value_or(Governance{});
        // What agents may do bounds agents: the person at the window keeps their own hands, whatever they allow others.
        const bool at_the_window = actor.kind == openas::Kind::person && openas::format(actor) == openas::format(person);
        return {.access = at_the_window && !rule.binds_person ? nullptr : rule.access,
                .actor = actor,
                .facts = rule.facts,
                .changes = rule.changes,
                .annotations = rule.annotations,
                .claims = rule.claims,
                .clock = rule.clock,
                .presence = workbench->governance().presence,
                .acts = workbench->governance().acts,
                .approvals = rule.approvals,
                .levels = rule.levels};
    }
    [[nodiscard]] std::vector<meng::agent::Subject*> session_subjects() const {
        std::vector<meng::agent::Subject*> subjects{workbench};
        std::ranges::copy(domains, std::back_inserter(subjects));
        std::ranges::copy(beside, std::back_inserter(subjects));
        return subjects;
    }
    // The person's; the others' are made again with it, when first asked of. The window's own interface is among its
    // subjects, so that a mark of a review can stand at a node of it.
    void make_session() {
        for (auto& [actor, held] : theirs) retired.push_back(std::move(held));
        theirs.clear();
        std::vector<meng::agent::Subject*> subjects = session_subjects();
        if (std::ranges::none_of(subjects, [](const meng::agent::Subject* each) { return each->name() == "ui"; })) subjects.push_back(&interface);
        session = std::make_unique<meng::agent::SubjectSession>(std::move(subjects), options_for(person));
        stale = false;
    }
    // Another participant's: its own level and role, and no name but its own.
    meng::agent::SubjectSession& of(const openas::Actor& actor) {
        (void)current();  // made again, the domains changed
        std::unique_ptr<meng::agent::SubjectSession>& held = theirs[openas::format(actor)];
        if (!held) {
            meng::agent::SessionOptions options = options_for(actor);
            options.proven = true;
            if (governance && governance->roles) options.role = governance->roles->of(actor);
            held = std::make_unique<meng::agent::SubjectSession>(session_subjects(), std::move(options));
        }
        return *held;
    }
    meng::agent::SubjectSession& current() {
        if (stale) {
            if (asking > 0 && session) retired.push_back(std::move(session));
            make_session();
        }
        return *session;
    }

    // The designed subject of a name; of none, the window's: the one its person is at, else the first with a structure to
    // edit (the project's history has a design, its sources, and none).
    std::string designing;
    std::string leading;  // `leads`
    [[nodiscard]] meng::agent::Subject* designed(std::string_view name = {}) const {
        const std::string_view wanted = name.empty() ? std::string_view(designing) : name;
        meng::agent::Subject *first = nullptr, *structured = nullptr;
        for (meng::agent::Subject* subject : domains)
            if (meng::agent::Design* design = subject->design()) {
                if (subject->name() == wanted) return subject;
                if (!first) first = subject;
                if (!structured && design->facets().structure) structured = subject;
            }
        return !name.empty() ? nullptr : structured ? structured : first;
    }
    [[nodiscard]] std::vector<meng::agent::Subject*> designs() const {
        std::vector<meng::agent::Subject*> out;
        for (meng::agent::Subject* subject : domains)
            if (meng::agent::Design* design = subject->design(); design && design->facets().structure) out.push_back(subject);
        return out;
    }
    // The first that has a node, or one it is inside of; none has: the first there is.
    const std::string& holder(std::string_view of) {
        auto found = holders.find(of);
        if (found == holders.end()) found = holders.emplace(std::string(of), Holder{}).first;
        Holder& kept = found->second;
        if (!kept.subject.empty() && kept.state == domains_state) return kept.subject;
        kept.state = domains_state;
        const auto all = designs();
        for (meng::agent::Subject* subject : all) {
            const auto top = subject->design()->children("");
            if (top && std::ranges::any_of(*top, [&](const meng::agent::DesignNode& node) { return holds(node.address, of); })) return kept.subject = std::string(subject->name());
        }
        return kept.subject = all.empty() ? std::string() : std::string(all.front()->name());
    }
    // Whether an operation changes something (its catalog's effect is not a reading); a design's own requests read.
    [[nodiscard]] bool changes(std::string_view operation) const {
        std::vector<meng::agent::Subject*> subjects{workbench};
        std::ranges::copy(domains, std::back_inserter(subjects));
        std::ranges::copy(beside, std::back_inserter(subjects));
        for (meng::agent::Subject* subject : subjects)
            for (const auto& entry : subject->operations())
                if (entry.operation.name == operation) return entry.operation.effect != openas::Effect::read;
        return false;
    }
};

Studio::Studio(Workbench& workbench, std::vector<meng::agent::Subject*> domains, openas::Actor person) : impl_(std::make_unique<Impl>()) {
    load_words();  // before anything follows the languages: giving them the catalogs is a change of theirs
    take_words(workbench.plugins());
    impl_->workbench = &workbench;
    impl_->person = std::move(person);
    // A domain an active plugin serves is kept by the plugin's name; any other as given.
    for (meng::agent::Subject* each : domains) {
        std::string owner;
        for (const PluginEntry* entry : workbench.plugins().plugins())
            if (std::ranges::contains(workbench.plugins().subjects(entry->manifest.name), each)) owner = entry->manifest.name;
        if (owner.empty()) impl_->origins.push_back({.given = each, .plugin = {}});
        else if (std::ranges::none_of(impl_->origins, [&](const Impl::Origin& origin) { return origin.plugin == owner; }))
            impl_->origins.push_back({.given = nullptr, .plugin = owner});
    }
    impl_->rebuild();
    impl_->make_session();
    // The person's own table of acts is read where it is set, so what is wrong with it is said there.
    workbench.reads_acts([](std::string_view table) {
        std::vector<ActsFault> faults;
        const auto value = omui::parse_json(table);
        if (!value) return std::vector<ActsFault>{{"", value.error().text(), ""}};
        omui::Theme theme;
        if (const auto put = omui::put_acts(theme, *value); !put)
            for (const omui::ActsProblem& problem : put.error()) faults.push_back({problem.pointer, problem.message, problem.hint});
        return faults;
    });
    // What changes the workbench elsewhere (an agent's request on another session) shows here too, and a plugin
    // reloaded (its design edited) at once.
    workbench.on_change([this](std::string_view operation) { refresh(operation); });
    workbench.plugins().on_change([this, alive = std::weak_ptr<int>(impl_->alive)](std::string_view what, const PluginEntry&) {
        if (!alive.lock() || (what != "reloaded" && what != "activated" && what != "deactivated" && what != "disabled")) return;
        impl_->rebuild();  // a stopped plugin's subjects are gone: never asked again
        impl_->serve_subjects(this->subjects());
        refresh();
    });
    refresh();
    impl_->commanded = omui::Watch([this] {
        (void)plugins.get();
        (void)in_designer.get();  // Escape leaves it
        omui::languages().track();
        omui::untracked([this] { make_commands(*this); });
    });
}
Studio::~Studio() {
    if (!impl_) return;
    impl_->commanded.dispose();
    omui::palette::command_set(impl_->commands) = {};  // its runners ask this studio
}

std::string Studio::command_set() const { return impl_->commands; }
void Studio::follow(std::string_view actor) { impl_->along.with(*this, actor); }
std::vector<Studio::Changed> Studio::changed_by_others(std::string_view address, std::string_view subject) {
    return changed_in(impl_->workbench->governance(), impl_->self(), subject.empty() ? domain() : std::string(subject), address);
}

std::string Studio::front() const {
    const Layout& layout = impl_->workbench->layout();
    const auto areas = areas_of(layout);
    if (std::ranges::any_of(areas, [&](const Area* area) { return area->id == in_front.peek(); })) return in_front.peek();
    return areas.empty() ? std::string() : std::ranges::any_of(areas, [&](const Area* area) { return area->id == layout.home; }) ? layout.home : areas.front()->id;
}

Workbench& Studio::workbench() noexcept { return *impl_->workbench; }
meng::agent::SubjectSession& Studio::session() noexcept { return impl_->current(); }
std::string Studio::person() const { return openas::format(impl_->person); }

std::vector<meng::agent::Subject*> Studio::subjects() const {
    std::vector<meng::agent::Subject*> out{impl_->workbench};
    std::ranges::copy(impl_->domains, std::back_inserter(out));
    return out;
}

std::vector<meng::agent::Subject*> Studio::held() const {
    std::vector<meng::agent::Subject*> out = subjects();
    std::ranges::copy(impl_->beside, std::back_inserter(out));
    return out;
}

void Studio::add_subject(meng::agent::Subject* subject) {
    if (!subject || std::ranges::contains(impl_->beside, subject)) return;
    impl_->beside.push_back(subject);
    impl_->stale = true;
    impl_->serve_subjects(subjects());
    refresh();
}

void Studio::remove_subject(meng::agent::Subject* subject) {
    if (std::erase(impl_->beside, subject) == 0) return;
    impl_->stale = true;
    impl_->serve_subjects(subjects());
    refresh();
}

std::vector<std::string> Studio::designs() const {
    std::vector<std::string> out;
    for (const meng::agent::Subject* subject : impl_->designs()) out.emplace_back(subject->name());
    return out;
}

std::string Studio::domain() const {
    const meng::agent::Subject* subject = impl_->designed();
    return subject ? std::string(subject->name()) : std::string();
}

std::string Studio::domain(const Area& area) const {
    if (!area.subject.empty()) return area.subject;
    return area.of.empty() ? domain() : impl_->holder(area.of);
}

std::string Studio::reads(const Area& area) {
    if (area.subject.empty() && area.of.empty()) (void)designing.get();
    std::string name = domain(area);
    auto found = impl_->followed.find(name);
    if (found == impl_->followed.end()) {
        const meng::agent::Subject* subject = impl_->designed(name);
        found = impl_->followed.emplace(name, omui::signal<std::uint64_t>(subject ? impl_->states[subject] : 0)).first;
    }
    (void)found->second.get();
    return name;
}

std::vector<std::string> Studio::chosen(std::string_view subject) {
    const std::vector<std::string>& selected = selection.get();
    return subject.empty() || subject == designing.get() ? selected : std::vector<std::string>{};
}

std::expected<meng::agent::DesignState, std::string> Studio::snapshot(std::string_view of) {
    meng::agent::Subject* subject = impl_->designed(of);
    meng::agent::Design* design = subject ? subject->design() : nullptr;
    if (!design || !design->facets().structure) return std::unexpected(std::string("no domain here has a structure"));
    return meng::agent::read_state(*design);
}

void Studio::draws(std::string_view subject, Drawer drawer, std::function<void()> device_leaves) {
    impl_->drawers.insert_or_assign(std::string(subject), std::move(drawer));
    if (device_leaves) impl_->device_leaves.push_back(std::move(device_leaves));
}
void Studio::device_leaves() {
    for (const auto& tell : impl_->device_leaves) tell();
}
void Studio::leads(std::string_view subject) {
    impl_->leading = subject;
    impl_->rebuild();
}

std::expected<Drawing, std::string> Studio::drawing(std::string_view of, double time, std::string_view named) {
    const meng::agent::Subject* subject = impl_->designed(named);
    if (!subject) return std::unexpected(named.empty() ? std::string("no domain here is designed") : std::format("no designed subject `{}` here", named));
    const auto drawer = impl_->drawers.find(subject->name());
    if (drawer == impl_->drawers.end()) return std::unexpected(std::format("`{}` gives no vectors: its picture is read", subject->name()));
    auto drawn = drawer->second(of, time);
    if (drawn && drawn->sharp) impl_->settle(settled);
    return drawn;
}

void Studio::mark(std::string_view subject) {
    if (auto now = snapshot(subject)) impl_->marked.insert_or_assign(subject.empty() ? domain() : std::string(subject), std::move(*now));
}

std::vector<meng::agent::DesignChange> Studio::since_mark(std::string_view subject) {
    auto now = snapshot(subject);
    if (!now) return {};
    const auto [marked, first] = impl_->marked.try_emplace(subject.empty() ? domain() : std::string(subject));
    if (first) {
        marked->second = std::move(*now);
        return {};
    }
    return meng::agent::diff(marked->second, *now);
}

void Studio::share(const Governance& governance) {
    impl_->governance = governance;
    if (const auto& acts = impl_->workbench->governance().acts) impl_->hears = acts->on_act([](const meng::agent::Act&) {});
    impl_->stale = true;  // made again with the governance's books before the next request
    status_said_.clear();
    refresh();
}

std::map<std::string, std::string> Studio::sources(std::string_view of) {
    meng::agent::Subject* subject = impl_->designed(of);
    meng::agent::Sources* kept = subject ? subject->design()->sources() : nullptr;
    return kept ? kept->texts() : std::map<std::string, std::string>{};
}

std::string Studio::keeper_of(std::string_view source) {
    if (source.empty()) return {};
    for (meng::agent::Subject* const each : subjects())
        if (meng::agent::Sources* const kept = each->design() ? each->design()->sources() : nullptr; kept && kept->texts().contains(std::string(source))) return std::string(each->name());
    return {};
}

std::string Studio::written_in(std::string_view of) {
    meng::agent::Subject* subject = impl_->designed(of);
    if (!subject || subject->design()->sources()) return std::string(of);
    const auto first = subject->design()->children("");
    if (!first || first->empty()) return std::string(of);
    if (const auto place = subject->design()->source_of(first->front().address))
        for (meng::agent::Subject* const each : subjects())
            if (meng::agent::Sources* const kept = each->design() ? each->design()->sources() : nullptr; kept && kept->texts().contains(place->path)) return std::string(each->name());
    return std::string(of);
}

std::optional<meng::agent::SourcePlace> Studio::place_of(std::string_view address, std::string_view of) {
    meng::agent::Subject* subject = impl_->designed(of);
    if (!subject) return std::nullopt;
    auto place = subject->design()->source_of(address);
    return place ? std::optional(std::move(*place)) : std::nullopt;
}

std::uint64_t Studio::changes_seen() const {
    const Governance& rule = impl_->workbench->governance();
    return rule.changes ? rule.changes->last() : 0;
}

std::vector<Studio::Lines> Studio::lines_since(std::uint64_t seen, std::string_view source, Lines whole) {
    const Governance& rule = impl_->workbench->governance();
    if (!rule.changes) return {whole};
    const std::vector<meng::agent::Delta> changed = rule.changes->read({.since = seen, .subject = {}, .at = {}, .limit = std::numeric_limits<std::size_t>::max()});
    const auto hue = [&](const openas::Actor& by) {
        const std::string actor = meng::agent::participant_of(openas::format(by));
        return rule.presence && actor != impl_->self() ? static_cast<std::int64_t>(rule.presence->number(actor)) : -1;
    };
    std::vector<Lines> out;
    for (const meng::agent::Delta& change : changed) {
        if (change.address != source || change.value.empty()) continue;
        const auto value = mlibs::json::Document::parse(change.value, "lines");
        if (!value) continue;
        const auto line = [&](std::string_view of, std::size_t which) { return value->root()[of][which].integer().value_or(0); };
        const Lines now{.from = line("lines", 0), .to = line("lines", 1), .hue = hue(change.actor)};
        if (now.from < 1) continue;
        // What was below moves with it.
        for (Lines& earlier : out)
            if (const std::int64_t moved = now.to - line("was", 1); earlier.from > line("was", 1)) earlier.from += moved, earlier.to += moved;
        out.push_back(now);
    }
    if (out.empty()) whole.hue = changed.empty() ? -1 : hue(changed.back().actor), out.push_back(whole);
    return out;
}

void Studio::after(double wait, std::function<void()> run) {
    if (!impl_->services) return;
    // (What was said goes away by itself: no run and no film waits for it.)
    (void)impl_->services->ambient_after(omui::seconds(wait), [run = std::move(run), still = std::weak_ptr<int>(impl_->alive)] {
        if (!still.expired()) run();
    });
}

namespace {

// A plugin's view document as JSON: its declaration evaluated (`defineView` from "openmui/define"), or its snapshot.
std::expected<std::string, std::string> view_json(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::generic_utf8(file);
    if (name.ends_with(".json")) {
        auto text = mcpplibs::os::fs::read(file);
        if (!text) return std::unexpected(std::format("{} cannot be read", name));
        return std::move(*text);
    }
    // A workbench in a page evaluates a view as one in a window does: mlibs.ts's evaluator, omui's define modules.
    auto data = mlibs::ts::evaluate(file, omui::lang::ts::data_options({}));
    if (!data) return std::unexpected(data.error().text());
    if (data->kind != "view") return std::unexpected(std::format("{}: its default export is defineView(…) from \"openmui/define\", not a {}", name, data->kind));
    return std::move(data->json);
}

std::string said(const std::vector<omui::viewdoc::Diagnostic>& diagnostics, std::string_view file) {
    std::string out;
    for (const auto& diagnostic : diagnostics) out += std::format("{}{}", out.empty() ? "" : "\n", diagnostic.text(file));
    return out;
}

}  // namespace

void Studio::Impl::serve_subjects(const std::vector<meng::agent::Subject*>& own) {
    if (!services) return;
    std::vector<meng::agent::Subject*> wanted = own;
    for (meng::agent::Subject* subject : beside)
        if (!std::ranges::contains(wanted, subject)) wanted.push_back(subject);
    for (meng::agent::Subject* subject : workbench->plugins().subjects())
        if (!std::ranges::contains(wanted, subject)) wanted.push_back(subject);
    for (meng::agent::Subject* subject : served)
        if (!std::ranges::contains(wanted, subject)) services->remove_subject(*subject);
    for (meng::agent::Subject* subject : wanted)
        if (!std::ranges::contains(served, subject)) services->add_subject(*subject);
    served = std::move(wanted);
}

void Studio::unserve() {
    impl_->told_of_changes.reset();
    if (impl_->services) {
        if (impl_->settling) impl_->services->cancel(std::exchange(impl_->settling, 0));
        if (impl_->again_timer) impl_->services->cancel(std::exchange(impl_->again_timer, 0));
        for (meng::agent::Subject* subject : impl_->served) impl_->services->remove_subject(*subject);
        // What was registered on that runtime answers through this studio: taken back with it.
        for (const char* name : {"studio.write", "studio.keys", "studio.hold", "studio.sit", "studio.leave", "studio.find", "studio.save", "studio.open", "studio.undo", "studio.redo"}) (void)impl_->services->verbs().remove(name);
        for (const std::string& name : impl_->verbs) (void)impl_->services->verbs().remove(name);
    }
    impl_->served.clear();
    impl_->verbs.clear();
    impl_->played = {};
    if (impl_->services) omui::give_shapes(*impl_->services, {});
    impl_->services = nullptr;  // nothing more served there (a plugin activating later is not)
}

void register_components() {
    static std::once_flag registered;
    std::call_once(registered, [] {
        omui::register_base_components();
        omui::register_graph_editor();
        omui::register_dope_sheet();
        omui::register_tracks();
        omui::register_curve_editor();
        omui::register_scene_viewport();
        omui::register_point_brush();
        omui::register_manipulator();
        omui::register_dock_area();
    });
}

omui::Services* Studio::services() const noexcept { return impl_->services; }

// `<subject>:<address>@<seconds>`: the form that node has itself then (the design's `form`), kept until its domain changes.
std::shared_ptr<const mlibs::geom::Shape> Studio::Impl::form_of(std::string_view name) {
    const std::size_t colon = name.find(':'), at = name.rfind('@');
    if (colon == std::string_view::npos || at == std::string_view::npos || at < colon) return nullptr;
    const std::string_view subject_name = name.substr(0, colon), address = name.substr(colon + 1, at - colon - 1);
    meng::agent::Subject* const subject = designed(subject_name);
    meng::agent::Design* const design = subject ? subject->design() : nullptr;
    if (!design) return nullptr;
    const std::uint64_t state = states[subject];
    Form& kept = forms[std::string(name.substr(0, at))];
    if (kept.name == name && kept.state == state) return kept.shape;
    kept = {.name = std::string(name), .state = state, .shape = nullptr};
    double time = 0;
    const std::string_view seconds = name.substr(at + 1);
    std::from_chars(seconds.data(), seconds.data() + seconds.size(), time);
    const auto form = design->form(address, time);
    if (!form || form->format != "omsh") return nullptr;
    if (auto mesh = mlibs::geom::read_stored({reinterpret_cast<const std::uint8_t*>(form->bytes.data()), form->bytes.size()})) kept.shape = mlibs::geom::shape_of(*mesh);
    return kept.shape;
}

void Studio::serve(omui::Services& services) {
    impl_->services = &services;
    omui::give_shapes(services, [impl = impl_.get()](std::string_view name) { return impl->form_of(name); });
    // What plays moves the plugins' views that show it, a frame of it at a time.
    impl_->played = omui::Watch([this] {
        (void)running.get();
        omui::untracked([this] {
            for (auto& [area, shown] : impl_->plugin_views) impl_->fill(shown, *this, false);
        });
    });
    impl_->serve_subjects(subjects());
    register_components();
    // `studio.write`: what a plugin's view writes — a property the design service gives for a node, with a new value,
    // sent as the person's request (the write the property names, nothing else: a view cannot send another request
    // as the person). The person at the window only.
    if (!services.verbs().find("studio.write"))
        (void)services.verbs().add({.name = "studio.write",
                                    .summary = "Write a property of a designed node, as its design service says it is written",
                                    .effect = omui::Effect::reversible,
                                    .answer = {},
                                    .args = {{"subject", "string"}, {"at", "string"}, {"property", "string"}, {"value", "any"}},
                                    .person = true,
                                    .undoable = false},
                                   [this](const omui::Value& args) -> omui::VerbResult {
                                       const auto text = [&](std::string_view key) {
                                           const omui::Value* given = args.get(key);
                                           return given && given->type() == omui::Value::Type::text ? std::string(given->as_string()) : std::string();
                                       };
                                       const std::string subject = text("subject"), at = text("at"), property = text("property");
                                       const omui::Value* value = args.get("value");
                                       const Reply props = ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::quote::json(subject), mlibs::quote::json(at)));
                                       auto parsed = mlibs::json::Document::parse(props.data.empty() ? std::string_view("{}") : std::string_view(props.data), "props");
                                       std::string write, computed;
                                       if (parsed)
                                           for (const auto& each : parsed->root()["properties"].items()) {
                                               if (each["name"].text() != property) continue;
                                               if (each["write"].is_object()) write = each["write"].dump();
                                               computed = each["computed"].text().value_or("");
                                           }
                                       if (write.empty())
                                           return std::unexpected(omui::Failure(std::format("`{}` of `{}` ({}) is not written by a request here: {}", property, at, subject,
                                                                                            !computed.empty() ? std::format("code computes it at {}", computed)
                                                                                            : props.done      ? std::string("read only")
                                                                                                              : props.text)));
                                       const std::string place = R"({"$value":{}})";
                                       const auto where = write.find(place);
                                       if (where == std::string::npos) return std::unexpected(omui::Failure(std::format("`{}`'s write has no place for its value", property)));
                                       write.replace(where, place.size(), value ? value->json() : std::string("null"));
                                       const Reply done = ask(write);
                                       if (!done.done) return std::unexpected(omui::Failure(done.text.empty() ? done.code : done.text));
                                       auto data = omui::parse_json(done.data.empty() ? std::string_view("null") : std::string_view(done.data));
                                       return data ? std::move(*data) : omui::Value{};
                                   });
    // `studio.keys` and `studio.hold`: a plugin view's sheet of keys (a dope sheet, a curve editor) written back and
    // held as the person's gesture, by the keyed properties' own requests (Studio::write_keys, Studio::hold_keys).
    const auto text_arg = [](const omui::Value& args, std::string_view key) {
        const omui::Value* given = args.get(key);
        return given && given->type() == omui::Value::Type::text ? std::string(given->as_string()) : std::string();
    };
    if (!services.verbs().find("studio.keys"))
        (void)services.verbs().add({.name = "studio.keys",
                                    .summary = "Write keyed properties back from a sheet's rows: each changed one by its own request, together in one transaction",
                                    .effect = omui::Effect::reversible,
                                    .answer = {},
                                    .args = {{"subject", "string"}, {"rows", "any"}, {"places", "any"}},
                                    .person = true,
                                    .undoable = false},
                                   [this, text_arg](const omui::Value& args) -> omui::VerbResult {
                                       const omui::Value* rows = args.get("rows");
                                       const omui::Value* places = args.get("places");
                                       if (!rows || !places) return std::unexpected(omui::Failure("`studio.keys` takes the rows as they are now and the places they were read from"));
                                       auto written = write_keys(text_arg(args, "subject"), *rows, *places);
                                       if (!written) return std::unexpected(omui::Failure(written.error()));
                                       return omui::Value(static_cast<std::int64_t>(*written));
                                   });
    if (!services.verbs().find("studio.hold"))
        (void)services.verbs().add({.name = "studio.hold",
                                    .summary = "Hold keyed properties from others while a gesture is under way",
                                    .effect = omui::Effect::reversible,
                                    .answer = {},
                                    .args = {{"subject", "string"}, {"places", "any"}},
                                    .person = true,
                                    .undoable = false},
                                   [this, text_arg](const omui::Value& args) -> omui::VerbResult {
                                       if (const omui::Value* places = args.get("places")) hold_keys(text_arg(args, "subject"), *places);
                                       return omui::Value{};
                                   });
    // What a bar's items do (`contributes.bar`): the palette opened, what is not saved written, an editor opened, the
    // person's own last change taken back or done again.
    const auto pressed = [&services](std::string name, std::string summary, std::vector<std::pair<std::string, std::string>> args, std::function<Reply(const omui::Value&)> run) {
        if (services.verbs().find(name)) return;
        (void)services.verbs().add({.name = std::move(name), .summary = std::move(summary), .effect = omui::Effect::reversible, .answer = {}, .args = std::move(args), .person = true, .undoable = false},
                                   [run = std::move(run)](const omui::Value& given) -> omui::VerbResult {
                                       const Reply done = run(given);
                                       if (!done.done && !done.later) return std::unexpected(omui::Failure(done.text.empty() ? done.code : done.text));
                                       return omui::Value{};
                                   });
    };
    pressed("studio.find", "Open the palette that finds everything that can be done here", {}, [this](const omui::Value&) {
        finding.set(true);
        return Reply{.done = true};
    });
    pressed("studio.save", "Write what is not saved yet", {}, [this](const omui::Value&) { return editors::save(*this); });
    pressed("studio.open", "Open an editor at the window's right; close it where it is there", {{"editor", "string"}}, [this, text_arg](const omui::Value& args) {
        return open_editor(text_arg(args, "editor"));
    });
    pressed("studio.undo", "Take the person's last change back", {}, [this](const omui::Value&) { return ask(R"({"op":"undo"})"); });
    pressed("studio.redo", "Do again what the person took back last", {}, [this](const omui::Value&) { return ask(R"({"op":"redo"})"); });
    // `studio.sit` and `studio.leave`: the person takes a seat of a running subject, or stands up from it (the kernel's
    // `sit` and `leave`, through the person's own session): a plugin view's seats panel seats the person, not itself.
    for (const std::string_view verb : {std::string_view("sit"), std::string_view("leave")}) {
        const std::string name = std::format("studio.{}", verb);
        if (services.verbs().find(name)) continue;
        (void)services.verbs().add({.name = name,
                                    .summary = verb == "sit" ? "Sit the person in a seat of a running subject" : "The person leaves a seat",
                                    .effect = omui::Effect::reversible,
                                    .answer = {},
                                    .args = {{"subject", "string"}, {"at", "string"}},
                                    .person = true,
                                    .undoable = false},
                                   [this, text_arg, verb](const omui::Value& args) -> omui::VerbResult {
                                       const Reply done = ask(std::format(R"({{"op":{},"subject":{},"at":{}}})", mlibs::quote::json(verb), mlibs::quote::json(text_arg(args, "subject")),
                                                                          mlibs::quote::json(text_arg(args, "at"))));
                                       if (!done.done) return std::unexpected(omui::Failure(done.text.empty() ? done.code : done.text));
                                       auto data = omui::parse_json(done.data.empty() ? std::string_view("null") : std::string_view(done.data));
                                       return data ? std::move(*data) : omui::Value{};
                                   });
    }
}

// The window's model a plugin view's model is in an area: the area's own.
std::string area_model(std::string_view area, std::string_view model) { return std::format("area:{}/{}", area, model); }

void Studio::Impl::fill(PluginShown& shown, Studio& studio, bool again) {
    if (!shown.view || !services) return;
    // The area's (or the card's) `of` and moment (its state's `time`), as they are now; one closed since is asked nothing.
    const std::string& area = shown.area.id;
    const Layout& now = workbench->layout();
    bool there = area.starts_with("canvas.");  // a document on the canvas, by its key: no area of the layout
    if (there) shown.area.state = held_state(studio, area);
    for (const Area* each : areas_of(now))
        if (each->id == area) shown.area = *each, there = true;
    for (const Card& each : now.canvas.cards)
        if (each.id == area) shown.area.of = each.of, shown.area.state = each.state, shown.area.subject = each.subject, there = true;
    if (!there) return;
    shown.entered.set(omui::Value(!area.starts_with("canvas.")));
    const std::string of = shown.area.of, subject = shown.area.subject;
    double time = time_in(shown.area.state);
    // While it plays, the moment that has come to.
    if (const auto& played = studio.running.peek(); played && !played->player.expired() && played->document == of && (subject.empty() || played->subject == subject)) time = played->time;
    shown.of.set(omui::Value(of));
    shown.moment.set(omui::Value(time));
    // What the person has selected, to a view that declares `selection`: handed on by its buttons and its reads.
    std::string chosen;
    const bool wants = std::ranges::any_of(shown.view->document().signals, [](const omui::viewdoc::SignalDecl& signal) { return signal.name == "selection"; });
    if (wants) {
        omui::Value::List addresses;
        for (const std::string& address : workbench->selection(studio.person())) {
            addresses.emplace_back(address);
            chosen += std::format("{}{}", chosen.empty() ? "" : ",", mlibs::quote::json(address));
        }
        shown.selection.set(omui::Value(std::move(addresses)));
    }
    const PluginEntry* entry = workbench->plugins().find(shown.plugin);
    const std::string read = std::format("{:016x}|{:016x}|{}|{}|{}|{}", entry ? entry->code : 0, domains_state, subject, of, time, chosen);
    if (!again && read == shown.read) return;
    shown.read = read;
    // Each model it declares: the rows of the plugin's read of that name, asked with what the area shows.
    std::string refused;
    for (const auto& [model, type] : shown.view->document().models) {
        const std::string nodes = wants ? std::format(R"(,"nodes":[{}])", chosen) : std::string();
        const std::string in = subject.empty() ? std::string() : std::format(R"(,"subject":{})", mlibs::quote::json(subject));
        const Reply rows = studio.ask(std::format(R"({{"op":{},"of":{}{},"time":{}{}}})", mlibs::quote::json(std::format("{}.{}", shown.plugin, model)), mlibs::quote::json(of), in, time, nodes));
        if (!rows.done) refused = std::format("`{}.{}` did not answer: {}", shown.plugin, model, rows.text);
        auto parsed = omui::parse_json(rows.data.empty() ? std::string_view("[]") : std::string_view(rows.data));
        std::vector<omui::Row> made;
        if (parsed) {
            const omui::Value* list = parsed->get("rows") ? parsed->get("rows") : &*parsed;
            if (list->list())
                for (const omui::Value& row : *list->list()) {
                    if (const omui::Value* key = row.get("key"); key && key->type() == omui::Value::Type::text) made.push_back({std::string(key->as_string()), row});
                    else refused = std::format("`{}.{}` gives a row without a `key` (a text): give each row one, its name in the list", shown.plugin, model);
                }
        }
        omui::Model& target = services->model(area_model(area, model));
        target.clear();
        // A key a list cannot take (an address with `/` is one) refuses the rows: said here, never an empty list in silence.
        if (!made.empty())
            if (auto pushed = target.push(std::move(made)); !pushed)
                refused = std::format("`{}.{}` gives rows this list cannot show: {}", shown.plugin, model, pushed.error().message);
    }
    shown.refused.set(refused);
}

void Studio::put_rows(const std::string& model, std::vector<omui::Row> rows) {
    if (!impl_->services) return;
    omui::Model& target = impl_->services->model(model);
    if (std::ranges::equal(target.rows(), rows, [](const omui::Row& one, const omui::Row& other) { return one.key == other.key && one.fields == other.fields; })) return;
    omui::batch([&] {
        target.clear();
        if (const auto pushed = target.push(std::move(rows)); !pushed) std::println(std::cerr, "mstudio.editors: {}: {}", model, pushed.error().message);
    });
}

void Studio::take_bar() {
    const auto chosen = omui::parse_json(impl_->workbench->setting("window.bar"));
    const std::string name(chosen ? chosen->as_string() : std::string_view());
    const PluginEntry* const its = name.empty() ? nullptr : impl_->workbench->plugins().find(name);
    if (!its || its->manifest.bar.empty() || (its->state != PluginState::active && its->state != PluginState::enabled)) {
        impl_->bar_code = 0;
        bar_wrong.set({});
        return bar_from.set({});
    }
    if (its->code == impl_->bar_code) return;
    impl_->bar_code = its->code;
    const std::string file = its->manifest.bar;
    const auto document = view_json(its->directory / mcpplibs::os::fs::from_utf8(file));
    const std::string wrong = document ? bar_fault(*document, file) : document.error();
    if (wrong.empty()) bar_from.set({.plugin = name, .file = file, .document = *document});
    else if (wrong != bar_wrong.peek()) say(words("bar.not_taken", omui::Value{}.set("name", name).set("why", wrong)));
    // Another plugin's stood there: not this one's, the program's own.
    if (!wrong.empty() && bar_from.peek().plugin != name) bar_from.set({});
    bar_wrong.set(wrong);
}

omui::Element Studio::plugin_view(const Area& area) {
    // Made again when a plugin is enabled, disabled or reloaded (its view itself reloads in place).
    return omui::dynamic([this, area] {
        (void)plugins.get();
        return omui::untracked([&] { return std::vector<omui::Element>{plugin_element(area)}; });
    });
}

omui::Element Studio::plugin_element(const Area& area) {
    const std::string id = "plugin." + id_of(area.id);
    const auto why = [&](std::string text) {
        return omui::text({.id = "area." + id_of(area.id) + ".missing", .text = std::move(text), .style = "caption", .color = "text_muted"});
    };
    // The plugin that contributes the type, and its view's file.
    const PluginEntry* entry = nullptr;
    const EditorContribution* editor = nullptr;
    for (const PluginEntry* each : impl_->workbench->plugins().plugins())
        for (const EditorContribution& contributed : each->manifest.editors)
            if (contributed.id == area.editor) {
                entry = each;
                editor = &contributed;
            }
    if (!entry) return why(std::format("No view here draws an editor of type `{}`: no plugin here contributes it (workbench.plugin.list).", area.editor));
    // Not serving: what it waits for, or why it cannot, with the way on.
    switch (entry->state) {
        case PluginState::active: break;
        case PluginState::found:
            return why(std::format("`{}` contributes `{}` and is not enabled: enable it (workbench.plugin.enable).", entry->manifest.name, area.editor));
        case PluginState::enabled:
            return why(std::format("`{}` contributes `{}` and is enabled, waiting for what activates it (workbench.plugin.list says what).", entry->manifest.name,
                                   area.editor));
        case PluginState::refused:
        case PluginState::failed: return why(std::format("`{}` contributes `{}` and is {}: {}", entry->manifest.name, area.editor, state_name(entry->state), entry->why));
    }
    if (!impl_->services) return why(std::format("`{}`'s view is drawn in a window: this one has no runtime yet.", entry->manifest.name));
    // Its operations, the verbs its buttons invoke: each the person's request through this studio's session. Only the
    // person at the window invokes them (an agent sends the plugin's requests itself).
    for (meng::agent::Subject* subject : impl_->workbench->plugins().subjects())
        for (const auto& operation : subject->operations()) {
            const std::string name(operation.operation.name);
            if (impl_->verbs.contains(name) || !name.starts_with(entry->manifest.name + ".")) continue;
            omui::VerbDesc description = omui::verb_of(operation);
            description.person = true;
            const auto added = impl_->services->verbs().add(std::move(description), [this, name](const omui::Value& args) -> omui::VerbResult {
                const std::string given = args.map() ? args.json() : std::string("{}");
                const std::string request = given.size() > 2 ? std::format(R"({{"op":{},{})", mlibs::quote::json(name), given.substr(1)) : std::format(R"({{"op":{}}})", mlibs::quote::json(name));
                const Reply reply = ask(request);
                if (!reply.done) return std::unexpected(omui::Failure(reply.text.empty() ? reply.code : reply.text));
                auto value = omui::parse_json(reply.data.empty() ? std::string_view("null") : std::string_view(reply.data));
                return value ? std::move(*value) : omui::Value{};
            });
            if (added) impl_->verbs.insert(name);
        }
    // The plugin's subjects reached through the person's session, kept by the plugin's name (the session made again
    // before its next request when that brings a subject more).
    if (std::ranges::none_of(impl_->origins, [&](const Impl::Origin& origin) { return origin.plugin == entry->manifest.name; })) {
        impl_->origins.push_back({.given = nullptr, .plugin = entry->manifest.name});
        impl_->rebuild();
    }
    auto& shown = impl_->plugin_views[area.id];
    shown.area = area;
    const std::filesystem::path file = entry->directory / mcpplibs::os::fs::from_utf8(editor->view);
    if (!shown.view || shown.plugin != entry->manifest.name || shown.file != editor->view) {
        shown = {.area = area, .plugin = entry->manifest.name, .file = editor->view, .code = entry->code, .view = std::nullopt, .error = {}};
        auto json = view_json(file);
        if (!json) return why(std::format("`{}`'s view does not read: {}", entry->manifest.name, json.error()));
        // The area's `of` and moment, to a document that declares them `"provided": true`.
        Impl::PluginShown* held = &shown;
        auto loaded = omui::viewdoc::View::load(*impl_->services, *json,
                                                {.file = editor->view,
                                                 .provide = [held](std::string_view name) -> std::optional<omui::Signal<omui::Value>> {
                                                     if (name == "of") return held->of;
                                                     if (name == "moment") return held->moment;
                                                     if (name == "selection") return held->selection;
                                                     if (name == "entered") return held->entered;
                                                     return std::nullopt;
                                                 },
                                                 // Its models the area's own: two areas of one view, each its rows.
                                                 .model = [area = area.id](std::string_view name) { return area_model(area, name); }});
        if (!loaded) return why(std::format("`{}`'s view does not read: {}", entry->manifest.name, said(loaded.error(), editor->view)));
        shown.view.emplace(std::move(*loaded));
    }
    impl_->fill(shown, *this, false);
    const omui::Signal<std::string> refused = shown.refused;
    return omui::column({.id = id, .min_height = 0, .grow = 1},
                        {omui::when([refused] { return !refused.get().empty(); },
                                    [refused, area = id_of(area.id)] {
                                        return omui::text({.id = "area." + area + ".refused", .text = omui::derive([refused] { return refused.get(); }), .style = "caption", .color = "text_muted"});
                                    }),
                         shown.view->element()});
}

void Studio::Impl::read_states(const std::set<std::string, std::less<>>* only) {
    std::map<const meng::agent::Subject*, std::uint64_t> now;
    mlibs::hash::Fnv1a all;
    const std::uint64_t spoken = words_state();  // a design with words in it is another in another language
    for (const auto* list : {&domains, &beside})
        for (const meng::agent::Subject* each : *list) {
            const auto before = states.find(each);
            const std::uint64_t state = only && before != states.end() && !only->contains(each->name()) ? before->second : each->state_hash() ^ spoken;
            now.emplace(each, state);
            all.u64(state);
        }
    states = std::move(now);
    domains_state = all.value();
}

void Studio::refresh(std::string_view operation) { read_again(operation, nullptr); }

std::shared_ptr<void>& Studio::keeping(const std::string& key) { return impl_->kept[key]; }

void Studio::Impl::dress() {
    if (!runtime) return;
    const auto wanted = omui::parse_json(workbench->setting("window.appearance"));
    const std::string look(wanted ? wanted->as_string("system") : "system");
    if (look == appearance) return;
    appearance = look;
    if (const auto put = set_appearance(*runtime, look == "system" ? std::string_view() : std::string_view(look)); !put) std::println(std::cerr, "mstudio.editors: {}", put.error());
}

void Studio::keys_to(omui::NodeId node) {
    if (impl_->runtime && node && !impl_->runtime->focused()) impl_->runtime->focus(node);
}

std::function<double()> Studio::clock() const {
    return [time = impl_->time] { return time->now(); };
}

void Studio::shows_in(omui::Runtime* runtime, std::filesystem::path project) {
    impl_->runtime = runtime, impl_->appearance.clear();
    impl_->time->last = impl_->time->now(), impl_->time->runtime = runtime;
    if (impl_->apart)
        impl_->apart->tells(runtime ? std::function<void()>([this, queue = &runtime->queue(), still = std::weak_ptr<int>(impl_->alive)] {
            queue->post([this, still] {
                if (still.expired()) return;
                const auto [pictures, boxes] = impl_->take_pictures();
                if (pictures) settled.set(settled.peek() + 1);
                if (boxes) boxes_found.set(boxes_found.peek() + 1);
            });
        }) : std::function<void()>());
    impl_->dress();
    impl_->acts.into(runtime, std::move(project));
    if (impl_->acts.lay(*impl_->workbench)) presented.set(presented.peek() + 1);
}

const std::vector<std::string>& Studio::left_out_of_acts() const noexcept { return impl_->acts.left_out(); }

void Studio::read_again(std::string_view operation, const std::set<std::string, std::less<>>* only) {
    // The domains' states are read from their sources (a domain's files): not for a change of the workbench alone, or
    // of who points at or has selected what.
    const bool domains_too = !operation.starts_with("workbench.") && operation != "select" && operation != "point";
    const mlibs::trace::Span whole("studio.refresh", "mstudio.editors");  // where a window's reading goes
    std::optional<mlibs::trace::Span> stage(std::in_place, "studio.refresh.plugins", "mstudio.editors");
    take_words(impl_->workbench->plugins());
    {
        std::string all;
        for (const PluginEntry* entry : impl_->workbench->plugins().plugins()) all += std::format("{}:{}:{:016x}:{};", entry->manifest.name, state_name(entry->state), entry->code, entry->service ? entry->service->ends : 0);
        plugins.set(mlibs::hash::fnv1a(all));
    }
    take_bar();
    // A plugin reloaded: its view read again, in place (its signals keep their values); one that does not read stays
    // as it was, and says why.
    for (auto& [area, shown] : impl_->plugin_views) {
        const PluginEntry* entry = impl_->workbench->plugins().find(shown.plugin);
        if (!entry || !shown.view || entry->code == shown.code) continue;
        shown.code = entry->code;
        auto json = view_json(entry->directory / mcpplibs::os::fs::from_utf8(shown.file));
        if (!json) {
            shown.error = json.error();
            continue;
        }
        auto reloaded = shown.view->reload(*json);
        shown.error = reloaded ? std::string() : said(reloaded.error(), shown.file);
    }
    stage.reset();
    // The domains' states, read once a refresh (a plugin view's rows and the window both follow them).
    if (domains_too) {
        const mlibs::trace::Span hashed("studio.refresh.domains", "mstudio.editors");
        impl_->read_states(only);
    }
    // The subject the window designs is where its person chose something last.
    if (const std::string at = impl_->workbench->selected_in(person()); !at.empty() && impl_->designed(at)) impl_->designing = at;
    for (auto& [area, shown] : impl_->plugin_views) impl_->fill(shown, *this, false);
    // How others' work is shown, before what of it is: turned off, nothing of them is, neither on the rows nor at the top.
    if (impl_->acts.lay(*impl_->workbench)) presented.set(presented.peek() + 1);
    const bool off = impl_->acts.off(*impl_->workbench);
    impl_->forget_closed();
    // Equal values tell no one: a reading that finds nothing changed costs the views nothing.
    omui::batch([&] {
        // The layout without its areas' states, and the states apart: a moment moved draws again what shows it alone.
        const Layout& now = impl_->workbench->layout();
        Layout bare = now;
        std::map<std::string, std::string> held;
        for (const Area* each : areas_of(now)) {
            held.emplace(each->id, each->state);
            if (Area* mine = find_area(bare, each->id)) mine->state.clear();
        }
        layout.set(write_layout(bare));
        in_designer.set(impl_->workbench->in_designer());
        held.insert(on_canvas.begin(), on_canvas.end());
        states.set(std::move(held));
        selection.set(impl_->workbench->selection(person()));
        const meng::agent::Subject* subject = impl_->designed();
        designing.set(subject ? std::string(subject->name()) : std::string());
        state.set(subject ? impl_->states[subject] : 0);
        domains.set(impl_->domains_state);
        for (auto& [name, told] : impl_->followed) {
            const meng::agent::Subject* each = impl_->designed(name);
            told.set(each ? impl_->states[each] : 0);
        }
        const Governance& rule = impl_->workbench->governance();
        std::string said;
        if (rule.levels) said = words("window.agents", omui::Value{}.set("level", words(std::format("level.{}", meng::agent::control::level_name(rule.levels->level)))));
        policy.set(said);
        unsaved.set(impl_->workbench->unsaved());
        if (rule.changes) {
            // By the place it changed; of several, how many more.
            const auto said_of = [](const std::vector<meng::agent::Delta>& changed) {
                if (changed.empty()) return std::string();
                const meng::agent::Delta& first = changed.front();
                std::string out = first.address.substr(first.address.rfind('/') + 1);
                if (!first.property.empty()) out += (out.empty() ? "" : " · ") + first.property;
                if (out.empty()) out = first.subject;
                return changed.size() > 1 ? std::format("{} +{}", out, changed.size() - 1) : out;
            };
            steps.set({.back = said_of(rule.changes->last_of(person())), .again = said_of(rule.changes->last_taken_back(person()).changes)});
        }
        {
            const std::optional<Unsaved>& left = unsaved.peek();
            const double now = rule.clock ? rule.clock() : 0;
            if (!left || left->files == 0) impl_->unsaved_since.reset();
            else if (!impl_->unsaved_since) impl_->unsaved_since = now;
            unsaved_stands.set(left && (!left->why.empty() || (impl_->unsaved_since && now - *impl_->unsaved_since >= 1)));
        }
        remarks.set(rule.annotations ? rule.annotations->revision() : 0);
        {
            std::string given;
            if (rule.access)
                for (const auto& one : rule.access->given()) given += std::format("{}:{};", one.number, one.ran);
            if (rule.approvals)
                for (const auto& one : rule.approvals->list({}, false)) given += std::format("a{}:{};", one.id, static_cast<int>(one.state));
            if (rule.facts) given += std::format("f{};", rule.facts->last());
            governed.set(given.empty() ? 0 : mlibs::hash::fnv1a(given));
        }
        // Who else is where: where the others point, type and select, and the claims held in the designed subjects (the
        // kernel's books).
        const mlibs::trace::Span others("studio.refresh.presence", "mstudio.editors");
        const double moment = rule.clock ? rule.clock() : 0;
        const std::vector<meng::agent::Claim> claimed = rule.claims ? rule.claims->held(moment) : std::vector<meng::agent::Claim>{};
        std::vector<omui::ParticipantMark> marks = omui::participant_marks(
            *rule.presence, claimed, impl_->self(), moment,
            [&](const meng::agent::Target& target, const meng::agent::Place*) -> std::optional<omui::Rect> {
                if (subject && !target.subject.empty() && !impl_->designed(target.subject)) return std::nullopt;
                return omui::Rect{};
            });
        // Each with its participant's role here: a theme's mark may be a role's.
        if (rule.roles)
            for (omui::ParticipantMark& mark : marks)
                if (const auto actor = openas::parse(mark.participant))
                    if (const auto role = rule.roles->of(*actor)) mark.role = role->name;
        if (off) marks.clear();
        presence.set(std::move(marks));
        alone.set(off);
        if (off) people.set({});
        else people.set(people_in(impl_->workbench->governance(), impl_->self()));
        if (const Governance& now = impl_->workbench->governance(); now.clock) minute.set(static_cast<std::int64_t>(now.clock() / 60));
    });
    // How far agents go, what waits, who came: on the bar with the change, not at its next reading.
    if (status_said_.empty() || operation.starts_with("workbench.")) {
        const Governance& rule = impl_->workbench->governance();
        status_read_ = -1;
        read_status(rule.clock ? rule.clock() : 0);
    }
    impl_->along.go(*this);
    impl_->dress();
}

void Studio::follow_changes(omui::Services& services) {
    const Governance& rule = impl_->workbench->governance();
    if (!rule.changes) return impl_->told_of_changes.reset();
    impl_->told_of_changes = rule.changes->on_change([this, &services, still = std::weak_ptr<int>(impl_->alive)](std::span<const meng::agent::Delta> batch) {
        if (impl_->asking > 0) return;  // the person's own is read as it is answered
        // (The workbench tells of its own at once: `on_change`.)
        for (const meng::agent::Delta& delta : batch)
            if (delta.subject != impl_->workbench->name()) impl_->changed.insert(delta.subject);
        if (impl_->changed.empty() || std::exchange(impl_->owed, true)) return;
        (void)services.after(omui::seconds(0), [this, still] {
            if (still.expired()) return;
            impl_->owed = false;
            const auto changed = std::exchange(impl_->changed, {});
            const bool alone = std::ranges::all_of(changed, [&](const std::string& name) { return impl_->moves_itself_alone(name); });
            read_again({}, alone ? &changed : nullptr);
        });
    });
}

namespace {
// Whether a mark is in a subject: its own, or one that says none.
bool within(const omui::ParticipantMark& mark, std::string_view subject) { return mark.subject.empty() || mark.subject == subject; }
}  // namespace

std::vector<omui::ParticipantMark> Studio::presence_at(std::string_view address, std::string_view subject) const {
    std::vector<omui::ParticipantMark> out;
    const std::string in = subject.empty() ? domain() : std::string(subject);
    for (const omui::ParticipantMark& mark : presence.peek()) {
        if (!within(mark, in)) continue;
        // A claim of a part and everything inside it marks what is inside too.
        if (mark.address == address || (mark.subtree && address.starts_with(mark.address + "/"))) out.push_back(mark);
    }
    return out;
}

std::vector<omui::ParticipantMark> Studio::presence_in(std::string_view of, std::string_view subject) const {
    std::vector<omui::ParticipantMark> out;
    const std::string in = subject.empty() ? domain() : std::string(subject);
    for (const omui::ParticipantMark& mark : presence.peek())
        if (within(mark, in) && (of.empty() || mark.address == of || mark.address.starts_with(std::string(of) + "/"))) out.push_back(mark);
    return out;
}

namespace {

}  // namespace

Studio::Told told_of(const Studio::Reply& reply) {
    const auto data = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "reply");
    if (data)
        if (const auto why = data->root()["copied_as_values"].text()) {
            const auto unknown = data->root()["unknown"].text();
            return {.text = unknown ? words("window.copied_values_name", omui::Value{}.set("name", *unknown)) : words("window.copied_values"), .more = *why, .refused = false};
        }
    const std::size_t count = data ? data->root()["also"].size() : 0;
    if (count == 0) return {};
    constexpr std::size_t named = 8;
    std::string which;
    for (const auto& one : data->root()["also"].items() | std::views::take(named)) which += (which.empty() ? "" : "\n") + std::string(one.text().value_or(""));
    if (count > named) which += "\n…";
    return {.text = words("window.also", omui::Value{}.set("count", static_cast<double>(count))), .more = std::move(which), .refused = false};
}

Studio::Reply Studio::ask(std::string_view request, bool written, std::function<void(const Reply&)> later) {
    return asked(impl_->current(), request, written, std::move(later));
}

Studio::Reply Studio::ask_as(const openas::Actor& by, std::string_view request) { return asked(impl_->of(by), request, true); }

Studio::Reply Studio::asked(meng::agent::SubjectSession& session, std::string_view request, bool written, std::function<void(const Reply&)> later) {
    // (Held by the answer too: one that comes later — a service's — outlives this call.)
    const auto said = std::make_shared<Reply>();
    said->later = true;
    ++impl_->asking;
    const auto returned = std::make_shared<bool>(false);
    const meng::agent::Reply answered = [said, returned, this, still = std::weak_ptr<int>(impl_->alive), request = std::string(request),
                                         later = std::move(later)](std::string_view record) {
        Reply& out = *said;
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
            if (root["next"]) out.next = root["next"].dump();
        }
        if (kind != "result") return;
        out.done = root["exitCode"].integer().value_or(-1) == 0, out.later = false;
        // One that comes later does what it would have done here, and is told whoever waits for it.
        if (!*returned || still.expired()) return;
        answers(request, out);
        if (later) later(out);
    };
    written ? session.request(request, answered) : session.look(request, answered);
    if (--impl_->asking == 0) impl_->retired.clear();
    *returned = true;
    Reply out = *said;
    if (!out.later) answers(request, out);
    return out;
}

void Studio::answers(std::string_view request, const Reply& out) {
    // A change of a catalog's, or the kernel's own undo (whatever subject it takes back): read again.
    const std::string operation = meng::agent::operation_of(request);
    // Taken elsewhere by the person, the window goes along with no one.
    if (out.done && operation == "workbench.area.switch" && !impl_->along.going() && !following.peek().empty()) following.set("");
    // (The person's own pointer changes nothing they are shown.)
    const bool changing = operation == "undo" || operation == "redo" || (operation != "point" && impl_->changes(operation));
    if (changing) out.done ? tell(told_of(out)) : say(out.text.empty() ? out.code : out.text);
    if (out.done && (changing || operation == "select")) refresh(operation);
}

void Studio::tell(Told what) {
    const bool said = !what.text.empty();
    told.set(std::move(what));
    ++impl_->saying;
    if (said) after(6, [this, mine = impl_->saying] {
        if (impl_->saying == mine) told.set({});
    });
}

Studio::Reply Studio::look(std::string_view request) {
    const auto at = impl_->looks.try_emplace(std::string(request), std::make_shared<Impl::Looked>()).first->second;
    if (at->asking || std::exchange(at->fresh, false)) return at->reply;
    const auto now = std::make_shared<Reply>();
    now->later = true;
    at->asking = true;
    const auto returned = std::make_shared<bool>(false);
    impl_->current().look(request, [now, returned, at, still = std::weak_ptr<int>(impl_->alive), this](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && now->data.empty()) now->data = root["data"].dump();
        if (kind == "error") now->code = root["code"].text().value_or(""), now->text = root["text"].text().value_or("");
        if (kind != "result") return;
        now->done = root["exitCode"].integer().value_or(-1) == 0;
        now->later = false;
        at->reply = *now;
        at->asking = false;
        if (!*returned || still.expired()) return;
        at->fresh = true;
        answered.set(answered.peek() + 1);
    });
    *returned = true;
    if (at->asking && at->reply.data.empty()) at->reply.later = true;
    return at->reply;
}

std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> Studio::picture(std::string_view of, double time, double scale,
                                                                                         std::string_view named, bool* pending) {
    if (pending) *pending = false;
    meng::agent::Subject* subject = impl_->designed(named);
    if (!subject) return std::unexpected(named.empty() ? std::string("no domain here is designed: nothing has a picture") : std::format("no designed subject `{}` here", named));
    if (auto first = missed_picture(of, time)) return first;
    std::optional<mlibs::trace::Span> stage(std::in_place, "studio.picture.state", "mstudio.editors");
    const std::uint64_t now = subject->state_hash() ^ words_state();
    stage.reset();
    (void)settled.get();  // the view reading it reads again when the whole picture can be had
    // One kept for each subject, document and scale (an editor reads it at its size and at the size it is shown at).
    const std::string key = std::format("{}/{}@{}", subject->name(), of, scale);
    auto kept = impl_->pictures.find(key);
    if (kept != impl_->pictures.end() && kept->second.state == now && kept->second.time == time) {
        kept->second.read = ++impl_->reading;
        return kept->second.surface;
    }
    if (const auto size = sizes_only ? said_extent(of, named) : std::nullopt) {
        const auto pixels = [scale](double side) { return std::max(1, static_cast<int>(std::ceil(side * scale))); };
        auto blank = std::make_shared<const mrender::raster::Surface>(pixels(size->width), pixels(size->height));
        impl_->keep_picture(key, {.state = now, .time = time, .scale = scale, .surface = blank, .sharp = false});
        return blank;
    }
    auto drawn = subject->design()->preview({.at = std::string(of), .time = time, .format = std::string(meng::agent::rgba8), .scale = scale});
    if (!drawn) return std::unexpected(std::move(drawn.error()));
    auto surface = surface_of(*drawn, subject->name(), of);
    if (!surface) return surface;
    if (drawn->pending) {
        if (pending) *pending = true;
        impl_->again(settled);
        return surface;
    }
    impl_->keep_picture(key, {.state = now, .time = time, .scale = scale, .surface = *surface, .sharp = drawn->sharp});
    if (drawn->sharp) impl_->settle(settled);
    return surface;
}

namespace {

// Of pictures drawn apart: how long what is asked stands before a picture that takes long is drawn whole; boxes that take
// less are found where they are asked (seconds).
constexpr double whole_within = 1.0 / 15, stands = 0.3, boxes_here = 1.0 / 30;

}  // namespace

void Studio::draws_apart(std::vector<std::string> subjects, std::function<std::unique_ptr<PictureSource>()> make, std::filesystem::path kept) {
    impl_->drawn_apart = std::move(subjects);
    impl_->kept_pictures = kept.empty() ? std::nullopt : std::optional(KeptPictures(std::move(kept)));
    impl_->apart = make ? std::make_unique<PictureThread>(std::move(make), impl_->kept_pictures) : nullptr;
    impl_->viewed.clear();
}

std::pair<bool, bool> Studio::Impl::take_pictures() {
    std::pair<bool, bool> out;
    for (DrawnPicture& one : apart->take()) {
        const auto place = viewed.find(one.asked.view);
        if (place == viewed.end() || place->second.subject != one.asked.subject || place->second.of != one.asked.of) continue;  // shows another by now
        Viewed& view = place->second;
        (one.asked.boxes ? out.second : out.first) = true;
        if (view.asked == one.asked) view.asked.reset();
        if (one.surface && !one.pending && !one.asked.boxes) {
            // Nothing left out of a quick one: a whole one takes as long, by its scale.
            if (!one.asked.quick || !one.sharp) view.whole = {one.drawn_at, one.seconds};
            // A whole one drawn while its document was changed is without its blur: what is asked has not stood yet.
            if (!one.asked.quick && one.sharp) view.since = services->now().count();
            // The next quick one smaller where this took too long, larger where it took no time.
            if (one.asked.quick) view.share = std::clamp(view.share * (one.seconds > moving_within ? std::max(0.5, std::sqrt(moving_within / one.seconds)) : one.seconds < moving_within * 0.7 ? 1.5 : 1.0), least_share, 1.0);
        }
        view.last = std::move(one);
    }
    return out;
}

bool Studio::Impl::drawn_elsewhere(const meng::agent::Subject* subject) const {
    return subject && apart && services && !services->deterministic() && std::ranges::contains(drawn_apart, subject->name());
}

Studio::Impl::Viewed& Studio::Impl::viewed_by(std::string_view view, const meng::agent::Subject& subject, std::string_view of, double time, double scale) {
    Viewed& held = viewed[std::string(view)];
    if (held.subject != subject.name() || held.of != of) {
        if (held.standing) services->cancel(held.standing);
        held = {.subject = std::string(subject.name()), .of = std::string(of)};
    }
    if (const std::uint64_t now = subject.state_hash() ^ words_state(); held.state != now || held.time != time || held.scale != scale)
        held.state = now, held.time = time, held.scale = scale, held.since = services->now().count();
    return held;
}

void Studio::Impl::ask_apart(Viewed& held, PictureAsk next) {
    if (const auto unsaved = workbench->unsaved()) next.saved = unsaved->files == 0 || !unsaved->why.empty();  // (one that cannot be saved is not waited for)
    if (held.asked == next) return;
    held.asked = next;
    apart->ask(std::move(next));
}

bool Studio::Impl::stood(Viewed& held, std::string_view view, omui::Signal<std::uint64_t>& settled) {
    const double left = stands - (services->now().count() - held.since);
    if (left <= 0) return true;
    if (!held.standing)
        held.standing = services->ambient_after(omui::seconds(left + 0.01), [this, settled, name = std::string(view), still = std::weak_ptr<int>(alive)]() mutable {
            if (still.expired()) return;
            if (const auto place = viewed.find(name); place != viewed.end()) place->second.standing = 0;
            settled.set(settled.peek() + 1);
        });
    return false;
}

bool Studio::apart(std::string_view named) const { return impl_->drawn_elsewhere(impl_->designed(named)); }

std::pair<bool, double> Studio::pictured() const {
    std::pair<bool, double> out{true, 0};
    for (const auto& [view, held] : impl_->viewed) {
        if (!held.last || held.last->asked.boxes) continue;
        out.first = out.first && !held.last->pending && !held.last->asked.quick && !held.last->sharp && !held.asked;
        out.second = std::max(out.second, held.last->seconds);
    }
    return out;
}

std::expected<Studio::Shown, std::string> Studio::shown(std::string_view view, std::string_view of, double time, double scale, std::string_view named, bool moving, double rate) {
    const meng::agent::Subject* const subject = impl_->designed(named);
    if (!impl_->drawn_elsewhere(subject)) {
        bool pending = false;
        auto drawn = picture(of, time, scale, named, &pending);
        if (!drawn) return std::unexpected(std::move(drawn.error()));
        return Shown{.surface = std::move(*drawn), .whole = !pending};
    }
    if (auto first = missed_picture(of, time)) return Shown{.surface = std::move(first), .whole = true};
    (void)settled.get();  // the view reading it reads again when another is there
    Impl::Viewed& held = impl_->viewed_by(view, *subject, of, time, scale);
    // Opened again on what it showed: that picture, until it is drawn.
    if (!held.last && !held.asked && impl_->kept_pictures) held.last = impl_->kept_pictures->find({.view = std::string(view), .subject = held.subject, .of = held.of, .time = time, .scale = scale, .state = held.state});
    // What was drawn last is of what is asked, or not; whole, or not.
    const DrawnPicture* const last = held.last ? &*held.last : nullptr;
    const bool same = last && last->asked.saved && last->asked.state == held.state && last->asked.time == time;
    const bool whole = same && !last->pending && (!last->surface || (last->drawn_at == scale && !last->sharp));
    const auto answer = [&]() -> std::expected<Shown, std::string> {
        if (last && !last->surface) return std::unexpected(last->why);
        return Shown{.surface = last ? last->surface : nullptr, .whole = whole};
    };
    if (whole) return answer();
    if (same && last->sharp && !last->asked.quick && !impl_->stood(held, view, settled)) return answer();  // asked again once it has stood
    // Whether a whole one is there in a moment: as the last did at the scale asked (at most by as many pixels more).
    const bool light = held.whole && held.whole->second * std::max(1.0, std::pow(scale / held.whole->first, 2)) <= (moving ? moving_within : whole_within);
    PictureAsk next{.view = std::string(view), .subject = held.subject, .of = held.of, .time = time, .scale = scale, .state = held.state, .rate = moving ? rate : 0};
    if (!light && moving && same) return answer();  // the quick one is there: nothing more until it moves on, or stands
    if (!light && !same) {
        next.quick = true, next.scale = scale * std::max(least_share, std::floor(held.share * 8) / 8);
    } else if (!light && !impl_->stood(held, view, settled)) {
        return answer();  // the quick one is shown, the whole one asked once what is asked has stood
    }
    impl_->ask_apart(held, std::move(next));
    return answer();
}

std::vector<meng::agent::DesignBox> Studio::boxes(std::string_view view, std::string_view of, double time, std::string_view named) {
    meng::agent::Subject* const subject = impl_->designed(named);
    if (!subject) return {};
    const auto here = [&] {
        std::vector<meng::agent::DesignBox> out;
        const auto reply = ask(std::format(R"({{"op":"space","subject":{},"of":{},"time":{}}})", mlibs::quote::json(subject->name()), mlibs::quote::json(of), time));
        const auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "space");
        if (!reply.done || !parsed) return out;
        for (const auto& box : parsed->root()["boxes"].items()) {
            const auto at = box["box"].items();
            if (at.size() != 4) continue;
            const auto property = [&](std::string_view what, std::size_t axis) { return std::string(box[what][axis].text().value_or("")); };
            const std::string address(box["address"].text().value_or(""));
            out.push_back({.address = address, .label = std::string(box["label"].text().value_or(address)),
                           .x = at[0].number().value_or(0), .y = at[1].number().value_or(0), .width = at[2].number().value_or(0), .height = at[3].number().value_or(0),
                           .moves = {property("moves", 0), property("moves", 1)}, .sizes = {property("sizes", 0), property("sizes", 1)}});
        }
        return out;
    };
    if (!impl_->drawn_elsewhere(subject)) return here();
    if (!subject->design()->facets().space) return {};
    (void)boxes_found.get();
    const std::string name = std::format("{}/boxes", view);
    Impl::Viewed& held = impl_->viewed_by(name, *subject, of, time, 1);
    const DrawnPicture* const last = held.last ? &*held.last : nullptr;
    const bool now = last && last->asked.time == time;
    if (now && last->asked.saved && last->asked.state == held.state) return last->boxes;
    if (last && last->why.empty() && last->seconds < boxes_here) return here();
    if (!last || impl_->stood(held, name, boxes_found))
        impl_->ask_apart(held, {.view = name, .subject = held.subject, .of = held.of, .time = time, .scale = 1, .state = held.state, .boxes = true});
    // Meanwhile those of the picture shown: the one before, where it is drawn apart too.
    return now && !impl_->services->device() ? last->boxes : std::vector<meng::agent::DesignBox>{};
}

std::optional<meng::agent::Design::Extent> Studio::said_extent(std::string_view of, std::string_view named) {
    meng::agent::Subject* const subject = impl_->designed(named);
    meng::agent::Design* const design = subject ? subject->design() : nullptr;
    return design ? design->extent(of) : std::nullopt;
}

double Studio::lasts(std::string_view of, std::string_view named) {
    meng::agent::Subject* const subject = impl_->designed(named);
    meng::agent::Design* const design = subject && subject->design() && subject->design()->facets().time ? subject->design() : nullptr;
    const auto timed = design ? design->time(of) : std::expected<meng::agent::DesignTime, std::string>(std::unexpected(std::string()));
    return timed ? timed->duration : 0;
}

std::optional<meng::agent::Design::Extent> Studio::extent(std::string_view of, double time, std::string_view named) {
    if (const auto said = said_extent(of, named)) return said;
    const meng::agent::Subject* const subject = impl_->designed(named);
    if (!subject || impl_->drawn_elsewhere(subject)) return std::nullopt;
    const auto drawn = picture(of, time, 1, named);
    if (!drawn || !*drawn) return std::nullopt;
    return meng::agent::Design::Extent{static_cast<double>((*drawn)->width()), static_cast<double>((*drawn)->height())};
}

mrender::ImageRef Studio::image(std::string_view area, mrender::ImageStore& store, const std::shared_ptr<const mrender::raster::Surface>& picture) {
    auto [place, made] = impl_->images.try_emplace(std::string(area));
    Impl::Shown& shown = place->second;
    if (!made && shown.store == &store && shown.from == picture.get()) return shown.image;
    if (!made && shown.store == &store && store.update(shown.image, picture)) {
        shown.from = picture.get();
        return shown.image;
    }
    // A first picture, or one of another size: an image of its own (the one before let go).
    if (!made && shown.store == &store) store.remove(shown.image);
    shown = {.store = &store, .image = store.add(picture), .from = picture.get()};
    return shown.image;
}

std::string id_of(std::string_view address) {
    // An element id is 1–128 of [A-Za-z0-9_.-] (openmui S-8): '/' becomes '.', anything else outside them '_'.
    std::string out(address);
    for (char& at : out)
        if (at == '/') at = '.';
        else if (!std::isalnum(static_cast<unsigned char>(at)) && at != '_' && at != '.' && at != '-') at = '_';
    return out;
}

}  // namespace mstudio::editors
