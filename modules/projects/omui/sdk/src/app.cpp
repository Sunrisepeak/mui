module omui;

import std;
import mlibs.error;
import mcpplibs.cmdline;
import omui.core;
import omui.view;
import omui.agent;
import omui.generate;
import omui.ui.base;
import omui.ui.window;
import omui.host.headless;
import mlibs.trace;
import mlibs.compose;
import mlibs.image;
import mrender.raster;
import mlibs.i18n;
import mlibs.i18n.cldr;
import mcpplibs.os;
import :app;
import :build_profile;
import :agent_guide;
import :shown;
import :host;  // what this platform's run carries (hosting::runs_headless, frames_window)

namespace omui {

namespace cmdline = mcpplibs::cmdline;  // names this file uses unqualified, from their owner
using mlibs::log::set_log_filter;
using mlibs::log::error;
using mlibs::log::warn;
}

namespace omui {

std::string_view application_build_profile() noexcept { return build::profile; }

std::expected<AgentPolicy, Failure> application_agent_policy(const AppSpec& app, std::optional<AgentMode> startup_mode) {
    auto cap = parse_cap(app.agent);
    if (!cap) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, std::format("AppSpec::agent `{}` is not a cap (none, read, reversible, irreversible, external)", app.agent)});
    auto policy = agent_policy_for_profile(application_build_profile(), startup_mode.value_or(app.agent_mode));
    policy.cap = *cap;
    policy.input = app.agent_input;
    policy.developer = app.agent_developer;
    policy.user = app.agent_user;
    return policy;
}

namespace {

// The switches without a value, the ones a page's address can give as well as a command line.
constexpr std::array<std::string_view, 14> flags{"terminal",        "headless",         "serve",       "static-look", "no-agent",
                                                 "agent-input",     "no-agent-input",   "no-agent-player", "no-accessibility",
                                                 "dark",            "gpu",              "cpu",         "reduce-transparency", "no-devices"};

// What those switches say, `given` telling each of them.
RunOptions switched(const auto& given) {
    RunOptions o;
    o.headless = given("headless");
    o.terminal = given("terminal") && !o.headless;
    if (given("serve")) o.serve = o.headless = true;
    o.agent = !given("no-agent");
    if (given("agent-input")) o.agent_input = true;
    if (given("no-agent-input")) o.agent_input = false;
    o.no_agent_player = given("no-agent-player");
    o.accessibility = !given("no-accessibility");
    o.devices = !given("no-devices");
    o.dark = given("dark");
    if (given("gpu")) o.gpu = true;
    if (given("cpu")) o.gpu = false;
    o.reduce_transparency = given("reduce-transparency");
    o.static_look = given("static-look");
    if (o.serve) o.level = 3;
    return o;
}

}  // namespace

void RunOptions::declare(cmdline::App& app) {
    using cmdline::Option;
    (void)app
        .option(Option("terminal").help("in this terminal: the same view in character cells, its keys and mouse"))
        .option(Option("headless").help("no window: drawn offscreen, operated through the agent protocol"))
        .option(Option("serve").help("headless, and kept running for agents (level h3)"))
        .option(Option("frames").takes_value().value_name("N").help("run N frames, then end"))
        .option(Option("png").takes_value().value_name("FILE").help("the last frame as a PNG (in a window: the frame on screen, with --frames)"))
        .option(Option("level").takes_value().value_name("hN").help("how much a headless run keeps: h0, h1, h2 or h3"))
        .option(Option("agent-dir").takes_value().value_name("DIR").help("where the agent endpoint says where it is"))
        .option(Option("agent-name").takes_value().value_name("NAME").help("the endpoint's name (default: the application's id)"))
        .option(Option("agent-mode").takes_value().value_name("MODE").help("how far agents may go: automatic, development or dual-user"))
        .option(Option("agent-guide").takes_value().value_name("DIR").help("write what an agent needs to operate it into DIR, then end"))
        .option(Option("static-html").takes_value().value_name("FILE").help("write its first screen as static HTML (its semantic tree projected, D-236) into FILE, then end"))
        .option(Option("static-look").help("with --static-html: each element with the look the frame gave its node (UI5)"))
        .option(Option("no-agent").help("no agent endpoint"))
        .option(Option("agent-input").help("agents may send input events (default: the application's)"))
        .option(Option("no-agent-input").help("agents may not send input events"))
        .option(Option("no-agent-player").help("no agent joins as a player"))
        .option(Option("no-accessibility").help("no accessibility bridge"))
        .option(Option("no-devices").help("take no input from the system's devices: a window under test"))
        .option(Option("dark").help("the dark theme"))
        .option(Option("gpu").help("draw on the GPU"))
        .option(Option("cpu").help("draw on the CPU"))
        .option(Option("reduce-transparency").help("solid surfaces where styles would be translucent"))
        .option(Option("size").takes_value().value_name("WxH").help("the window's size, e.g. 800x600"))
        .option(Option("position").takes_value().value_name("X,Y").help("where the window opens, in the screen's coordinates (default: where the system places it)"))
        .option(Option("debug").takes_value().value_name("LIST").help("overlays: bounds, repaints, inspector, hud"))
        .option(Option("log").takes_value().value_name("FILTER").help("log levels per category: layout=debug,*=info (also OMUI_LOG)"))
        .option(Option("profile").takes_value().value_name("FILE").help("record a trace of the run (Chrome / Perfetto JSON)"))
        .option(Option("lang").takes_value().value_name("TAGS").help("the person's languages, best first: zh-CN,en"))
        .option(Option("window").takes_value().value_name("MODE").help("who draws the window's frame: native, framework or switchable"))
        .option(Option("replay").takes_value().value_name("FILE").help("play a recording (ui.record) headless, then check it ends as it did"))
        .option(Option("present-to").takes_value().value_name("SOCKET").help("drawn in a host's window (omui dev): its frames sent to SOCKET, its input from there"));
}

