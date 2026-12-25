// A project opened as a workbench, as the command and the page both open one: the domains a program names over the
// project's directory, its first document in a first layout, a script plugin of its own asking the workbench through the
// host; an edit, its undo and what was asked kept with the project; what stops it and what does not, said.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.testing;
import meng.agent;
import openas;
import omui.view;
import omui.host.headless;
import hanim;
import mrender.raster;
import mstudio.project;
import mstudio.project.worlds;
import mstudio.project.behaviors;
import mstudio.project.assets;
import mstudio.project.parts;
import mstudio.project.vector;
import mstudio.project.designers;

using namespace mcpplibs::mtest;
namespace editors = mstudio::editors;

namespace {

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "objects": [{ "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] }],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
})json";

std::filesystem::path made() {
    const auto directory = temp_dir() / "project";
    std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
    expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
    return directory;
}
std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

// A file as it comes to be: a window's writes are made behind it.
bool comes_to(const std::filesystem::path& file, const std::function<bool(const std::string&)>& holds) {
    for (int turn = 0; turn < 200; ++turn) {
        if (holds(read(file))) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// Whether a node of this id is in the window (a path's last segment).
bool shows(const omui::Headless& window, std::string_view id) { return static_cast<bool>(window.find(id)); }

std::vector<mstudio::Domain> every_domain() {
    return {mstudio::animation(), mstudio::behaviors(), mstudio::worlds(), mstudio::material_lab(), mstudio::project_assets(), mstudio::vector_operations(), mstudio::parts()};
}

}  // namespace

UTest cases{"mstudio.project", [] {
    "a project opens on what its manifest says it starts from, where one of its domains shows it"_test = [] {
        const auto directory = temp_dir() / "project-starts";
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory / "src"));
        const auto write = [&](std::string_view file, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(directory / file, text).has_value())) << file; };
        write("mcpp.toml", "[package]\nname = \"hello\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\"]\n"
                           "[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"\nstill = \"src/shots.ts#wave\"\n");
        write("src/film.ts", "import { film } from \"meng/video\";\nimport { calm } from \"./shots.ts\";\nexport default film({ size: [64, 32], fps: 30, cut: [{ animation: calm }] });\n");
        write("src/shots.ts", "import { animation } from \"hanim\";\nconst shot = (at: number) => animation({ size: [64, 32], objects: [{ id: \"dot\", shape: { circle: 8 }, at: [at, 16] }], program: { do: \"wait\", duration: 1 } });\n"
                              "export const calm = shot(16);\nexport const wave = shot(48);\n");
        const auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .panes = true, .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        std::string shown;
        for (const mstudio::Area* each : mstudio::areas_of((*opened)->workbench().layout()))
            if (each->editor == "preview") shown = each->of;
        expect(shown == "src/shots.ts#wave") << shown << ": no domain here shows the film, the entry after it is an animation";
    };

    "a project made in code opens wherever it is: its film's shots are its documents, in no workspace that offers what they import; code that does not read says why"_test = [] {
        const auto directory = temp_dir() / "project-code";
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory / "src" / "shots"));
        const auto write = [&](std::string_view file, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(directory / file, text).has_value())) << file; };
        write("mcpp.toml", "[package]\nname = \"hello\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\", \"meng.video\", \"meng.audio\"]\n"
                           "[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"\n");
        write("src/film.ts", "import { film } from \"meng/video\";\nimport { greet } from \"./shots/greet.ts\";\nexport default film({ size: [64, 32], fps: 30, cut: [{ animation: greet }] });\n");
        write("src/shots/greet.ts", "import { animation } from \"hanim\";\nconst shade = \"#ff0000\";\n"
                                    "const across = (x: number): [number, number] => [x, 16];\n"
                                    "export const wave = animation({ size: [64, 32], objects: [{ id: \"dot\", shape: { circle: 8 }, fill: shade, at: across(32) }], program: { do: \"wait\", duration: 1 } });\n"
                                    "export const greet = animation({ version: 1, size: [64, 32], background: \"#ffffff\",\n"
                                    "  objects: [{ id: \"dot\", shape: { circle: 8 }, fill: shade, at: [32, 16] }],\n"
                                    "  program: { do: \"sequence\", items: [{ do: \"wait\", duration: 1 }, { do: \"fade_out\", object: \"dot\", duration: 1 }] } });\n");
        // Run from there, as a person does: no workspace around it, and none around the program.
        const auto from = std::filesystem::current_path();
        std::filesystem::current_path(directory);
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .panes = true, .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        editors::Studio& studio = (*opened)->studio();
        const auto listed = studio.ask(R"({"op":"tree","subject":"document"})");
        expect(listed.done && listed.data.contains("src/shots/greet.ts#greet") && !listed.data.contains("not read")) << listed.data;
        omui::Headless window{omui::HeadlessOptions{}};
        (*opened)->attach(window.runtime());
        window.mount("main", editors::window(studio));
        window.settle();
        const auto drawn = studio.drawing("src/shots/greet.ts#greet", 0);
        expect(drawn.has_value() && drawn->width == 64) << (drawn ? "" : drawn.error());
        expect(shows(window, "preview.preview")) << "the first of them in the preview";
        // The window it opens in, under its own name: the outline, the preview over its timeline, the properties.
        expect(window.text("workbench.title") == "project-code") << window.text("workbench.title");
        for (const std::string_view area : {"area.outline", "area.timeline", "area.properties"}) expect(shows(window, area)) << area;
        expect(window.bounds("area.timeline").y > window.bounds("area.preview").y && window.bounds("area.properties").x > window.bounds("area.preview").x);
        // A step is named by its place: put a place down it is still what is chosen, and its code moved with it.
        const std::string step = "src/shots/greet.ts#greet/program/";
        expect(studio.ask(std::format(R"({{"op":"select","subject":"document","at":["{}0"]}})", step)).done);
        window.settle();
        window.key(omui::Key::down, omui::Modifiers{omui::Modifier::alt});
        window.settle();
        const auto chosen = studio.chosen("document");
        expect(chosen == std::vector<std::string>{step + "1"}) << (chosen.empty() ? std::string("nothing") : chosen.front());
        expect(comes_to(directory / "src/shots/greet.ts", [](const std::string& code) { return code.contains("items: [{ do: \"fade_out\", object: \"dot\", duration: 1 }, { do: \"wait\", duration: 1 }]"); }))
            << read(directory / "src/shots/greet.ts");
        // A colour two shots share is written once: changed in one, the bar says that another changed with it, and which.
        expect(studio.ask(R"({"op":"document.set","node":"src/shots/greet.ts#greet/objects/dot","property":"fill","value":"#0000ff"})").done);
        (void)window.step();  // (said for six seconds)
        expect(window.text("workbench.told") == "1 other value changed with it") << window.text("workbench.told");
        expect(studio.told.peek().more == "src/shots/greet.ts#wave /objects/0/fill") << studio.told.peek().more;
        // What code computes is said where the value is, and leads to the line that does.
        expect(studio.ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"what"})").done);
        expect(studio.ask(R"({"op":"select","subject":"document","at":["src/shots/greet.ts#wave/objects/dot"]})").done);
        window.settle();
        // A value nobody set shows what applies without one: its size, 1.
        expect(window.text("properties.what.scale", "value") == "1" && window.text("properties.what.scale", "unset") == "true") << window.text("properties.what.scale", "value");
        expect(window.bounds("properties.what.fill.code").width == 0 && window.click("properties.what.at.code"));
        window.settle();
        const auto areas = mstudio::areas_of((*opened)->workbench().layout());
        const auto code = std::ranges::find(areas, "source", &mstudio::Area::editor);
        expect(fatal(code != areas.end()));
        expect((*code)->of == "src/shots/greet.ts" && (*code)->state.contains("\"line\":3")) << (*code)->of << (*code)->state;
        expect(window.text("source." + (*code)->id + ".text").contains("const across")) << window.text("source." + (*code)->id + ".name");
        expect(window.save_png(mlibs::testing::scratch_dir("mstudio-computed") / "computed.png").has_value());
        // An import nobody offers: said where the project is looked at.
        write("src/film.ts", "import { film } from \"meng/vidéo\";\nexport default film({});\n");
        studio.refresh();
        const auto broken = studio.ask(R"({"op":"preview","subject":"document","at":"mcpp.toml"})");
        expect(!broken.done && broken.text.contains("meng/vid")) << broken.text;
        (*opened)->detach(window.runtime());
        std::filesystem::current_path(from);
    };

    "what changed a moment ago did so on the window's clock, however long this machine took"_test = [] {
        const auto directory = temp_dir() / "project-clock";
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
        expect(fatal(mcpplibs::os::fs::write_atomic(directory / "moving.animation.xdef.json", R"({"version": 1, "size": [64, 32], "background": "#ffffff", "look": {"shutter": {"angle": 180}, "rate": 30},
  "objects": [{"id": "disc", "shape": {"circle": 6}, "fill": "#000000", "at": [8, 16]}],
  "program": {"do": "move_by", "object": "disc", "by": [48, 0], "duration": 0.1, "ease": "linear"}})").has_value()));
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        omui::Headless headless{omui::HeadlessOptions{}};
        (*opened)->attach(headless.runtime());
        const auto sharp = [&] {
            const auto reply = (*opened)->studio().ask(R"({"op":"preview","subject":"document","at":"moving","time":0.04})");
            expect(fatal(reply.done)) << reply.text;
            return reply.data.contains(R"("sharp":true)");
        };
        (void)headless.step({}, omui::seconds(1));
        expect(!sharp()) << "nothing has changed";
        expect((*opened)->studio().ask(R"({"op":"document.set","node":"moving/objects/disc","property":"fill","value":"#202020"})").done);
        (void)headless.step({}, omui::seconds(1.2));
        expect(sharp()) << "a fifth of a second after";
        (void)headless.step({}, omui::seconds(1.4));
        expect(!sharp()) << "two fifths after, a few milliseconds on this machine";
        (*opened)->detach(headless.runtime());
    };

    "a live window has its pictures drawn apart, by the domains made again: the bytes drawn where they are asked, an edit's too"_test = [] {
        if (!mlibs::testing::threads) skip("a page draws its pictures in the window's own turn (no threads)");
        const auto directory = temp_dir() / "project-apart";
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
        expect(fatal(mcpplibs::os::fs::write_atomic(directory / "moving.animation.xdef.json", R"({"version": 1, "size": [64, 32], "background": "#ffffff", "look": {"shutter": {"angle": 180}, "rate": 30},
  "objects": [{"id": "disc", "shape": {"circle": 6}, "fill": "#000000", "at": [8, 16]}],
  "program": {"do": "move_by", "object": "disc", "by": [48, 0], "duration": 0.1, "ease": "linear"}})").has_value()));
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .record = false, .pictures = [] { return std::vector<mstudio::Domain>{mstudio::animation()}; }});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        editors::Studio& studio = (*opened)->studio();
        omui::Headless headless{omui::HeadlessOptions{}};
        headless.runtime().clock() = hanim::Clock::interactive();
        (*opened)->attach(headless.runtime());
        // As a view reads it, frame after frame, until it is whole.
        const auto whole = [&]() -> std::shared_ptr<const mrender::raster::Surface> {
            for (int turn = 0; turn < 1500; ++turn) {
                (void)headless.runtime().queue().drain();
                (void)headless.runtime().frame({});
                const auto shown = studio.shown("view", "moving", 0.04, 2, "document");
                expect(fatal(shown.has_value())) << (shown ? "" : shown.error());
                if (shown->whole) return shown->surface;
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            return nullptr;
        };
        const auto same = [&](std::string_view what) {
            const auto apart = whole();
            const auto here = studio.picture("moving", 0.04, 2, "document");
            expect(fatal(apart && here)) << what;
            expect(apart != *here && std::ranges::equal(apart->bytes(), (*here)->bytes())) << what;
            return apart;
        };
        const auto before = same("as it was");
        expect(studio.ask(R"({"op":"document.set","node":"moving/objects/disc","property":"fill","value":"#c02020"})").done);
        // (Where it is asked, a change of a moment ago is drawn without its blur.)
        for (const auto began = std::chrono::steady_clock::now(); std::chrono::steady_clock::now() - began < std::chrono::milliseconds(400);) (void)headless.runtime().frame({});
        const auto after = same("changed, and saved behind the window");
        expect(!std::ranges::equal(before->bytes(), after->bytes()));
        (*opened)->detach(headless.runtime());
    };

    "a window's session is recorded as it goes, and plays again on a copy to the same files"_test = [] {
        const auto begun = [](std::string_view name) {
            const auto directory = temp_dir() / std::string(name);
            std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
            std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
            expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
            return directory;
        };
        const auto directory = begun("project-recorded");
        // Settings of how participants are shown, as whoever draws them would declare.
        mstudio::Domain shown{.manifest = mstudio::domain_manifest("participants"), .make = [](const std::filesystem::path&) { return std::make_unique<mstudio::Plugin>(); }};
        shown.manifest.role = mstudio::Role::service;
        shown.manifest.design.clear();
        shown.manifest.settings = {{"shown", "text", "\"full\""}};
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation(), shown}});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        std::filesystem::path record;
        std::map<std::string, std::string> left;
        {
            omui::Headless headless{omui::HeadlessOptions{}};
            expect(project.record().empty()) << "not before a window shows it";
            project.attach(headless.runtime());
            record = project.record();
            expect(fatal(!record.empty()));
            headless.settle();
            expect(project.studio().ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#2266ff"})").done);
            const auto& books = project.workbench().governance();
            meng::agent::SubjectSession helper(project.studio().subjects(), {.actor = {openas::Kind::agent, "helper", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims,
                                                                             .clock = books.clock, .acts = books.acts});
            helper.request(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#aa00ff"})", [](std::string_view) {});
            helper.request(R"({"op":"tree","subject":"document"})", [](std::string_view) {});  // a reading of no place: no step of it
            helper.request(R"({"op":"props","subject":"document","at":"bounce/objects/ball"})", [](std::string_view) {});  // it looks there
            const auto viewed = project.studio().ask(R"({"op":"workbench.settings.set","name":"participants.shown","value":"off"})");
            expect(viewed.done) << viewed.text;  // how the work is shown: no step of it
            expect(project.studio().ask(R"({"op":"undo"})").done);  // nor is its undo
            left = project.history().sources()->texts();
            project.detach(headless.runtime());
            expect(project.record().empty()) << "closed";
        }
        const auto written = meng::agent::read_requests(read(record), "record");
        expect(fatal(written.has_value())) << (written ? "" : written.error());
        std::vector<std::string> steps;
        for (const meng::agent::Requested& step : written->requests) steps.push_back(std::format("{} {}", openas::short_form(step.by), step.op));
        expect(steps == std::vector<std::string>{"person:you document.set", "agent:helper document.set", "agent:helper props"}) << std::format("{}", steps);
        expect(written->requests.back().act && written->requests.back().act->kind == meng::agent::ActKind::look) << "told as it was, not asked again";

        const auto copy = begun("project-replayed");
        auto again = mstudio::Project::open({.directory = copy, .domains = {mstudio::animation()}, .record = false});
        expect(fatal(again.has_value())) << (again ? "" : again.error());
        meng::agent::Sources& sources = *(*again)->history().sources();
        std::map<std::string, std::unique_ptr<meng::agent::SubjectSession>> sessions;
        const auto played = meng::agent::replayed(
            *written, record.parent_path() / "objects",
            {.put = [&](const meng::agent::FilesPut& files) -> std::expected<void, std::string> {
                 auto texts = sources.texts();
                 for (const auto& [path, content] : files) {
                     if (content) texts.insert_or_assign(path, *content);
                     else texts.erase(path);
                 }
                 const auto applied = sources.apply(texts, meng::agent::Sources::Reason::edit);
                 if (!applied) return std::unexpected(applied.error());
                 return {};
             },
             .texts = [&] { return sources.texts(); },
             .ask = [&](const meng::agent::Requested& step) -> std::expected<void, std::string> {
                 auto& session = sessions[openas::short_form(step.by)];
                 if (!session) session = std::make_unique<meng::agent::SubjectSession>((*again)->studio().subjects(), meng::agent::SessionOptions{.actor = step.by});
                 std::string said;
                 session->request(step.request, [&](std::string_view answer) { said += answer; });
                 if (said.contains("\"exitCode\":0")) return {};
                 return std::unexpected(said);
             }});
        expect(played.has_value()) << (played ? "" : std::format("step {} `{}`: {}", played.error().step, played.error().file, played.error().why));
        expect(sources.texts() == left);
    };

    "a file another program saves is read at the window's next frame, the document as saved and not half of it"_test = [] {
        {
            const auto watcher = mcpplibs::os::fs::watcher::open();
            if (!watcher || !watcher->notified()) return skip("the system gives no notice of a file changed: the window looks four times a second");
        }
        const auto directory = temp_dir() / "project-saved";
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
        const auto file = directory / "bounce.animation.xdef.json";
        expect(fatal(mcpplibs::os::fs::write_atomic(file, bounce).has_value()));
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        omui::Headless headless{omui::HeadlessOptions{}};
        project.attach(headless.runtime());
        headless.mount("main", editors::window(project.studio()));
        headless.settle();
        const auto before = project.studio().state.peek();
        // The window's clock stands still but for a moment a turn: its look, a quarter of a second away, never comes.
        double passed = 0;
        bool seen = false;
        for (int turn = 0; turn < 40 && !seen; ++turn) {
            std::string text(bounce);
            text.replace(text.find("#ff6600"), 7, std::format("#2266{:02x}", turn));
            {
                std::ofstream saving(mcpplibs::os::fs::extended(file), std::ios::binary | std::ios::trunc);  // in steps, as an editor may write
                saving << std::string_view(text).substr(0, 60) << std::flush << std::string_view(text).substr(60);
            }
            for (int wait = 0; wait < 10 && !seen; ++wait) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                (void)headless.advance(omui::seconds(0.0005));
                passed += 0.0005;
                seen = project.studio().state.peek() != before;
            }
        }
        expect(seen && passed < 0.24) << passed;
        expect(project.studio().ask(R"({"op":"props","subject":"document","at":"bounce/objects/ball"})").data.contains("#2266"));
        project.detach(headless.runtime());
    };

    "a project opens with the domains a program names, its first document shown; an edit is drawn, undone to the byte, and on record with the project"_test = [] {
        const auto directory = made();
        auto opened = mstudio::Project::open({.directory = directory, .domains = every_domain()});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        for (const char* subject : {"document", "timeline", "machine", "rig", "behavior", "world", "asset", "vector"})
            expect(project.studio().ask(std::format(R"({{"op":"describe","subject":"{}"}})", subject)).done) << subject;
        omui::Headless headless{[] {
            omui::HeadlessOptions options;
            options.size = {900, 600};
            return options;
        }()};
        project.attach(headless.runtime());
        headless.mount("main", editors::window(project.studio()));
        headless.settle();
        const auto pixels = [&] {
            mlibs::hash::Fnv1a hash;
            const auto& drawn = headless.pixels();
            // (Under the bar: that says who did what last, and what may be done again.)
            for (int y = static_cast<int>(headless.bounds("workbench.bar").bottom()); y < drawn.height(); ++y) hash.bytes(std::as_bytes(std::span(drawn.row(y), static_cast<std::size_t>(drawn.width()))));
            return hash.value();
        };
        const auto before = pixels();
        expect(project.studio().ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#2266ff"})").done);
        headless.settle();
        expect(pixels() != before) << "drawn";
        // An agent's, at the window at rest: in the next frame, not when the window next looks.
        const auto& books = project.workbench().governance();
        meng::agent::SubjectSession helper(project.studio().subjects(), {.actor = {openas::Kind::agent, "helper", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims, .clock = books.clock});
        // (The status bar says what is not saved yet: at rest, it says that all is.)
        const auto rested = [&] {
            for (int turn = 0; turn < 400; ++turn) {
                (void)headless.advance(omui::seconds(0.25));
                if (project.workbench().unsaved()->files == 0) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            (void)headless.advance(omui::seconds(0.25));
            headless.settle();
            return pixels();
        };
        const auto blue = rested();
        helper.request(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#aa00ff"})", [](std::string_view) {});
        (void)headless.advance(omui::seconds(1.0 / 120));
        const auto purple = pixels();
        expect(purple != blue) << "an agent's edit is not in the next frame";
        helper.request(R"({"op":"undo"})", [](std::string_view) {});
        (void)headless.advance(omui::seconds(1.0 / 120));
        expect(pixels() != purple) << "nor what takes it back";
        expect(rested() == blue) << "taken back whole";
        expect(comes_to(directory / "bounce.animation.xdef.json", [](const std::string& text) { return text.contains("#2266ff"); })) << "and written";
        expect(project.studio().ask(R"({"op":"undo"})").done);
        headless.settle();
        expect(comes_to(directory / "bounce.animation.xdef.json", [](const std::string& text) { return text == bounce; })) << "undone to the byte";
        expect(read(directory / ".mstudio" / "facts.jsonl").contains("document.set")) << "on record with the project";
        project.detach(headless.runtime());
    };

    "the layout as arranged and the settings are kept with the project and there when it is opened again; whether it is saved is said"_test = [] {
        const auto directory = made();
        const auto file = directory / ".mstudio" / "workbench.json";
        const auto open = [&](std::string document = {}) {
            auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .document = std::move(document), .panes = true});
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
            return std::move(*opened);
        };
        std::string arranged;
        {
            const auto project = open();
            omui::Headless headless{[] {
                omui::HeadlessOptions options;
                options.size = {900, 600};
                return options;
            }()};
            project->attach(headless.runtime());
            headless.mount("main", editors::window(project->studio()));
            headless.settle();
            expect(shows(headless, "workbench.save")) << "the status bar says whether it is saved";
            expect(project->studio().ask(R"({"op":"workbench.saved"})").data.contains(R"("where":"disk")"));
            expect(project->studio().ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right"})").done);
            expect(!std::filesystem::exists(mcpplibs::os::fs::extended(file))) << "written once it rests, not at each change";
            headless.advance(omui::seconds(1));
            expect(read(file).contains("properties")) << "written once it rests: " << read(file);
            arranged = mstudio::write_layout(project->workbench().layout());
            project->detach(headless.runtime());
        }
        expect(mstudio::write_layout(open()->workbench().layout()) == arranged) << "there when the project is opened again";
        {
            const auto project = open();
            expect(project->studio().ask(R"({"op":"workbench.layout.reset"})").done);
            expect(project->studio().ask(R"({"op":"workbench.save"})").data.contains(R"("unsaved":0)"));
            expect(!std::filesystem::exists(mcpplibs::os::fs::extended(file))) << "the project's own again: nothing laid over it is kept";
        }
        expect(mcpplibs::os::fs::write_atomic(file, "{").has_value());
        std::vector<std::string> told;
        const auto unread = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .told = [&](std::string_view what) { told.emplace_back(what); }});
        expect(unread.has_value() && !told.empty() && told.front().contains("left out")) << "what does not read is told, the project opens";
    };

    "the workbench's own designers come with the program: laid once, there when a project opens, each active once asked for; the project's own of the same name is kept"_test = [] {
        const auto directory = made();
        const auto carried = mstudio::designers(temp_dir() / "cache");
        expect(fatal(carried.has_value())) << (carried ? "" : carried.error());
        const auto laid = std::filesystem::last_write_time(mcpplibs::os::fs::extended(*carried / "whole"));
        expect(mstudio::designers(temp_dir() / "cache") == carried && std::filesystem::last_write_time(mcpplibs::os::fs::extended(*carried / "whole")) == laid) << "laid once";
        const std::vector<std::string> names{"animation.timeline", "formula.designer", "machine.designer", "part.designer", "scene.designer", "skeleton.designer", "status.bar", "vector.tools", "world.panel"};
        std::vector<std::string> told;
        const auto open = [&](std::vector<std::filesystem::path> plugins = {}) {
            told.clear();
            const auto began = std::chrono::steady_clock::now();
            auto opened = mstudio::Project::open({.directory = directory, .domains = every_domain(), .plugins = std::move(plugins), .carried = *carried, .told = [&](std::string_view what) { told.emplace_back(what); }});
            metric("open", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), "ms");
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
            return std::move(*opened);
        };
        {
            const auto project = open();
            for (const std::string& name : names) {
                const mstudio::PluginEntry* entry = project->plugins().find(name);
                expect(fatal(entry != nullptr)) << name;
                expect(entry->state == mstudio::PluginState::enabled || entry->state == mstudio::PluginState::active) << name << ": " << entry->why;
            }
            expect(told.empty()) << (told.empty() ? "" : told.front());
            const auto editors = project->studio().ask(R"({"op":"workbench.editors"})").data;
            expect(editors.contains("animation-timeline") && editors.contains("skeleton-designer")) << editors;
            expect(project->studio().ask(R"({"op":"workbench.area.open","editor":"vector-tools","side":"right"})").done);
            expect(project->plugins().find("vector.tools")->state == mstudio::PluginState::active) << "active once an area shows it";
        }
        // The person's own of the same name, found first.
        const auto own = directory / "plugins" / "vector";
        std::filesystem::create_directories(mcpplibs::os::fs::extended(own.parent_path()));
        std::filesystem::copy(mcpplibs::os::fs::extended(*carried / "vector"), mcpplibs::os::fs::extended(own), std::filesystem::copy_options::recursive);
        const auto project = open({directory / "plugins"});
        expect(told.empty() && project->plugins().find("vector.tools")->directory == own) << (told.empty() ? "" : told.front());
    };

    "a domain a program does not name is not there; one stopped says how it starts again"_test = [] {
        const auto directory = made();
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        editors::Studio& studio = (*opened)->studio();
        expect(!studio.ask(R"({"op":"describe","subject":"world"})").done && studio.ask(R"({"op":"describe","subject":"document"})").done);
        expect((*opened)->plugins().disable("hanim.documents").has_value());
        expect(!studio.ask(R"({"op":"tree","subject":"document","at":"bounce"})").done);
    };

    "what a project lists as installed runs where this user agreed to it: else it is found, said once, and waits for them"_test = [] {
        const auto directory = made();
        const auto plugin = directory / ".mstudio" / "plugins" / "reach";
        std::filesystem::create_directories(mcpplibs::os::fs::extended(plugin));
        const auto put = [](const std::filesystem::path& file, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(file, text).has_value())); };
        put(plugin / "reach.plugin.xdef.ts", R"(import { definePlugin } from "mstudio/define";
export default definePlugin({ name: "reach", version: "0.1.0", role: "service", tier: "script", catalogs: ["reach.ops.xdef.ts"], entry: "main.ts", effects: ["read"] });
)");
        put(plugin / "reach.ops.xdef.ts", R"(import { defineOps } from "mlibs/define";
export default defineOps({ product: "reach", module: "reach", namespace: "reach", doc: "One reading.", operations: [{ name: "reach.one", effect: "read", summary: "One", params: [], result: "json" }] });
)");
        put(plugin / "main.ts", R"(import { operation } from "mstudio/plugin";
operation("reach.one", () => 1);
)");
        const auto user = temp_dir() / "project-user" / "agreed-plugins.json";
        std::filesystem::remove(mcpplibs::os::fs::extended(user));
        std::vector<std::string> told;
        const auto open = [&] {
            told.clear();
            auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .installed = {"reach"}, .agreements = user,
                                                  .told = [&](std::string_view what) { told.emplace_back(what); }});
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
            return std::move(*opened);
        };
        {
            const auto project = open();
            expect(project->plugins().find("reach")->state == mstudio::PluginState::found) << "the project's own record is no agreement";
            expect(eq(std::ranges::count_if(told, [](const std::string& one) { return one.contains("`reach`") && one.contains("not agreed"); }), 1)) << told.size();
            expect(project->studio().told.peek().text.contains("reach")) << "the window says so";
            // The person enables it in the window: that is the agreement.
            const auto enabled = project->studio().ask(R"({"op":"workbench.plugin.enable","name":"reach"})");
            expect(enabled.done) << enabled.text;
        }
        const auto again = open();
        expect(again->plugins().find("reach")->state != mstudio::PluginState::found && told.empty()) << (told.empty() ? std::string() : told.front());
    };

    "the plugins a project is made of are found as it opens, their words with them, and run once a person enables them"_test = [] {
        const auto directory = made();
        const auto plugin = directory / "plugins" / "tally";
        std::filesystem::create_directories(mcpplibs::os::fs::extended(plugin));
        expect(fatal(mcpplibs::os::fs::write_atomic(plugin / "tally.plugin.xdef.json", R"({"$format":"plugin@1","plugin":{"name":"tally","version":"0.1.0","role":"view","tier":"script","contributes":{"cards":[{"id":"tally","view":"tally.view.xdef.ts"}],"messages":{"en":{"count":"So many"}}}}})").has_value()));
        std::vector<std::string> told;
        const auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .told = [&](std::string_view what) { told.emplace_back(what); }});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        const mstudio::PluginEntry* const found = (*opened)->plugins().find("tally");
        expect(fatal(found != nullptr)) << (told.empty() ? std::string("nothing told") : told.front());
        expect(found->state == mstudio::PluginState::found);
        expect(eq(omui::translate("tally.count", {}), std::string("So many")));
    };

    "what stops it is its error, what does not is told"_test = [] {
        const auto nowhere = mstudio::Project::open({.directory = temp_dir() / "nowhere", .domains = {mstudio::animation()}});
        expect(!nowhere && nowhere.error().contains("is no directory"));
        const auto directory = made();
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory / "plugins" / "broken"));
        expect(mcpplibs::os::fs::write_atomic(directory / "plugins" / "broken" / "broken.plugin.xdef.json", R"({"$format":"plugin@1","plugin":{"name":"broken"}})").has_value());
        std::vector<std::string> told;
        const auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .plugins = {directory / "plugins"}, .told = [&](std::string_view what) { told.emplace_back(what); }});
        expect(opened.has_value()) << (opened ? "" : opened.error());
        expect(!told.empty() && told.front().contains("broken.plugin.xdef.json")) << (told.empty() ? "nothing" : told.front());
        expect(mcpplibs::os::fs::write_atomic(directory / "studio.workbench.xdef.json", "{").has_value());
        expect(!mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}}).has_value()) << "a layout that does not read";
    };
}};
