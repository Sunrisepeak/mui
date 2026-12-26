// How others' work is shown in Meng Studio's window (the design 2026-12-23): the motions of acts are the theme's with
// a plugin's, then the project's, then the person's laid over them, and the picture of an act follows the last of them;
// a plugin switched off takes its motions with it; what is wrong is left out and said; and with `participants.shown`
// off the window is byte for byte the one without the layer.
import std;
import mstudio.editors;
import omui.host.headless;
import omui.ui.base;
import meng.agent;
import meng.agent.cts;
import mlibs.hash;
import mlibs.testing;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

struct PosterPlugin final : mstudio::Plugin {
    agent::cts::Poster poster;
    std::vector<agent::Subject*> subjects() override { return {&poster}; }
};

// The tables: each its own shape for the one operation.
constexpr std::string_view plugins_acts = R"({"poster.set":{"pieces":[{"draw":"underline","lasts":1,"stays":2}]}})";
constexpr std::string_view projects_file = R"(import { defineActs } from "omui/define";
export default defineActs({ "poster.set": { pieces: [{ draw: "ring", lasts: 1, stays: 2 }] } });
)";
constexpr std::string_view persons_acts = R"({"poster.set":{"pieces":[{"draw":"wash","lasts":1,"stays":2}]}})";

// One directory for the file's windows: `scratch_dir` empties it at each call.
const std::filesystem::path& scratch() {
    static const std::filesystem::path directory = mlibs::testing::scratch_dir("mstudio-shown");
    return directory;
}

struct Over {
    std::string plugin;   // the plugin's `contributes.acts`
    std::string project;  // data/looks.acts.xdef.ts
    std::string person;   // participants.acts
    std::string theme;    // put on the theme by hand: what the others are held to
    bool layer = true;    // the presence layer mounted, as a host does
};

struct Window {
    mstudio::PluginHost plugins;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    std::filesystem::path project;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {800, 480};
        return options;
    }()};

    Window(std::string_view name, const Over& over) : project(scratch() / name) {
        std::error_code ignored;
        std::filesystem::remove_all(project, ignored);
        std::filesystem::create_directories(project / "data", ignored);
        if (!over.project.empty()) write(over.project);
        mstudio::Manifest manifest;
        manifest.name = "poster";
        manifest.version = {0, 1, 0};
        manifest.role = mstudio::Role::service;
        manifest.tier = mstudio::Tier::builtin;
        manifest.base = "workbench@1";
        manifest.acts = over.plugin;
        plugins.add_builtin(std::move(manifest), [](const mstudio::Manifest&) { return std::make_unique<PosterPlugin>(); });
        expect(fatal(plugins.enable("poster").has_value()));
        workbench = std::make_unique<mstudio::Workbench>(editors::first_layout({}), plugins);
        editors::add_editors(*workbench);
        studio = std::make_unique<editors::Studio>(*workbench, plugins.subjects());
        editors::attach(*studio, headless.runtime(), project);
        headless.mount("main", editors::window(*studio));
        if (over.layer) headless.mount(omui::agent_presence_slot, omui::agent_presence({.id = "presence"}));
        headless.settle();
        if (!over.person.empty()) person("participants.acts", over.person);
        if (!over.theme.empty()) {
            omui::Theme theme = headless.runtime().theme();
            const auto table = omui::parse_json(over.theme);
            expect(fatal(table && omui::put_acts(theme, *table).has_value()));
            headless.runtime().set_theme(std::move(theme));
        }
        studio->refresh();
        headless.settle();
    }
    ~Window() { editors::detach(*studio, headless.runtime()); }

    void write(std::string_view source) {
        expect(fatal(mcpplibs::os::fs::write_atomic(project / "data" / "looks.acts.xdef.ts", source).has_value()));
    }
    void person(std::string_view name, std::string_view value) {
        const auto done = studio->ask(std::format(R"({{"op":"workbench.settings.set","name":"{}","value":{}}})", name, value));
        expect(fatal(done.done)) << done.text;
        headless.settle();
    }
    [[nodiscard]] std::string drawn_as() {
        const omui::ActMotion& motion = headless.runtime().theme().act("set", "poster.set", "agent:helper", "");
        return motion.pieces.empty() ? std::string() : motion.pieces.front().draw;
    }
    [[nodiscard]] std::uint64_t picture() {
        const auto pixels = headless.pixels();
        mlibs::hash::Fnv1a hash;
        // (Under the bar: its arrows say what this window's person may take back, their own table of motions too.)
        for (int y = static_cast<int>(headless.bounds("workbench.bar").bottom()); y < pixels.height(); ++y) hash.bytes(std::as_bytes(std::span(pixels.row(y), static_cast<std::size_t>(pixels.width()))));
        return hash.value();
    }

    // An agent's act on the window: told to the kernel's books as a session tells it, at the frame it is done.
    void act() {
        omui::Runtime& runtime = headless.runtime();
        agent::Acts& book = *runtime.kernel_books().acts;
        const double now = runtime.now().count();
        const agent::Target target{"ui", runtime.path(headless.find("area.outline"))};  // a node the window has in every layout, under the bar
        agent::Act one{.number = 0, .actor = "agent:helper", .kind = agent::ActKind::set, .operation = "poster.set", .targets = {target}, .place = {}, .time = {}, .property = "value",
                       .before = "1", .after = "2", .intent = {}, .code = {}, .text = {}, .at = now};
        one.number = book.begin(one);
        runtime.kernel_books().presence->point(one.actor, agent::Pointed{.target = target, .place = {}, .time = {}, .doing = {}}, now);
        one.ended = now, one.batch = 1;
        book.end(one);
    }
    // The window as it is while the act is shown.
    [[nodiscard]] std::uint64_t shows_an_act() {
        act();
        for (int frame = 0; frame < 45; ++frame) (void)headless.step();
        return picture();
    }
};

}  // namespace

