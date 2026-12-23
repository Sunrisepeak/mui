// Catching up as a person meets it (D-445; the workbench window's design §6 item 5): an agent does 200 things while the
// person is away, over 100 seconds and over 30 minutes; back, they are offered the stretch, and pressed, its first picture
// is on screen. The recorded work is played by `mstudio serve`'s own subject, here in the window's process, so that what
// is timed is what the process beside the window does, but for its start. The times are printed; the pictures of the bar
// and of the film running are written beside the project, to be looked at.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import openas;
import meng.agent;
import mlibs.image;
import mlibs.quote;
import mrender.raster;
import omui.core;
import omui.view;
import omui.host.headless;
import mstudio.cli;
import mstudio.editors;
import mstudio.project;
import mstudio.project.works;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace fs = std::filesystem;

namespace {

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "objects": [{ "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] }],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
})json";

// The process that plays the work, in this one: what `mstudio serve` answers with.
class Hosted final : public agent::Session {
public:
    void request(std::string_view line, const agent::Reply& reply) override { session_.request(line, reply); }
    void poll() override { session_.poll(); }

private:
    mstudio::cli::Studio   played_;
    agent::SubjectSession  session_{std::vector<agent::Subject*>{&played_}, {.actor = {openas::Kind::program, "window", {}}}};
};

mstudio::work::Processes hosted() {
    return [](const fs::path&, const mstudio::work::Need&) -> std::unique_ptr<agent::Session> { return std::make_unique<Hosted>(); };
}

void keep(const mrender::raster::Surface& surface, const fs::path& file) {
    const mlibs::image::View view{reinterpret_cast<const std::uint8_t*>(surface.pixels().data()), surface.width(), surface.height(), surface.width() * 4, mlibs::image::Alpha::premultiplied};
    expect(mlibs::image::save_png(file, view).has_value()) << file.generic_string();
}

template <class Do>
double milliseconds(Do&& work) {
    const auto began = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
}

// Stills of a record at `moments` (seconds into its film), nothing of the participants in them, as one program that goes
// on from the last asks them (`walked`) or as a program each asks its own (which seeks).
std::vector<std::string> stills_of(const fs::path& record, const fs::path& project, std::span<const double> moments, bool walked) {
    std::vector<std::string> out;
    std::unique_ptr<Hosted> process;
    const fs::path picture = project.parent_path() / "still.png";
    for (const double at : moments) {
        if (!walked || !process) process = std::make_unique<Hosted>();
        std::string said;
        process->request(std::format(R"({{"op":"mstudio.work.still","work":{},"dir":{},"at":{},"out":{},"size":"640x400","shown":"off","device":"cpu"}})", mlibs::quote::json(mcpplibs::os::fs::utf8(record)),
                                     mlibs::quote::json(mcpplibs::os::fs::utf8(project)), at, mlibs::quote::json(mcpplibs::os::fs::utf8(picture))),
                         [&](std::string_view answered) { said += answered, said += '\n'; });
        out.push_back(mcpplibs::os::fs::read(picture).value_or(""));
        expect(fatal(out.back().size() > 1000u)) << at << said;
        std::error_code error;
        fs::remove(picture, error);
    }
    return out;
}

// A window with its person and one agent, over a project of one document.
struct Attended {
    fs::path                               directory;
    // (Ten frames a second: what is away is half an hour, drawn as it goes by.)
    omui::Headless                         window{[] {
        omui::HeadlessOptions options;
        options.size = {1152, 648};
        options.fps = {10, 1};
        return options;
    }()};
    double                                 skipped = 0;  // seconds what draws the cuts counts that the window does not draw
    std::unique_ptr<mstudio::Project>      project;
    std::unique_ptr<agent::SubjectSession> ada;
    float                                  where = 4;