std::expected<RunOptions, Failure> RunOptions::from(const cmdline::ParsedArgs& parsed) {
    RunOptions o = switched([&](std::string_view name) { return parsed.is_flag_set(name); });
    if (auto v = parsed.value("agent-mode")) {
        const auto mode = parse_agent_mode(*v);
        if (!mode) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--agent-mode is automatic, development or dual-user"});
        o.agent_mode = *mode;
    }
    if (auto v = parsed.value("frames")) {
        int count = 0;
        if (std::from_chars(v->data(), v->data() + v->size(), count).ec != std::errc{} || count < 1) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--frames takes a positive number"});
        o.frames = count;
    }
    if (auto v = parsed.value("png")) o.png = std::filesystem::path(*v);
    if (auto v = parsed.value("level")) {
        if (v->size() != 2 || (*v)[0] != 'h' || (*v)[1] < '0' || (*v)[1] > '3') return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--level is h0, h1, h2 or h3"});
        o.level = (*v)[1] - '0';
    }
    if (auto v = parsed.value("agent-dir")) o.agent_dir = std::filesystem::path(*v);
    if (auto v = parsed.value("agent-name")) {
        if (v->empty()) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--agent-name takes a name"});
        o.agent_name = *v;
    }
    if (auto v = parsed.value("window")) {
        if (*v != "native" && *v != "framework" && *v != "switchable") return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--window is native, framework or switchable"});
        o.window = *v;
    }
    if (auto v = parsed.value("size")) {
        float width = 0, height = 0;
        const auto by = v->find('x');
        if (by == std::string::npos || std::from_chars(v->data(), v->data() + by, width).ec != std::errc{} ||
            std::from_chars(v->data() + by + 1, v->data() + v->size(), height).ec != std::errc{} || width <= 0 || height <= 0)
            return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--size is WxH, e.g. 800x600"});
        o.size = Size{width, height};
    }
    if (auto v = parsed.value("position")) {
        std::array<int, 2> at{};
        const auto comma = v->find(',');
        if (comma == std::string::npos || std::from_chars(v->data(), v->data() + comma, at[0]).ec != std::errc{} ||
            std::from_chars(v->data() + comma + 1, v->data() + v->size(), at[1]).ec != std::errc{})
            return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "--position is X,Y, e.g. 60,1074"});
        o.position = at;
    }
    if (auto v = parsed.value("debug")) {
        for (auto part : *v | std::views::split(',')) {
            const std::string_view item(part.begin(), part.end());
            if (item == "bounds") o.debug.bounds = true;
            else if (item == "repaints") o.debug.repaints = true;
            else if (item == "inspector") o.debug.inspector = true;
            else if (item == "hud") o.debug.hud = true;
            else return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, std::format("--debug: no overlay `{}` (bounds, repaints, inspector, hud)", item)});
        }
        o.debug.slow_frame_ms = 1000.0 / 60.0;
    }
    if (auto v = parsed.value("log")) o.log = *v;
    if (auto v = parsed.value("lang")) {
        for (auto part : *v | std::views::split(',')) {
            const std::string_view item(part.begin(), part.end());
            if (!mlibs::i18n::Locale::parse(item)) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, std::format("--lang: `{}` is not a language tag (zh-CN, en)", item)});
            o.languages.emplace_back(item);
        }
    }
    if (auto v = parsed.value("agent-guide")) {
        o.agent_guide = std::filesystem::path(*v);
        o.headless = true;
    }
    if (auto v = parsed.value("static-html")) {
        o.static_html = std::filesystem::path(*v);
        o.headless = true;
    }
    if (auto v = parsed.value("profile")) o.profile = std::filesystem::path(*v);
    if (auto v = parsed.value("replay")) {
        o.replay = std::filesystem::path(*v);
        o.headless = true;
    }
    if (auto v = parsed.value("present-to")) {
        o.present_to = mcpplibs::os::fs::from_utf8(*v);
        o.headless = true;
    }
    if (o.serve) o.level = 3;
    return o;
}

