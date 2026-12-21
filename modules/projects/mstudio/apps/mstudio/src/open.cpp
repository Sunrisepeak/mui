// mstudio open — Meng Studio's workbench on a project (cli.cppm): hanim's documents as a built-in domain plugin, the
// project's layout or a first one (the outline beside the preview), the window of mstudio.editors.
module mstudio.cli;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import meng.agent;
import mstudio.editors;
import omui;
import omui.ui.canvas.design;
import hanim.studio;
import hanim.timeline.tool;
import hanim.machine.tool;
import hanim.rig.tool;
import mstudio.assets;
import mstudio.vector;
import mstudio.plugin.cts;
import meng.runtime.world;
import meng.matter.lab;

namespace mstudio::cli {

namespace {

// hanim's documents as a built-in domain plugin: what the workbench's editors open.
struct AnimationDomain final : Plugin {
    hanim::studio::Documents documents;
    hanim::timeline::tool::Timelines timelines;  // the project's timelines, designed (`timeline`)
    hanim::machine::tool::Machines machines;     // the project's state machines, designed (`machine`)
    hanim::rig::tool::Rigs rigs;                 // the project's two-dimensional rigs, designed (`rig`)
    explicit AnimationDomain(const std::filesystem::path& directory) : documents(directory), timelines(directory), machines(directory), rigs(directory) {
        documents.write_behind(true);  // a window's frame does not wait for the disk
    }
    std::vector<meng::agent::Subject*> subjects() override { return {&documents, &timelines, &machines, &rigs}; }
};

// The project's canvas behaviours (`*.behavior.xdef.ts`) as a built-in domain plugin: the subject `behavior`, which the
// state machine designer draws and edits. The project's own application runs them; the editor does not.
struct BehaviorsDomain final : Plugin {
    omui::world::design::Behaviors behaviors;
    explicit BehaviorsDomain(const std::filesystem::path& directory) : behaviors(directory) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&behaviors}; }
};