    explicit Attended(std::string_view under) : directory(temp_dir() / "catching-up" / under / "project") {
        std::error_code error;
        fs::remove_all(directory.parent_path(), error);
        fs::create_directories(directory);
        expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
        // (What draws the cuts counts its ten minutes on the window's clock.)
        auto cuts = [this](const fs::path& of) -> mstudio::TimelinePictures { return mstudio::work::pictures(of, hosted(), [this] { return window.now().count() + skipped; }); };
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation({}, cuts), mstudio::works(hosted())}});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        project = std::move(*opened);
        project->attach(window.runtime());
        window.mount("main", mstudio::editors::window(project->studio()));
        const auto& books = project->workbench().governance();
        ada = std::make_unique<agent::SubjectSession>(project->studio().subjects(),
                                                      agent::SessionOptions{.actor = {openas::Kind::agent, "ada", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims,
                                                                            .clock = books.clock, .acts = books.acts});
        here();
    }
    ~Attended() {
        ada.reset();
        project->detach(window.runtime());
    }
    // The person's hand moves: they are at the window.
    void here() {
        window.move({where += 3, where});
        (void)window.advance(omui::seconds(1));
    }
    // The agent does `count` things, one every `gap` seconds.
    void works(int count, double gap) {
        constexpr std::array<std::string_view, 5> fills{"#3366ff", "#22aa66", "#aa3377", "#ddaa00", "#335577"};
        for (int number = 0; number < count; ++number) {
            (void)window.advance(omui::seconds(gap));
            const std::string change = number % 2 ? std::format(R"("property":"scale","value":{})", 1.0 + 0.05 * (number % 9 + 1))
                                                  : std::format(R"("property":"fill","value":"{}")", fills[static_cast<std::size_t>(number / 2) % fills.size()]);
            std::string said;
            ada->request(std::format(R"({{"op":"document.set","node":"bounce/objects/ball",{}}})", change), [&](std::string_view record) { said += record; });
            expect(fatal(said.contains(R"("exitCode":0)"))) << number << said;
        }
        (void)window.step();
    }
};

}  // namespace