std::expected<RunOptions, Failure> RunOptions::parse(std::span<const std::string_view> args) {
    cmdline::App app{"application"};
    declare(app);
    std::vector<std::string> argv{"application"};
    for (const std::string_view arg : args) argv.emplace_back(arg);
    auto parsed = app.parse_from(std::span<const std::string>(argv));
    if (!parsed) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, parsed.error().message});
    return from(*parsed);
}

std::vector<std::string> shown_switches() { return hosting::host_switches(); }

std::expected<RunOptions, int> page_switches(std::span<const std::string> switches, std::span<const std::string_view> more,
                                             std::vector<std::string_view>& given) {
    for (const std::string& word : switches) {
        if (std::ranges::contains(flags, word) || std::ranges::contains(more, word)) continue;
        std::string read;
        for (const std::string_view name : flags) read += std::format(" {}", name);
        for (const std::string_view name : more) read += std::format(" {}", name);
        const bool help = word == "help";
        std::println(help ? std::cout : std::cerr, "{}this page's switches, each in its address (#/dark):{}",
                     help ? std::string() : std::format("unknown switch `{}`; ", word), read);
        return std::unexpected(help ? 0 : 2);
    }
    for (const std::string_view name : more)
        if (std::ranges::contains(switches, name)) given.push_back(name);
    return switched([&](std::string_view name) { return std::ranges::contains(switches, name); });
}

namespace {

// CLDR's packs, the application's catalogs, and the person's languages:
// --lang, else what the host or the system says.
void languages_of(const AppSpec& app, const RunOptions& o, std::vector<std::string> host) {
    Languages& l = languages();
    l.edit([](mlibs::i18n::Library& lib) { mlibs::i18n::cldr::add_to(lib); });
    if (auto source = mlibs::i18n::Locale::parse(app.source_language)) l.set_fallback(*source);
    auto add = [&](std::string_view tag, std::string_view text, std::string_view file) {
        auto locale = mlibs::i18n::Locale::parse(tag);
        if (!locale) {
            warn("{}: `{}` is not a language tag", file, tag);
            return;
        }
        if (auto r = l.add_messages(*locale, text, file); !r)
            for (const auto& d : r.error()) warn("{}", d.text());
    };
    for (const auto& [tag, text] : app.catalogs) add(tag, text, std::format("{}.messages.xdef.json", tag));
    if (!app.messages.empty()) {
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(app.messages, ec)) {
            const std::string name = utf8(e.path().filename());
            constexpr std::string_view suffix = ".messages.xdef.json";
            if (!name.ends_with(suffix)) continue;
            auto text = mcpplibs::os::fs::read(e.path());
            if (!text) {
                warn("{}: {}", utf8(e.path()), text.error().message());
                continue;
            }
            add(std::string_view(name).substr(0, name.size() - suffix.size()), *text, utf8(e.path()));
        }
    }
    std::vector<mlibs::i18n::Locale> requested;
    for (const auto& t : o.languages.empty() ? host : o.languages)
        if (auto loc = mlibs::i18n::Locale::parse(t)) requested.push_back(*loc);
    if (o.languages.empty() && requested.empty()) requested = system_locales();
    l.request(std::move(requested));
}

// Each application startup owns its policy and grants. An endpoint may
// already exist; its Protocol binds this instance lazily at first request.
std::shared_ptr<AgentAccess> agent_access_of(const AppSpec& app, const RunOptions& options) {
    auto policy = application_agent_policy(app, options.agent_mode);
    if (!policy) { error("{}", policy.error()); return {}; }
    policy->enabled &= options.agent;
    if (!options.agent) policy->source += ";startup:no-agent";
    auto access = std::make_shared<AgentAccess>();
    access->set_policy(std::move(*policy));
    for (const std::string& text : app.grants) {
        auto grant = openas::parse_grant(text);
        if (!grant) {
            error("AppSpec::grants `{}` is not a grant (actor=effect[@scope,…], openas §5.5)", text);
            return {};
        }
        access->give(std::move(*grant));
    }
    return access;
}