static UTest cases{"mstudio.shown", [] {
    test("a plugin, a project and a person each change one motion, and the picture of the act follows the last of them")[skip_if{mcpplibs::os::is_emscripten, "a page evaluates no data module: a build does"}] = [] {
        const std::string plugin(plugins_acts), project(projects_file), person(persons_acts);
        Window plain("plain", {}), plugins_own("plugin", {.plugin = plugin}), projects("project", {.plugin = plugin, .project = project}),
            persons("person", {.plugin = plugin, .project = project, .person = person});
        expect(plain.drawn_as() != "underline" && plugins_own.drawn_as() == "underline") << plugins_own.drawn_as();
        expect(projects.drawn_as() == "ring") << projects.drawn_as();
        expect(persons.drawn_as() == "wash") << persons.drawn_as();
        expect(persons.studio->left_out_of_acts().empty());

        // What each window draws is what the same motion put on the theme by hand draws.
        Window as_ring("as-ring", {.theme = R"({"poster.set":{"pieces":[{"draw":"ring","lasts":1,"stays":2}]}})"});
        Window as_wash("as-wash", {.theme = std::string(persons_acts)});
        // (A setting of theirs there too: the bar says a step can be taken back, and each participant's colour is by who came first.)
        expect(as_wash.studio->ask(R"({"op":"workbench.settings.set","name":"participants.shown","value":"full"})").done);
        const std::uint64_t was = plain.shows_an_act(), underlined = plugins_own.shows_an_act(), ringed = projects.shows_an_act(), washed = persons.shows_an_act();
        expect(was != underlined && underlined != ringed && ringed != washed);
        expect(ringed == as_ring.shows_an_act()) << "the project's over the plugin's";
        expect(washed == as_wash.shows_an_act()) << "the person's over both";
        expect(persons.headless.save_png(scratch() / "persons.png").has_value() && as_wash.headless.save_png(scratch() / "as-wash.png").has_value());
    };

    test("laid as it changes: a project's file written, the person's table set and taken back, a plugin switched off")[skip_if{mcpplibs::os::is_emscripten, "a page evaluates no data module: a build does"}] = [] {
        Window window("changes", {.plugin = std::string(plugins_acts)});
        expect(window.drawn_as() == "underline");
        window.write(projects_file);
        window.studio->refresh();
        expect(window.drawn_as() == "ring") << window.drawn_as();
        window.person("participants.acts", persons_acts);
        expect(window.drawn_as() == "wash") << "at once";
        window.person("participants.acts", "{}");
        expect(window.drawn_as() == "ring");
        std::error_code ignored;
        std::filesystem::remove(window.project / "data" / "looks.acts.xdef.ts", ignored);
        window.studio->refresh();
        expect(window.drawn_as() == "underline");
        expect(window.plugins.disable("poster").has_value());
        window.headless.settle();
        const auto plain = omui::default_acts();
        const auto set = plain.find("set");
        expect(window.drawn_as() == (set == plain.end() || set->second.pieces.empty() ? std::string() : set->second.pieces.front().draw)) << window.drawn_as();
        expect(!window.headless.runtime().theme().acts.contains("poster.set")) << "its motions went with it";
    };

    test("what another puts over what is laid (a film its own table and props) stays when the tables change") = [] {
        Window window("film", {.plugin = std::string(plugins_acts)});
        omui::Runtime& runtime = window.headless.runtime();
        omui::Theme theme = runtime.theme();
        const auto films = omui::parse_json(std::string_view(persons_acts));
        expect(fatal(films && omui::put_acts(theme, *films).has_value()));
        runtime.set_theme(std::move(theme));
        runtime.set(runtime.find(omui::agent_presence_slot), "pace", omui::Value(4.0));
        window.write(projects_file);
        window.studio->refresh();
        window.headless.settle();
        expect(window.drawn_as() == "wash") << window.drawn_as();
        expect(runtime.get(runtime.find(omui::agent_presence_slot), "pace").as_double() == 4) << "no setting changed";
    };

    test("what is wrong is left out and said; the person's own table is refused where it is set")[skip_if{mcpplibs::os::is_emscripten, "a page evaluates no data module: a build does"}] = [] {
        Window window("wrong", {.plugin = std::string(plugins_acts), .project = R"(import { defineActs } from "omui/define";
export default defineActs({ "poster.set": { pieces: [{ draw: "ring", lasts: -1 }] } } as any);
)"});
        expect(window.drawn_as() == "underline") << window.drawn_as();
        const std::vector<std::string>& left = window.studio->left_out_of_acts();
        expect(fatal(!left.empty()));
        expect(left.front().starts_with("data/looks.acts.xdef.ts: /poster.set")) << left.front();
        const auto refused = window.studio->ask(R"({"op":"workbench.settings.set","name":"participants.acts","value":{"nonsense":"none"}})");
        expect(!refused.done && refused.text.contains("/nonsense")) << refused.text;
    };

    test("a role given here is on its holder's marks: the role's mark is what the window shows, and an address says it") = [] {
        Window given("role", {}), bare("no-role", {});
        for (Window* window : {&given, &bare}) {
            omui::Runtime& runtime = window->headless.runtime();
            omui::Theme theme = runtime.theme();
            for (const std::string_view part : {"pointer", "selection"}) {
                omui::MarkStyle style = theme.mark(part);
                style.color = "#ff00ff", style.width = 4;
                theme.marks.insert_or_assign(std::format("{}@reviewer", part), std::move(style));
            }
            runtime.set_theme(std::move(theme));
            expect(window->studio->ask(R"({"op":"workbench.role.define","role":{"$format":"role@1","role":{"name":"reviewer","doc":"looks at what agents changed","level":"observe"}}})").done);
        }
        expect(given.studio->ask(R"({"op":"workbench.role.set","participant":"agent:helper","role":"reviewer"})").done);
        for (Window* window : {&given, &bare}) {
            omui::Runtime& runtime = window->headless.runtime();
            const agent::Target sun{"poster", "sky/sun"};
            runtime.kernel_books().presence->point("agent:helper", agent::Pointed{.target = sun, .place = {}, .time = {}, .doing = {}}, runtime.now().count());
            runtime.kernel_books().presence->select("agent:helper", {sun}, runtime.now().count());
            window->studio->refresh();
            window->headless.settle();
        }
        const auto held = given.studio->presence_at("sky/sun"), none = bare.studio->presence_at("sky/sun");
        expect(fatal(!held.empty() && held.size() == none.size())) << held.size() << none.size();
        expect(std::ranges::all_of(held, [](const omui::ParticipantMark& mark) { return mark.role == "reviewer"; }));
        expect(std::ranges::all_of(none, [](const omui::ParticipantMark& mark) { return mark.role.empty(); }));
        expect(given.picture() != bare.picture()) << "the role's mark is not the one drawn";
        expect(given.headless.save_png(scratch() / "role.png").has_value() && bare.headless.save_png(scratch() / "no-role.png").has_value());
    };

    test("shown off, the window is byte for byte the one without the layer; turned on again it is seen") = [] {
        Window off("off", {}), without("without", {.layer = false});
        off.person("participants.shown", R"("off")");
        without.person("participants.shown", R"("off")");
        off.act(), without.act();
        off.studio->refresh(), without.studio->refresh();  // who is here, at the window's top: read a few times a second
        for (int frame = 0; frame < 45; ++frame) {
            (void)off.headless.step();
            (void)without.headless.step();
            expect(off.picture() == without.picture()) << std::format("seen at frame {}", frame);
        }
        off.person("participants.shown", R"("full")");
        without.person("participants.shown", R"("full")");
        expect(off.shows_an_act() != without.shows_an_act());
        // Its pace is the person's too.
        off.person("participants.pace", "2");
        expect(off.headless.runtime().get(off.headless.runtime().find(omui::agent_presence_slot), "pace").as_double() == 2);
    };
}};