static UTest cases{"mstudio.catching_up", [] {
    "a record with a look at itself in it plays: that step is told and not asked, and but for its mark the picture is the record's without it"_test = [] {
        Attended at("looked");
        at.works(5, 1.0);
        const fs::path record = at.project->record();
        expect(fatal(!record.empty()));
        const std::string file = mcpplibs::os::fs::utf8(record.filename()), name = file.substr(0, file.find(".requests"));
        (void)at.window.advance(omui::seconds(1));
        std::string said;
        at.ada->request(std::format(R"({{"op":"work.cut","record":{},"name":"mid"}})", mlibs::quote::json(name)), [&](std::string_view answered) { said += answered; });
        expect(fatal(said.contains(R"("exitCode":0)"))) << said;
        at.works(5, 1.0);

        // The same record with that one step taken out.
        const std::string whole = mcpplibs::os::fs::read(record).value_or("");
        std::string without;
        std::size_t taken = 0;
        for (std::size_t from = 0; from < whole.size();) {
            const std::size_t end = whole.find('\n', from) + 1;
            const std::string_view line = std::string_view(whole).substr(from, end - from);
            from = end;
            if (!line.contains("work.cut")) without += line;
            else {
                ++taken;
                expect(line.contains("\"act\":") && !line.contains("\"request\":")) << "kept as the act it was: " << line;
            }
        }
        expect(fatal(eq(taken, std::size_t{1}))) << whole;
        const fs::path other = record.parent_path() / "without.requests.jsonl";
        expect(fatal(mcpplibs::os::fs::write_atomic(other, without).has_value()));

        std::vector<double> moments;
        for (int number = 0; number < 12; ++number) moments.push_back(0.5 + number);
        const std::vector<std::string> walked = stills_of(record, at.directory, moments, true), sought = stills_of(record, at.directory, moments, false),
                                       plain = stills_of(other, at.directory, moments, true);
        for (std::size_t each = 0; each < moments.size(); ++each) {
            expect(walked[each] == plain[each]) << std::format("at {} s: not the picture of the record without the step", moments[each]);
            expect(sought[each] == walked[each]) << std::format("at {} s: the picture sought is not the one walked to", moments[each]);
        }
        expect(walked.front() != walked.back()) << "and something happens in it";
    };

    "200 acts while the person is away: offered, readied, and at the press the first picture is on screen"_test = [] {
        constexpr std::array<std::pair<std::string_view, double>, 2> stretches{{{"100-seconds", 0.5}, {"30-minutes", 9.0}}};
        for (const auto& [name, gap] : stretches) {
            Attended at(name);
            const fs::path pictures = at.directory.parent_path();
            // (The pictures to be looked at: the shorter stretch in a light window, the longer in a dark one.)
            if (gap > 1) expect(fatal(at.project->studio().ask(R"({"op":"workbench.settings.set","name":"window.appearance","value":"dark"})").done));
            // (A stretch of its own: the person is away from here on.)
            at.works(200, gap);
            const double offered = milliseconds([&] { at.here(); });
            expect(fatal(at.window.find("workbench.catchup.play").valid())) << name << "offered when they are back";
            // Readied while it is offered: the process started, the cut's first picture drawn.
            const double readied = milliseconds([&] {
                for (int frame = 0; frame < 30; ++frame) (void)at.window.advance(omui::seconds(1.0 / 30));
            });
            keep(at.window.pixels(), pictures / "offered.png");
            // Pressed: the first picture, then the first one of the film going on (its time past 0).
            const auto moves = [&] {
                const auto& running = at.project->studio().running.peek();
                return running && running->time > 0;
            };
            double warm = 0;
            const double going = milliseconds([&] {
                warm = milliseconds([&] {
                    expect(fatal(at.window.click("workbench.catchup.play")));
                    (void)at.window.step();
                });
                for (int frame = 0; frame < 300 && !moves(); ++frame) (void)at.window.advance(omui::seconds(1.0 / 30));
            });
            expect(fatal(moves())) << name;
            keep(at.window.pixels(), pictures / "pressed.png");
            // (200 acts half a second apart on one object are one burst to the director: a film of a few seconds, which
            // ends by itself; 9 s apart they are 200, pressed into 20 s, and stopped in the middle.)
            const bool brief = gap < 1;
            for (int frame = 0; frame < (brief ? 6 : 150); ++frame) (void)at.window.advance(omui::seconds(1.0 / 30));
            keep(at.window.pixels(), pictures / "playing.png");
            expect(fatal(at.window.find("workbench.catchup.stop").valid())) << name;
            if (brief) {
                for (int frame = 0; frame < 630 && at.window.find("workbench.catchup.stop").valid(); ++frame) (void)at.window.advance(omui::seconds(1.0 / 30));
            } else {
                expect(fatal(at.window.click("workbench.catchup.stop")));
            }
            // (What goes leaves as the theme moves it: looked for once the window is at rest.)
            (void)at.window.settle(omui::seconds(2));
            expect(!at.window.find("workbench.catchup.stop").valid() && !at.window.find("workbench.catchup.away").valid())
                << name << "back to now: playing " << at.project->studio().catching_up() << ", stop " << at.window.find("workbench.catchup.stop").valid() << ", offered "
                << (at.window.find("workbench.catchup.away").valid() ? std::string(at.window.text("workbench.catchup.away")) : std::string("nothing"));

            // Not pressed for ten minutes: what draws it is let go, and the press starts it again.
            at.works(200, gap);
            at.here();
            expect(fatal(at.window.find("workbench.catchup.play").valid())) << name;
            (void)at.window.advance(omui::seconds(1));
            at.skipped += 601;  // what draws it is let go
            (void)at.window.advance(omui::seconds(0.2));
            double cold = 0;
            const double restarted = milliseconds([&] {
                cold = milliseconds([&] {
                    expect(fatal(at.window.click("workbench.catchup.play")));
                    (void)at.window.step();
                });
                for (int frame = 0; frame < 300 && !moves(); ++frame) (void)at.window.advance(omui::seconds(1.0 / 30));
            });
            expect(fatal(moves())) << name;
            keep(at.window.pixels(), pictures / "pressed-cold.png");
            std::println("catching up, 200 acts over {}: offered {:.0f} ms (the cut made), readied {:.0f} ms (the first picture drawn beside), press to first picture {:.0f} ms, "
                         "to the film going on {:.0f} ms; after ten minutes unpressed {:.0f} ms and {:.0f} ms (the process's start not counted)\n  pictures: {}",
                         name, offered, readied, warm, going, cold, restarted, pictures.generic_string());
            expect(going < 1000.0) << name << going;
        }
    };
}};