// Who draws the window's frame: --window; else, with a bar, the system where there are no window buttons to draw
// (headless, a page, a terminal); else the application's choice, a bar's own frame where it says none.
std::string window_mode(const AppSpec& app, const RunOptions& o) {
    if (!o.window.empty()) return o.window;
    if (app.bar && (o.headless || o.terminal || !hosting::frames_window)) return "native";
    if (!app.window.empty()) return app.window;
    return app.bar ? "framework" : "native";
}

// The bar as the first row, where no frame is drawn (a page, a terminal): the slot "window" above the view, the
// nodes where the frame has them.
void mount_bar(Runtime& rt, const AppSpec& app) {
    const WindowFrameProps fallback;
    const double height = app.frame.title_bar.is_set() ? untracked([&] { return app.frame.title_bar.source().current(); }).as_double(fallback.title_bar) : fallback.title_bar;
    rt.mount_beneath("window", column({}, {window_bar(app.bar(), height, 0)}));
    rt.set_slot_insets("main", Insets{static_cast<float>(height), 0, 0, 0});
}

// The framework's frame around the application, when it may show (D-75), and the application's bar in it. A page is its
// own window: no frame there (hosting::frames_window), its bar the first row.
std::unique_ptr<FramedWindow> frame_of(Runtime& rt, const AppSpec& app, std::string_view mode) {
    if constexpr (!hosting::frames_window) {
        if (app.bar) mount_bar(rt, app);
        return nullptr;
    } else {
        if (mode == "native" && !app.bar) return nullptr;
        WindowFrameOptions f = app.frame;
        if (!f.title.is_set()) f.title = app.title;
        if (app.bar) return std::make_unique<FramedWindow>(rt, std::move(f), app.bar());
        return std::make_unique<FramedWindow>(rt, std::move(f));
    }
}

// A headless run's window (a frame drawn as it would be on a desktop, for
// pictures and agents): its operations change its state, nothing else.
struct HeadlessWindow final : WindowHost {
    bool framework = true;
    bool framework_drawn() const noexcept override { return framework; }
    void minimize() override { window().set_state(WindowState::minimized); }
    void toggle_maximize() override {
        window().set_state(window().state() == WindowState::maximized ? WindowState::normal : WindowState::maximized);
    }
    void set_fullscreen(bool on) override { window().set_state(on ? WindowState::fullscreen : WindowState::normal); }
    void request_close() override { window().set_closing(true); }
    bool pass_through(bool) override { return false; }
    bool set_framework_drawn(bool on) override {
        framework = on;
        return true;
    }
};

// AppSpec::teardown, when it goes out of scope: declared after the host, so
// before the runtime goes.
struct TearDown {
    AppSpec* app = nullptr;
    Runtime* rt = nullptr;
    TearDown(AppSpec& a, Runtime& r) : app(&a), rt(&r) {}
    TearDown(const TearDown&) = delete;
    TearDown& operator=(const TearDown&) = delete;
    ~TearDown() {
        if (app && app->teardown) app->teardown(*rt);
    }
};

// What is kept while the application runs: its background jobs (job.*, W8) and its
// generation (generate.*), when it has one — the generation goes first.
struct JobsEnd {
    void (*end)(agent::JobBroker* jobs) noexcept = nullptr;
    void operator()(agent::JobBroker* jobs) const noexcept {
        if (jobs) end(jobs);
    }
};

struct GenerationEnd {
    const generate::GenerationService* service = nullptr;
    void operator()(generate::Generation* generation) const noexcept {
        if (generation) service->destroy(generation);
    }
};

struct Prepared {
    std::unique_ptr<agent::JobBroker, JobsEnd> jobs;  // the agent surface's (agent::endpoint_slot, page_slot); none without it
    std::unique_ptr<generate::Generation, GenerationEnd> generation;  // the generation capability's (generate::generation_slot)
};

// What the application reads before it has anything to show (`AppSpec::opens`). False: it said why, and the run is over.
bool opened(const AppSpec& app) {
    if (!app.opens) return true;
    const mlibs::trace::Span span("start.opens", "app");
    const auto read = app.opens();
    if (!read && !read.error().empty()) error("{}", read.error());
    return read.has_value();
}