Manifest behaviors_manifest() {
    Manifest manifest;
    manifest.name = "omui.behaviors";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// hanim's moments in vectors: what the preview draws on the window's device (its display list, no picture read back).
// The documents are the plugin's while it is active: asked through what points at them then.
editors::Drawer animation_drawer(hanim::studio::Documents* const& documents) {
    return [&documents](std::string_view of, double time) -> std::expected<editors::Drawing, std::string> {
        if (!documents) return std::unexpected(std::string("hanim's documents are not active (workbench.plugin.enable hanim.documents)"));
        auto drawn = documents->drawn(of, time);
        if (!drawn) return std::unexpected(drawn.error());
        return editors::Drawing{.list = drawn->list, .width = drawn->width, .height = drawn->height, .background = drawn->background, .world = std::move(drawn->world)};
    };
}

// meng's worlds as a built-in domain plugin: the subject `world` — its documents designed (outline, properties, the
// 3D designer, the timeline with its consequences) and played from them (seats, pace).
struct WorldDomain final : Plugin {
    mstudio::assets::Assets looks;  // the project's store: what its entities look like, loaded when a world is played
    meng::runtime::World world;
    explicit WorldDomain(const std::filesystem::path& directory) : looks(directory), world(directory) { world.resolve_with(&looks, "desktop"); }
    std::vector<meng::agent::Subject*> subjects() override { return {&world}; }
};

// A project's material lab (`matter/`, a lab's directory: meng.matter.lab) as a built-in domain beside its worlds: the
// subjects `lab` (designed: its materials, laws and channels), `field`, `matter` and `frame`. A project without one
// has none of them.
struct LabDomain final : Plugin {
    std::unique_ptr<meng::matter::lab::Lab> lab;
    explicit LabDomain(const std::filesystem::path& directory) {
        std::error_code ignored;
        if (!std::filesystem::is_regular_file(directory / "matter" / "scene.json", ignored)) return;
        if (auto opened = meng::matter::lab::Lab::open(directory / "matter")) lab = std::move(*opened);
    }
    std::vector<meng::agent::Subject*> subjects() override { return lab ? lab->subjects() : std::vector<meng::agent::Subject*>{}; }
};

Manifest lab_manifest() {
    Manifest manifest;
    manifest.name = "meng.matter.lab";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

Manifest world_manifest() {
    Manifest manifest;
    manifest.name = "meng.world";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// The project's assets as a built-in plugin: the subject `asset` and its browser.
struct AssetsPlugin final : Plugin {
    mstudio::assets::Assets assets;
    explicit AssetsPlugin(const std::filesystem::path& directory) : assets(directory) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&assets}; }
};

Manifest assets_manifest() {
    Manifest manifest;
    manifest.name = "mstudio.assets";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// The vector operations as a built-in service: the subject `vector`, which the vector tools (the plugin `vector.tools`)
// compute shapes' outlines with.
struct VectorPlugin final : Plugin {
    mstudio::vector::Paths paths;
    std::vector<meng::agent::Subject*> subjects() override { return {&paths}; }
};

Manifest vector_manifest() {
    Manifest manifest;
    manifest.name = "mstudio.vector";
    manifest.version = {0, 1, 0};
    manifest.role = Role::service;
    manifest.tier = Tier::builtin;
    manifest.effects = {"read"};
    return manifest;
}

// A replay of the project's design (`--replay`) as a built-in domain: the subject `replay`, edited by the generic
// editors and its operations, filmed by the development player as the page plays it.
struct ReplayPlugin final : Plugin {
    std::unique_ptr<mstudio::ReplayDesign> design;
    std::vector<meng::agent::Subject*> subjects() override {
        if (!design) return {};
        return {design.get()};
    }
};

Manifest replay_manifest() {
    Manifest manifest;
    manifest.name = "mstudio.replay";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// What films a project's replay: its development player, `design.film` with the replay (as `mstudio design film
// --replay`), the frames into `out`.
mstudio::ReplayOwner replay_owner(const std::filesystem::path& app, const std::filesystem::path& file) {
    return {.picture = {},
            .film = [app, file](const meng::agent::Replay&, const std::filesystem::path& out, int fps) -> std::expected<std::string, std::string> {
                std::ostringstream records, problems;
                const int made = run_player(app, {"--manifest", mcpplibs::os::fs::utf8(app), "--design-film", mcpplibs::os::fs::utf8(out), "--film-replay",
                                                  mcpplibs::os::fs::utf8(file), "--film-fps", std::to_string(fps)},
                                            records, problems);
                if (made != 0) return std::unexpected(std::format("the development player could not film it ({}): {}", made, problems.str()));
                return std::format(R"({{"out":{},"description":{}}})", mlibs::json::quote(mcpplibs::os::fs::utf8(out)),
                                   mlibs::json::quote(mcpplibs::os::fs::utf8(out / "design.video.xdef.json")));
            }};
}

Manifest animation_manifest() {
    Manifest manifest;
    manifest.name = "hanim.documents";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

}  // namespace

std::vector<plugin::cts::Provided> project_plugins() {
    return {{.manifest = animation_manifest(), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<AnimationDomain>(project); }},
            {.manifest = behaviors_manifest(), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<BehaviorsDomain>(project); }},
            {.manifest = world_manifest(), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<WorldDomain>(project); }},
            {.manifest = lab_manifest(), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<LabDomain>(project); }},
            {.manifest = assets_manifest(), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<AssetsPlugin>(project); }},
            {.manifest = vector_manifest(), .make = [](const std::filesystem::path&) -> std::unique_ptr<Plugin> { return std::make_unique<VectorPlugin>(); }}};
}