Prepared prepare(Runtime& rt, AppSpec& app, const std::shared_ptr<AgentAccess>& access) {
    // An application with a dark theme of its own follows the person's preference (until its setup or a script
    // sets a theme outright).
    if (app.dark_theme)
        rt.set_theme_by_preference([light = app.theme, dark = *app.dark_theme](bool preferred) { return preferred ? dark : light; });
    rt.set_agent_access(access);
    rt.set_agent_players(app.agent_players);
    for (VerbSpec& v : app.verbs)
        if (auto r = rt.verbs().add(std::move(v.desc), std::move(v.fn)); !r) warn("verb not added: {}", r.error());
    for (TaskDesc& task : app.tasks)
        if (auto added = rt.verbs().add_task(std::move(task)); !added) warn("task not added: {}", added.error());
    if (app.setup) app.setup(rt);
    if (app.view) rt.mount("main", app.view());
    Prepared kept;
    // Background jobs are the agent surface's: a program built without it has none (job.* is refused as unknown).
    if (const agent::EndpointService* surface = mlibs::compose::process().get(agent::endpoint_slot))
        kept.jobs = std::unique_ptr<agent::JobBroker, JobsEnd>(surface->jobs(rt), JobsEnd{surface->end_jobs});
    else if (const agent::PageService* page = mlibs::compose::process().get(agent::page_slot))
        kept.jobs = std::unique_ptr<agent::JobBroker, JobsEnd>(page->jobs(rt), JobsEnd{page->end_jobs});
    if (app.generation) {
        // Runtime generation is a capability a program is built with: without it the application runs, and says once
        // what it lacks and how to have it.
        if (const generate::GenerationService* service = mlibs::compose::process().get(generate::generation_slot)) {
            if (!app.generation->jobs) app.generation->jobs = kept.jobs.get();
            kept.generation = std::unique_ptr<generate::Generation, GenerationEnd>(service->make(rt, std::move(*app.generation)), GenerationEnd{service});
        } else {
            warn("generation is not served: {}", mlibs::compose::process().missing(generate::generation_slot.info).message);
        }
    }
    return kept;
}

// A recording (the protocol's `record`, W12) played again: each frame at its
// time with its input, then — what runs beside the runtime done, at the last
// frame's time — the tree and the pixels hashed as the recording's were.
int replay(Headless& host, const AppSpec& app, const std::filesystem::path& file) {
    std::optional<Value> recording;
    if (const auto text = mcpplibs::os::fs::read(file))
        if (auto parsed = parse_json(*text)) recording = std::move(*parsed);
    // A recording is an answer's data, or the scenario itself.
    if (recording && recording->get("data")) recording = Value(*recording->get("data"));
    if (!recording || !recording->get("frames") || !recording->get("frames")->list()) {
        error("{}: not a recording (omui agent call … '{{\"op\":\"record\"}}')", utf8(file));
        return 2;
    }
    // The hashes a replay ends on are the agent surface's (agent::endpoint_slot).
    const agent::EndpointService* surface = mlibs::compose::process().get(agent::endpoint_slot);
    if (!surface) {
        error("--replay: {}", mlibs::compose::process().missing(agent::endpoint_slot.info).message);
        return 2;
    }
    const Value& scenario = *recording;
    double last = 0;
    std::size_t frames = 0;
    for (const Value& frame : *scenario.get("frames")->list()) {
        std::vector<InputEvent> events;
        if (const Value* list = frame.get("events"); list && list->list())
            for (const Value& event : *list->list())
                if (auto parsed = event_from_value(event)) events.push_back(std::move(*parsed));
        last = frame.get("t") ? frame.get("t")->as_double() : last;
        (void)host.step(std::move(events), seconds(last));
        ++frames;
    }
    for (int i = 0; app.ready && !app.ready() && i < 10000; ++i) {
        (void)host.step({}, seconds(last));  // what runs beside it finishes; the time stays the last frame's
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    Value report;
    report.set("command", "replay").set("frames", static_cast<double>(frames));
    const Value* expect = scenario.get("expect");
    bool same = true;
    const std::string tree = surface->tree_hash(host.tree());
    if (const Value* expected = expect ? expect->get("tree") : nullptr) {
        report.set("tree", Value{}.set("expected", *expected).set("got", tree).set("same", expected->as_string() == tree));
        same = same && expected->as_string() == tree;
    }
    if (const Value* expected = expect ? expect->get("pixels") : nullptr) {
        std::string got;
        const mrender::raster::Surface& shown = host.pixels();
        const mlibs::image::View view{reinterpret_cast<const std::uint8_t*>(shown.row(0)), shown.width(), shown.height(), shown.width() * 4,
                                      mlibs::image::Alpha::premultiplied};
        const agent::CaptureService* captures = agent::captures();  // installed with the surface (agent::install)
        if (!captures) {
            got = mlibs::compose::process().missing(agent::captures_slot.info).message;
        } else if (auto png = captures->png(view)) {
            auto pixels = captures->pixels_hash(*png);
            got = pixels ? *pixels : pixels.error().text();
        } else {
            got = png.error();
        }
        const bool equal = expected->as_string() == got;
        report.set("pixels", Value{}.set("expected", *expected).set("got", got).set("same", equal));
        same = same && equal;
    }
    report.set("ok", same);
    std::println(std::cout, "{}", report.json());
    return same ? 0 : 1;
}

// Drawn in a host's window (W16, D-154): each frame's display list sent to the host, its person's
// input and its window's size taken from it, on the wall clock, until the host goes.
int present(Headless& host, const std::filesystem::path& socket) {
    auto connected = mcpplibs::os::ipc::connection::connect(socket.parent_path(), utf8(socket.filename()));
    if (!connected) {
        error("no host at {}: {}", utf8(socket), connected.error().message());
        return 1;
    }
    Presenter presenter(host.runtime(), std::move(*connected));
    const auto started = std::chrono::steady_clock::now();
    while (!mcpplibs::os::interrupt::requested()) {
        if (const auto size = presenter.resized()) host.runtime().resize(size->first, size->second);
        const seconds now{std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count()};
        const FrameOutput frame = host.step(presenter.input(), now);
        if (!presenter.send(frame)) break;  // the host is gone
        (void)mcpplibs::os::interrupt::wait(std::chrono::milliseconds(frame.animating ? 8 : 16));
    }
    return 0;
}

int headless(AppSpec app, const RunOptions& o, const std::shared_ptr<AgentAccess>& access) {
    HeadlessOptions h;
    h.level = static_cast<HeadlessLevel>(std::clamp(o.level, 0, 3));
    if (!o.agent && h.level == HeadlessLevel::session) h.level = HeadlessLevel::pixels;
    h.size = o.size.value_or(app.size);
    h.theme = app.theme;
    h.app = app.id;
    h.endpoint_directory = o.agent_dir;
    h.agent_input = o.agent_input.value_or(app.agent_input);
    h.endpoint_name = o.agent_name;
    Headless host(h);
    // Its endpoint is found from here on; what an agent asks before the application is ready waits for it.
    host.hold_requests(static_cast<bool>(app.ready));
    host.runtime().set_debug(o.debug);
    host.runtime().set_reduce_transparency(o.reduce_transparency);
    const std::string mode = window_mode(app, o);
    HeadlessWindow shown;
    shown.framework = mode == "framework";
    const bool windowed = mode != "native" || app.bar;  // a bar's buttons and verbs have a window to speak to
    if (windowed) window().attach(&shown, host.runtime().verbs());
    struct Detach {
        bool attached;
        ~Detach() {
            if (attached) window().detach();
        }
    } detach{windowed};
    if (!opened(app)) return 1;
    const auto prepared = prepare(host.runtime(), app, access);
    const auto framed = frame_of(host.runtime(), app, mode);
    const TearDown teardown(app, host.runtime());  // first to go: the application sees its window as it was
    if (!o.replay.empty() || o.frames) host.hold_requests(false);  // a run of given frames is as it was told
    if (!o.replay.empty()) return replay(host, app, o.replay);
    if (o.frames) {
        for (int i = 0; i < *o.frames; ++i) host.step();
    } else {
        host.settle();
        // What runs beside the runtime (scripts) finishes, then the frames settle again.
        for (int i = 0; app.ready && !app.ready() && i < 10000; ++i) {
            host.step();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        host.settle();
        host.hold_requests(false);
    }
    if (!o.present_to.empty()) return present(host, o.present_to);
    if (o.serve) {
        if (!host.endpoint()) {
            error("the agent endpoint did not start");
            return 1;
        }
        std::println(std::cout, "{} serves openmui.tree@0.1 as `{}` in {} (Ctrl-C ends it)", app.id, host.endpoint()->name(),
                     utf8(host.endpoint()->directory()));
        std::cout.flush();
        // Frames at 60 Hz of virtual time, a frame per few milliseconds of
        // wall time: agents' waits see animations finish quickly and exactly.
        while (!mcpplibs::os::interrupt::requested()) {
            host.step();
            (void)mcpplibs::os::interrupt::wait(std::chrono::milliseconds(4));
        }
    }
    if (!o.static_html.empty()) {
        // What a reader without JavaScript, or a search engine, reads before the program runs: the first screen's
        // semantic tree as HTML, in the person's first language (omui.semantic:html; the page's program takes each
        // element over by its id).
        const std::string lang = o.languages.empty() ? std::string() : o.languages.front();
        if (o.static_look) {
            // Its look is read from what the frame drew: one that leaves nothing out for being out of sight.
            host.runtime().set_draws_unseen(true);
            host.step();
        }
        const omui::semantic::Snapshot snapshot = host.tree().snapshot();
        omui::semantic::Look look;
        if (o.static_look && host.runtime().theme_follows_preference()) {
            // A theme that follows the person's preference: the frame read light and read dark, one look of both.
            const bool preferred = host.runtime().dark_preferred();
            const auto read = [&](bool dark) {
                host.runtime().set_dark_preferred(dark);
                host.settle();
                return omui::semantic::html_look(host.runtime(), snapshot);
            };
            omui::semantic::Look light = read(false);
            look = omui::semantic::by_schemes(std::move(light), read(true));
            host.runtime().set_dark_preferred(preferred);
            host.settle();
        } else if (o.static_look) {
            look = omui::semantic::html_look(host.runtime(), snapshot);
        }
        std::string html = omui::semantic::static_html(snapshot, {.lang = lang, .look = o.static_look ? &look : nullptr});
        // With a look: its sheet first, the page's to put in its head (the Web package does; dist-toy's adopt_document).
        if (o.static_look) html = std::format("<style data-omui=\"look\">{}</style>\n{}", omui::semantic::look_sheet(look), html);
        if (auto w = mcpplibs::os::fs::write_atomic(o.static_html, html); !w) {
            error("{}: {}", utf8(o.static_html), w.error().message());
            return 1;
        }
        std::println(std::cout, "{{\"command\": \"static-html\", \"ok\": true, \"file\": \"{}\", \"bytes\": {}}}", utf8(o.static_html), html.size());
    }
    if (!o.agent_guide.empty()) {
        // What an agent needs, from the application as it is mounted.
        const Value snapshot = host.tree().snapshot().to_value();
        if (auto r = write_agent_guide(agent_guide(app, host.runtime(), snapshot), o.agent_guide); !r) {
            error("{}", r.error());
            return 1;
        }
        std::println(std::cout, "{{\"command\": \"agent-guide\", \"ok\": true, \"dir\": \"{}\"}}", utf8(o.agent_guide));
    }
    if (!o.png.empty()) {
        if (auto r = host.save_png(o.png); !r) {
            error("{}: {}", utf8(o.png), r.error());
            return 1;
        }
    }
    return 0;
}

}  // namespace

int run(AppSpec given, const RunOptions& o) {
    // A page's loop leaves main by unwinding its stack (omui.host.web's Web::run), and native wasm exceptions run every
    // destructor on the way: the application is held off the stack, and on a page never destroyed.
    auto held = std::make_unique<AppSpec>(std::move(given));
    AppSpec& app = *held;
    if constexpr (mcpplibs::os::is_emscripten) (void)held.release();
    // What this program was built with, installed before any host is made — a window, the page, or none (the
    // generated unit: build.mcpp; a second run in one process installs nothing more).
    hosting::install_services();
    register_primitives();  // by name: what its documents, scripts and agents name (omui.view holds none until asked)
    if (o.no_agent_player) app.agent_players = false;  // the person's word for this run
    if (app.components) app.components();
    if constexpr (hosting::frames_window) register_window_components();
    if (const std::string mode = window_mode(app, o); mode != "native" && mode != "framework" && mode != "switchable") {
        error("AppSpec::window `{}` is native, framework or switchable", mode);
        return 2;
    }
    // Log levels: OMUI_LOG, then --log.
    for (const std::string& filter : {mcpplibs::os::env::get("OMUI_LOG").value_or(std::string{}), o.log})
        if (!filter.empty())
            if (auto r = set_log_filter(filter); !r) warn("log filter `{}`: {}", filter, r.error());
    if (!o.profile.empty()) mlibs::trace::start();
    struct Profile {
        const std::filesystem::path& file;
        ~Profile() {
            if (file.empty()) return;
            const mlibs::trace::Trace t = mlibs::trace::stop();
            if (auto w = mcpplibs::os::fs::write_atomic(file, t.chrome_json()); !w) error("{}: {}", utf8(file), w.error().message());
            else std::print(std::cerr, "{}", t.table());
        }
    } profile{o.profile};
    languages_of(app, o, o.headless ? std::vector<std::string>{} : hosting::host_locales());
    // --dark: its dark theme outright (the default one where it has none), following nothing.
    if (o.dark) app.theme = std::exchange(app.dark_theme, std::nullopt).value_or(Theme::dark_theme());
    auto access = agent_access_of(app, o);
    if (!access) return 2;
    if (o.headless) {
        // A page is shown in its page (hosting::runs_headless): what a headless run writes and serves is a program's
        // on its own.
        if constexpr (hosting::runs_headless) {
            return headless(std::move(app), o, access);
        } else {
            error("--headless, --serve, --static-html, --agent-guide, --png, --replay and --present-to run where the program runs on its own, "
                  "not in a page: run it natively (mcpp run -- --headless …)");
            return 2;
        }
    }
    // In this terminal's character cells (omui.host.terminal): the same view, prepared as a window's is.
    if (o.terminal)
        return hosting::terminal(app, o, [&](Runtime& rt) -> std::shared_ptr<void> {
            struct Kept {
                Prepared prepared;
                TearDown teardown;  // declared last: it goes first
                Kept(AppSpec& a, Runtime& r, Prepared p) : prepared(std::move(p)), teardown(a, r) {}
            };
            if (!opened(app)) return nullptr;
            auto prepared = prepare(rt, app, access);
            if (app.bar) mount_bar(rt, app);
            return std::make_shared<Kept>(app, rt, std::move(prepared));
        });
    // A window on the desktop, the page's canvas on the Web (src/host/<where>/shown.cpp).
    const std::string mode = window_mode(app, o);
    RunOptions resolved = o;  // the host reads who draws the frame from it
    resolved.window = mode;
    return hosting::shown(app, resolved, [&](Runtime& rt) -> std::shared_ptr<void> {
        if (!opened(app)) return nullptr;
        auto prepared = prepare(rt, app, access);
        // Other actors at work, over the application (D-160): where agents can reach it at all (its agent surface).
        if (app.agent_presence && prepared.jobs) {
            Element presence = agent_presence({.id = "presence"});
            rt.set_slot_presented(agent_presence_slot, false);  // who is at work, never the design: its own motion
            rt.mount(agent_presence_slot, std::move(presence));
        }
        // Kept as long as the window: the frame, the tasks and generation, and the teardown before them.
        struct Kept {
            std::unique_ptr<FramedWindow> frame;
            Prepared                      prepared;
            TearDown                      teardown;  // declared last: it goes first
            Kept(AppSpec& a, Runtime& r, std::unique_ptr<FramedWindow> f, Prepared p) : frame(std::move(f)), prepared(std::move(p)), teardown(a, r) {}
        };
        return std::make_shared<Kept>(app, rt, frame_of(rt, app, mode), std::move(prepared));
    });
}

std::expected<CommandLine, int> command_line(cmdline::App line, int argc, char** argv) {
    RunOptions::declare(line);
    auto parsed = line.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return std::unexpected(0);  // --help, --version: said
        std::println(std::cerr, "{}", parsed.error().message);
        return std::unexpected(2);
    }
    auto options = RunOptions::from(*parsed);
    if (!options) {
        std::println(std::cerr, "{}", options.error());
        return std::unexpected(2);
    }
    return CommandLine{std::move(*parsed), std::move(*options)};
}