int open_workbench(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path dir = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or("."));
    if (!std::filesystem::is_directory(dir)) {
        err << std::format("mstudio open: `{}` is no directory: name a project's (`--dir`)\n", mcpplibs::os::fs::utf8(dir));
        return 2;
    }
    // What a script plugin asks of the workbench is answered by a session over what the window holds now (the
    // workbench and the active plugins' subjects, asked at each request: a stopped plugin's are gone), as its author.
    meng::agent::Subject* bench = nullptr;
    PluginHost* host = nullptr;
    hanim::studio::Documents* documents = nullptr;  // the domain plugin's, while it is active
    PluginHost plugins({.workbench_major = workbench_major,
                        .request =
                            [&bench, &host](const Manifest& plugin, std::string_view request) {
                                const auto author = plugin.author.empty() ? std::nullopt : openas::parse(plugin.author);
                                std::vector<meng::agent::Subject*> held;
                                if (bench) held.push_back(bench);
                                if (host) std::ranges::copy(host->subjects(), std::back_inserter(held));
                                std::string data, code, text;
                                meng::agent::SubjectSession(held, {.actor = author.value_or(openas::Actor{openas::Kind::program, plugin.name, {}})})
                                    .request(request, [&](std::string_view record) {
                                        auto parsed = mlibs::json::Document::parse(record, "record");
                                        if (!parsed) return;
                                        const auto root = parsed->root();
                                        if (root["kind"].text() == "data" && data.empty()) data = root["data"].dump();
                                        if (root["kind"].text() == "error") {
                                            code = root["code"].text().value_or("");
                                            text = root["text"].text().value_or("");
                                        }
                                    });
                                if (!code.empty()) return std::format(R"({{"error":{{"code":{},"text":{}}}}})", mlibs::json::quote(code), mlibs::json::quote(text));
                                return std::format(R"({{"data":{}}})", data.empty() ? std::string("null") : data);
                            },
                        .limits = {},
                        .told = {},
                        .author_cap = {}});
    host = &plugins;
    plugins.on_change([&documents](std::string_view what, const PluginEntry& plugin) {
        if (plugin.manifest.name == "hanim.documents" && (what == "deactivated" || what == "disabled")) documents = nullptr;
    });
    // The one domain plugin: hanim's documents, built in and enabled (nothing in particular activates it: at once).
    plugins.add_builtin(animation_manifest(), [dir, &documents](const Manifest&) {
        auto made = std::make_unique<AnimationDomain>(dir);
        documents = &made->documents;
        return made;
    });
    if (auto enabled = plugins.enable("hanim.documents"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    // And its canvas behaviours.
    plugins.add_builtin(behaviors_manifest(), [dir](const Manifest&) { return std::make_unique<BehaviorsDomain>(dir); });
    if (auto enabled = plugins.enable("omui.behaviors"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    // And meng's worlds of the project (`*.world.xdef.{json,ts}`): designed and played.
    plugins.add_builtin(world_manifest(), [dir](const Manifest&) { return std::make_unique<WorldDomain>(dir); });
    if (auto enabled = plugins.enable("meng.world"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    // And its material lab, when it has one (`matter/`): in the same workspace as the worlds.
    plugins.add_builtin(lab_manifest(), [dir](const Manifest&) { return std::make_unique<LabDomain>(dir); });
    if (auto enabled = plugins.enable("meng.matter.lab"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    // And the project's assets (the browser's): after the documents, which the editors open first.
    plugins.add_builtin(assets_manifest(), [dir](const Manifest&) { return std::make_unique<AssetsPlugin>(dir); });
    if (auto enabled = plugins.enable("mstudio.assets"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    // And the vector operations the vector tools compute with.
    plugins.add_builtin(vector_manifest(), [](const Manifest&) { return std::make_unique<VectorPlugin>(); });
    if (auto enabled = plugins.enable("mstudio.vector"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    // A replay of the design (`--replay`): its steps edited in the window, filmed by the development player.
    if (const auto given = arguments.value("replay")) {
        const std::filesystem::path file = std::filesystem::absolute(mcpplibs::os::fs::from_utf8(*given));
        const mstudio::ReplayOwner owner = replay_owner(std::filesystem::absolute(dir), file);
        if (auto opened = mstudio::ReplayDesign::open(file, owner); !opened) {
            err << std::format("mstudio open: {}\n", opened.error());
            return 1;
        }
        // Read from its file each time the plugin is made (a stop and a start: what the file holds then).
        plugins.add_builtin(replay_manifest(), [file, owner](const Manifest&) {
            auto made = std::make_unique<ReplayPlugin>();
            if (auto opened = mstudio::ReplayDesign::open(file, owner)) made->design = std::move(*opened);
            return made;
        });
        if (auto enabled = plugins.enable("mstudio.replay"); !enabled) {
            err << std::format("mstudio open: {}\n", enabled.error());
            return 1;
        }
    }
    // The script plugins of a directory (`--plugins`), each enabled (what activates it, activates it).
    if (const auto given = arguments.value("plugins")) {
        for (const Problem& problem : plugins.discover(mcpplibs::os::fs::from_utf8(*given))) err << std::format("mstudio open: {}\n", problem.text);
        for (const PluginEntry* entry : plugins.plugins())
            if (!entry->builtin)
                if (auto enabled = plugins.enable(entry->manifest.name); !enabled) err << std::format("mstudio open: {}\n", enabled.error());
    }
    // The plugins installed in the project (`mstudio install`: .mstudio/plugins, held to the suite as they were installed),
    // those its record says are enabled enabled.
    if (const auto installed = dir / ".mstudio" / "plugins"; std::filesystem::is_directory(installed)) {
        for (const Problem& problem : plugins.discover(installed)) err << std::format("mstudio open: {}\n", problem.text);
        for (const std::string& name : installed_plugins(dir))
            if (auto enabled = plugins.enable(name); !enabled) err << std::format("mstudio open: {}\n", enabled.error());
    }
    // The domains the project declares (its mcpp.toml's `[package.metadata.openmui] domains`): each activates the
    // plugins that serve it.
    if (std::filesystem::exists(dir / "mcpp.toml"))
        if (auto activated = plugins.open_project(dir); !activated) err << std::format("mstudio open: {}\n", activated.error());
    std::vector<meng::agent::Subject*> domains = plugins.subjects();
    meng::agent::Design* design = domains.empty() ? nullptr : domains.front()->design();
    // The layout: the project's, or one made for its first document (or the one named).
    Layout layout;
    const std::filesystem::path kept = dir / "studio.workbench.xdef.json";
    if (std::filesystem::exists(kept)) {
        auto loaded = load_layout(kept);
        if (!loaded) {
            err << std::format("mstudio open: {}\n", to_text(loaded.error()));
            return 1;
        }
        layout = std::move(*loaded);
    } else {
        std::string document = arguments.value("document").value_or("");
        if (document.empty() && design)
            if (auto first = design->children(""); first && !first->empty()) document = first->front().address;
        layout = editors::first_layout(document);
    }
    Workbench workbench(std::move(layout), plugins);
    editors::add_editors(workbench);
    bench = &workbench;
    editors::Studio studio(workbench, std::move(domains));
    studio.draws("document", animation_drawer(documents));
    omui::RunOptions options;
    if (const auto png = arguments.value("png")) {
        options.headless = true;
        options.png = mcpplibs::os::fs::from_utf8(*png);
    }
    // How the window runs: the options omui's own programs take, for a run that is measured on a real screen.
    if (arguments.value("gpu")) options.gpu = arguments.flag("gpu");
    if (const auto position = arguments.value("position")) {
        int x = 0, y = 0;
        const auto comma = position->find(',');
        if (comma == std::string::npos || std::from_chars(position->data(), position->data() + comma, x).ec != std::errc{} ||
            std::from_chars(position->data() + comma + 1, position->data() + position->size(), y).ec != std::errc{}) {
            err << std::format("mstudio open: `--position {}` is X,Y in the screen's coordinates (`--position 1920,0`)\n", *position);
            return 2;
        }
        options.position = std::array<int, 2>{x, y};
    }
    if (const auto name = arguments.value("agent_name")) options.agent_name = *name;
    if (const auto directory = arguments.value("agent_dir")) options.agent_dir = mcpplibs::os::fs::from_utf8(*directory);
    if (const auto frames = arguments.value("frames")) {
        int count = 0;
        if (std::from_chars(frames->data(), frames->data() + frames->size(), count).ec != std::errc{} || count < 1) {
            err << std::format("mstudio open: `--frames {}` is a count of frames, at least 1\n", *frames);
            return 2;
        }
        options.frames = count;
    }
    if (const auto profile = arguments.value("profile")) options.profile = mcpplibs::os::fs::from_utf8(*profile);
    omui::AppSpec spec;
    spec.id = "dev.meng.studio";
    spec.title = "Meng Studio";
    spec.size = {1280, 800};
    spec.view = [&studio] { return editors::window(studio); };
    // Shared with other machines (`--share HOST:PORT`, CO1): the window is the workspace's authority, what participants
    // ask served each frame; its address and key said on the output as it starts.
    std::unique_ptr<meng::agent::remote::Authority> authority;
    const std::optional<std::string> share = arguments.value("share");
    const std::string address = arguments.value("address").value_or("");
    spec.setup = [&studio, dir, &authority, share, address, &out, &err](omui::Runtime& runtime) {
        // The book of facts kept with the project (.mstudio/facts.jsonl): what was asked here stays on record across
        // runs, its hash chain verified and exported from the activity panel (workbench.facts.*).
        runtime.kernel_books().facts = meng::agent::Facts::kept_in(dir / ".mstudio" / "facts.jsonl");
        editors::attach(studio, runtime);
        // The project's roles (`roles/<name>.role.xdef.json`, role@1), defined as its person would define them.
        std::error_code ignored;
        for (const auto& entry : std::filesystem::directory_iterator(dir / "roles", ignored))
            if (mcpplibs::os::fs::utf8(entry.path().filename()).ends_with(".role.xdef.json"))
                if (const auto text = mcpplibs::os::fs::read(entry.path()))
                    (void)studio.ask(std::format(R"({{"op":"workbench.role.define","role":{}}})", std::string(*text)));
        if (share) {
            auto started = share_workbench(studio, *share, address, err);
            if (!started) {
                err << std::format("mstudio open: not shared: {}\n", started.error());
                return;
            }
            authority = std::move(*started);
            out << std::format(R"({{"shared":{{"at":{},"authority":{}}}}})", mlibs::json::quote(authority->local().to_string()),
                               mlibs::json::quote(authority->public_key().hex()))
                << '\n' << std::flush;
            // What participants asked, served at the window's safe point, about each frame (until it stops sharing).
            auto tick = std::make_shared<std::function<void()>>();
            *tick = [&runtime, &authority, weak = std::weak_ptr<std::function<void()>>(tick)] {
                if (!authority) return;
                (void)authority->poll();
                if (const auto next = weak.lock()) runtime.ambient_after(omui::seconds(1.0 / 120.0), [next] { (*next)(); });
            };
            (*tick)();
        }
    };
    // The layout's other windows (an area detached) on the desktop beside the first, followed while it runs.
    std::optional<editors::FollowedWindows> followed;
    spec.windows = [&studio, &followed](omui::Windows& windows) {
        followed.emplace(studio, editors::WindowsHost{.open = [&windows](std::string_view id, std::string_view title) { return windows.open(id, title); },
                                                      .close = [&windows](std::string_view id) { windows.close(id); }});
    };
    spec.teardown = [&studio, &followed, &authority](omui::Runtime& runtime) {
        if (authority) {
            studio.remove_subject(&authority->subject());
            authority.reset();
        }
        followed.reset();
        editors::detach(studio, runtime);
    };
    const int code = omui::run(std::move(spec), options);
    out << std::format(R"({{"dir":{},"domain":{},"exit":{}}})", mlibs::json::quote(mcpplibs::os::fs::utf8(std::filesystem::absolute(dir))),
                       mlibs::json::quote(studio.domain()), code)
        << '\n';
    return code;
}

}  // namespace mstudio::cli