std::vector<std::string> capabilities() {
    hosting::install_services();
    // A capability by the slot its provider is installed at (the manifest's installs, feature by feature).
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 7> named{{{"mlibs.text.shaper", "shaping"},
                                                                                           {"omui.host.terminal.show", "terminal"},
                                                                                           {"omui.agent.endpoint", "agent"},
                                                                                           {"omui.agent.page", "agent"},
                                                                                           {"omui.sdk.generation", "generate"},
                                                                                           {"omui.host.sdl3.gpu", "gpu"},
                                                                                           {"omui.accessibility.service", "accessibility-bridge"}}};
    std::vector<std::string> out;
    for (const mlibs::compose::Described& slot : mlibs::compose::process().describe()) {
        if (slot.providers.empty()) continue;
        if (const auto found = std::ranges::find(named, slot.slot, &std::pair<std::string_view, std::string_view>::first); found != named.end())
            out.emplace_back(found->second);
    }
    std::ranges::sort(out);
    return out;
}

std::string shown_document() { return hosting::host_document(); }
std::string shown_document(std::string_view id) { return hosting::host_document(id); }
std::string shown_link(std::string_view relation) { return hosting::host_link(relation); }
void shown_file(std::string_view address, std::function<void(std::expected<std::string, std::string>)> done) { hosting::host_file(address, std::move(done)); }

int run(AppSpec app, int argc, char** argv) {
    // A page has no command line to parse: its switches come from its address, and it links no parser.
    if constexpr (mcpplibs::os::is_emscripten) {
        std::vector<std::string_view> given;
        auto options = page_switches(shown_switches(), {}, given);
        if (!options) return options.error();
        return run(std::move(app), *options);
    } else {
        auto command = command_line(cmdline::App(app.id.empty() ? std::string("application") : app.id).description(app.title), argc, argv);
        if (!command) return command.error();
        return run(std::move(app), command->options);
    }
}

}  // namespace omui
