// The work's record as a subject of the workbench (D-442): a session recorded and then read — who did what, at which
// moment, from what to what, nothing run —; a first cut made of it by another process (here a stand-in), one act of the
// cut hidden and taken back to the byte, a film cancelled that leaves no file, and the cut's picture asked one at a
// time.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.i18n;
import mlibs.i18n.cldr;
import mlibs.image;
import mlibs.json;
import mlibs.testing;
import meng.agent;
import openas;
import hanim.timeline;
import omui.host.headless;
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

std::string read(const fs::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }
bool there(const fs::path& file) {
    std::error_code error;
    return fs::exists(mcpplibs::os::fs::extended(file), error);
}
std::string utf8(const fs::path& file) { return mcpplibs::os::fs::generic_utf8(file); }

// What a stand-in for `mstudio serve` was asked, and what became of its processes.
struct Stand {
    int                      made = 0, ended = 0;
    std::vector<std::string> asked;  // each request's operation
    bool                     films_end = true;
    bool                     hold = false;  // its processes answer nothing: one still starting
};

// A process that answers at the next look at it, as one does that plays the work beside the window.
class StandIn final : public agent::Session {
public:
    explicit StandIn(std::shared_ptr<Stand> stand) : stand_(std::move(stand)) { ++stand_->made; }
    ~StandIn() override { ++stand_->ended; }

    void request(std::string_view line, const agent::Reply& reply) override {
        const auto parsed = mlibs::json::Document::parse(line, "request");
        expect(fatal(parsed.has_value()));
        const mlibs::json::Node root = parsed->root();
        const std::string op = root["op"].text().value_or("");
        stand_->asked.push_back(op);
        const fs::path out = mcpplibs::os::fs::from_utf8(root["out"].text().value_or(""));
        const fs::path work = mcpplibs::os::fs::from_utf8(root["work"].text().value_or(""));
        if (op == "mstudio.work.film" && !stand_->films_end) return;
        waiting_.push_back([op, out, work, reply] {
            if (op == "mstudio.work.cut") {
                namespace timeline = hanim::timeline;
                timeline::Timeline cut{.name = "cut"};
                cut.width = 64, cut.height = 32;
                cut.tracks.push_back({.name = "work", .kind = timeline::Kind::video, .muted = false, .clips = {}});
                cut.tracks.back().clips.push_back({.name = "", .source = utf8(work.lexically_relative(out.parent_path())), .at = 0, .length = mlibs::time::from_seconds(4)});
                expect(mcpplibs::os::fs::write_atomic(out, timeline::write_timeline(cut)).has_value());
            } else if (op == "mstudio.work.still") {
                const mlibs::image::Image picture{.width = 64, .height = 32, .alpha = mlibs::image::Alpha::straight, .rgba = std::vector<std::uint8_t>(64 * 32 * 4, 200)};
                expect(mlibs::image::save_png(out, mlibs::image::view(picture)).has_value());
            } else
                expect(mcpplibs::os::fs::write_atomic(out, "a film").has_value());
            reply(R"({"kind":"data","data":{"made":true}})");
            reply(R"({"kind":"result","exitCode":0})");
        });
    }
    void poll() override {
        if (stand_->hold) return;
        auto now = std::exchange(waiting_, {});
        for (const auto& answer : now) answer();
    }

private:
    std::shared_ptr<Stand>             stand_;
    std::vector<std::function<void()>> waiting_;
};

mstudio::work::Processes stand_ins(std::shared_ptr<Stand> stand) {
    return [stand](const fs::path&, const mstudio::work::Need&) -> std::unique_ptr<agent::Session> { return std::make_unique<StandIn>(stand); };
}

// A project with one session on record: the person set the ball's fill, and an agent set it again and looked at it.
struct Worked {
    fs::path    directory;
    std::string record;  // its name
};

Worked worked(std::string_view name) {
    const fs::path directory = temp_dir() / std::string(name);
    fs::remove_all(mcpplibs::os::fs::extended(directory));
    fs::create_directories(mcpplibs::os::fs::extended(directory));
    expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
    auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}});
    expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
    mstudio::Project& project = **opened;
    omui::Headless headless{omui::HeadlessOptions{}};
    project.attach(headless.runtime());
    fs::path record = project.record();
    headless.settle();
    expect(project.studio().ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#2266ff"})").done);
    (void)headless.step({}, omui::seconds(5));  // the agent's at 5 s and at 8 s of the session
    const auto& books = project.workbench().governance();
    agent::SubjectSession ada(project.studio().subjects(), {.actor = {openas::Kind::agent, "ada", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims,
                                                            .clock = books.clock, .acts = books.acts});
    ada.request(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#aa00ff","intent":"a colder ball"})", [](std::string_view) {});
    (void)headless.step({}, omui::seconds(8));
    ada.request(R"({"op":"props","subject":"document","at":"bounce/objects/ball"})", [](std::string_view) {});
    project.detach(headless.runtime());
    std::string stem = utf8(record.filename());
    stem.resize(stem.size() - std::string_view(".requests.jsonl").size());
    return {.directory = directory, .record = stem};
}

struct Opened {
    std::unique_ptr<mstudio::Project> project;
    mstudio::editors::Studio&         studio() { return project->studio(); }
    // The window's pump; whether an answer is still owed.
    bool pump() { return project->workbench().plugins().poll(); }
};
Opened reopened(const fs::path& directory, const std::shared_ptr<Stand>& stand) {
    auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation(), mstudio::works(stand_ins(stand))}, .record = false});
    expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
    return {.project = std::move(*opened)};
}

// The project's files by their names, what the workbench keeps of its own left out.
std::map<std::string, std::string> files_of(const fs::path& directory) {
    std::map<std::string, std::string> out;
    const fs::path root = mcpplibs::os::fs::extended(directory);  // the long spelling, as below: a test's directory is deep, and Windows has a limit
    for (auto entry = fs::recursive_directory_iterator(root); entry != fs::recursive_directory_iterator(); ++entry) {
        if (entry->path().filename() == ".mstudio") entry.disable_recursion_pending();
        else if (entry->is_regular_file()) out.emplace(utf8(entry->path().lexically_relative(root)), read(entry->path()));
    }
    return out;
}

// A project in its window, its person at it and an agent beside them; a timeline's pictures drawn by stand-ins.
struct Attended {
    std::shared_ptr<Stand>            stand = std::make_shared<Stand>();
    omui::Headless                    window{[] {
        omui::HeadlessOptions options;
        options.size = {1152, 648};
        return options;
    }()};
    std::unique_ptr<mstudio::Project>              project;
    std::unique_ptr<agent::SubjectSession>         ada;
    float                                          where = 4;
    double                                         skipped = 0;  // seconds what draws the cuts counts that the window does not draw

    explicit Attended(const fs::path& directory, bool panes = false) {
        // Each language's way of counting, as an application carries it (omui.sdk adds it to a window of its own).
        omui::languages().edit([](mlibs::i18n::Library& library) { mlibs::i18n::cldr::add_to(library); });
        // (What draws the cuts counts its ten minutes on the window's clock.)
        auto cuts = [this](const fs::path& of) -> mstudio::TimelinePictures { return mstudio::work::pictures(of, stand_ins(stand), [this] { return window.now().count() + skipped; }); };
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation({}, cuts), mstudio::works(stand_ins(stand))}, .panes = panes});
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
    void colour(std::string_view fill) {
        ada->request(std::format(R"({{"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"{}"}})", fill), [](std::string_view) {});
        (void)window.advance(omui::seconds(1));
    }
    // Two minutes with nothing from the person, then their hand again. (The frames between are drawn: a frame asked at a
    // time of its own is followed by frames at their count's time, which is earlier.)
    void back_after_two_minutes() {
        (void)window.advance(omui::seconds(120));
        here();
    }
    std::string layout() { return project->studio().ask(R"({"op":"workbench.layout.get"})").data; }
    bool shows(std::string_view id) { return window.find(id).valid(); }
};

}  // namespace

UTest cases{"mstudio.project.works", [] {
    "a session in which nothing was done is no work: none is left when it ends, and one left by a process that fell over is not listed"_test = [] {
        const Worked work = worked("works-idle");
        const auto records = [&] {
            std::size_t count = 0;
            for (const auto& entry : fs::directory_iterator(mcpplibs::os::fs::extended(work.directory / ".mstudio" / "work"))) count += utf8(entry.path().filename()).ends_with(".requests.jsonl");
            return count;
        };
        {
            // A window opened and closed again.
            auto opened = mstudio::Project::open({.directory = work.directory, .domains = {mstudio::animation()}});
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
            omui::Headless headless{omui::HeadlessOptions{}};
            (*opened)->attach(headless.runtime());
            headless.settle();
            (*opened)->detach(headless.runtime());
        }
        expect(records() == 1u) << records();
        // What one that fell over left: the header alone.
        expect(fatal(mcpplibs::os::fs::write_atomic(work.directory / ".mstudio" / "work" / "2000-01-01T00-00-00Z.requests.jsonl",
                                                    R"({"$format":"requests@1","work":{"began":"2000-01-01T00:00:00Z","files":{}}})"
                                                    "\n")
                         .has_value()));
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const auto list = open.studio().ask(R"({"op":"work.list"})");
        expect(fatal(list.done)) << list.text;
        expect(list.data.contains(work.record) && !list.data.contains("2000-01-01T00-00-00Z")) << list.data;
        const auto tree = open.studio().ask(R"({"op":"tree","subject":"work","depth":1})");
        expect(fatal(tree.done)) << tree.text;
        expect(tree.data.contains(work.record) && !tree.data.contains("2000-01-01T00-00-00Z")) << tree.data;
    };

    "a record reads as who did what, when and why, and nothing is run to read it"_test = [] {
        const Worked work = worked("works-read");
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const std::string document = read(work.directory / "bounce.animation.xdef.json");

        const auto list = open.studio().ask(R"({"op":"work.list"})");
        expect(fatal(list.done)) << list.text;
        expect(list.data.contains(std::format(R"("name":"{}")", work.record)) && list.data.contains(R"("acts":3)")) << list.data;

        const auto tree = open.studio().ask(std::format(R"({{"op":"tree","subject":"work","at":"{}","depth":2}})", work.record));
        expect(fatal(tree.done)) << tree.text;
        for (const std::string_view line : {"person:you · 1 act", "agent:ada · 2 acts", "#1 · document.set", "#2 · document.set", "#3 · props"}) expect(tree.data.contains(line)) << line << tree.data;

        const auto set = open.studio().ask(std::format(R"({{"op":"props","subject":"work","at":"{}/agent:ada/#2"}})", work.record));
        expect(fatal(set.done)) << set.text;
        for (const std::string_view said : {"\"set\"", "bounce/objects/ball", "\"fill\"", "#2266ff", "#aa00ff", "a colder ball", "\"done\""}) expect(set.data.contains(said)) << said << set.data;

        const auto time = open.studio().ask(std::format(R"({{"op":"time","subject":"work","at":"{}"}})", work.record));
        expect(fatal(time.done)) << time.text;
        for (const std::string_view said : {"agent:ada", "person:you", "#3 props"}) expect(time.data.contains(said)) << said << time.data;

        expect(stand->made == 0) << "no process";
        expect(read(work.directory / "bounce.animation.xdef.json") == document) << "no file";
    };

    "what others changed since a participant's last act, and a cut of that stretch alone"_test = [] {
        const Worked work = worked("works-since");
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const auto missed = open.studio().ask(R"({"op":"work.since","participant":"person:you"})");
        expect(fatal(missed.done)) << missed.text;
        expect(missed.data.contains(R"("count":1)") && missed.data.contains("agent:ada") && missed.data.contains(R"("act":2)")) << missed.data;
        expect(open.studio().ask(R"({"op":"work.since","participant":"agent:ada"})").data.contains(R"("count":0)"));
        expect(open.studio().ask(R"({"op":"work.since","participant":"agent:nobody"})").data.contains(R"("count":2)"));

        // Or from a moment: when they left.
        expect(open.studio().ask(R"({"op":"work.since","participant":"person:you","from":6})").data.contains(R"("count":0)"));

        // The stretch from 4 s to 6 s of the record: what was done in it, from the record alone.
        const auto cut = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"part","from":4,"to":6}})", work.record));
        expect(fatal(cut.done)) << cut.text;
        const auto part = hanim::timeline::read_timeline(read(work.directory / "part.timeline.xdef.json"), "part.timeline.xdef.json");
        expect(fatal(part.has_value()));
        const double in = mlibs::time::to_seconds(part->tracks.front().clips.front().in);
        expect(part->tracks.front().clips.front().at == 0 && in >= 3.9 && in <= 4.1) << in;
        expect(open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"none","from":100,"to":101}})", work.record)).code == openas::error_code::invalid_argument);
    };

    "a cut is made at once from the record alone, with no camera; its undo takes it away"_test = [] {
        const Worked work = worked("works-cut");
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const fs::path cut = work.directory / "first.timeline.xdef.json";

        const auto asked = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        expect(fatal(asked.done && !asked.later)) << asked.text;
        expect(stand->made == 0) << "no process";
        const auto made = hanim::timeline::read_timeline(read(cut), "first.timeline.xdef.json");
        expect(fatal(made.has_value()));
        const auto camera = std::ranges::find(made->tracks, "camera", &hanim::timeline::Track::name);
        expect(fatal(camera != made->tracks.end()));
        expect(camera->clips.empty()) << "the camera is worked out as it is played";
        expect(made->tracks.front().name == "work" && made->tracks.front().clips.front().source.ends_with(std::format("{}.requests.jsonl", work.record)));

        const auto again = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        expect(!again.done && again.code == openas::error_code::refused) << again.code << again.text;

        const auto undone = open.studio().ask(R"({"op":"undo"})");
        expect(undone.done) << undone.text;
        expect(!there(cut));

        const auto quick = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"quick","within":1}})", work.record));
        expect(fatal(quick.done)) << quick.text;
        const auto within = hanim::timeline::read_timeline(read(work.directory / "quick.timeline.xdef.json"), "quick.timeline.xdef.json");
        expect(within.has_value() && mlibs::time::to_seconds(within->duration()) <= 1 && hanim::timeline::check(*within).empty());
    };

    "a cut at a pace chosen — as made, as shown, evenly —, the record not a byte changed by any"_test = [] {
        const Worked work = worked("works-pace");
        const fs::path record = work.directory / ".mstudio" / "work" / (work.record + ".requests.jsonl");
        // As the window would say it, after the step's line: the agent's colour of 5 s was on screen at 20 s.
        const auto read_before = agent::read_requests(read(record), "session");
        expect(fatal(read_before.has_value())) << (read_before ? "" : read_before.error());
        const auto step = std::ranges::find_if(read_before->requests, [](const agent::Requested& one) { return one.by.kind == openas::Kind::agent && !one.request.empty(); });
        expect(fatal(step != read_before->requests.end() && step->fact > 0u));
        const double made = step->at;
        std::ofstream(mcpplibs::os::fs::extended(record), std::ios::binary | std::ios::app) << std::format("{{\"at\":20,\"shown\":{{\"fact\":{},\"began\":20,\"ended\":21}}}}\n", step->fact);
        const std::string bytes = read(record);

        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const auto cut = [&](std::string_view name, std::string_view pace) {
            const auto asked = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"{}"{}}})", work.record, name,
                                                             pace.empty() ? std::string() : std::format(R"(,"pace":"{}")", pace)));
            expect(fatal(asked.done)) << asked.text;
            const std::string file = std::string(name) + ".timeline.xdef.json";
            const auto made_cut = hanim::timeline::read_timeline(read(work.directory / file), file);
            expect(fatal(made_cut.has_value()));
            expect(hanim::timeline::check(*made_cut).empty()) << name;
            return *made_cut;
        };
        const auto film_at = [&](const hanim::timeline::Timeline& one) {
            return mlibs::time::to_seconds(hanim::timeline::film_time(one, mlibs::time::from_seconds(made)).value_or(-mlibs::time::flicks_per_second));
        };
        const auto directed = cut("directed", ""), real = cut("real", "real"), shown = cut("shown", "shown"), even = cut("even", "even");
        expect(std::abs(film_at(real) - made) < 0.02) << film_at(real) << " " << made;
        expect(std::abs(film_at(shown) - 20) < 0.02) << film_at(shown);
        expect(film_at(directed) < made) << "the wait before it is pressed: " << film_at(directed);
        expect(even.duration() < real.duration() && real.duration() < shown.duration());
        expect(read(record) == bytes) << "the record is read, never changed";
        expect(!open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"fast","pace":"fast"}})", work.record)).done);
    };

    "the passing cut is no part of the history: it is made over itself, taken away by what it holds, and gone at the next opening"_test = [] {
        const Worked work = worked("works-passing");
        const auto stand = std::make_shared<Stand>();
        const fs::path cut = work.directory / ".catch-up.timeline.xdef.json";
        const std::string ask = std::format(R"({{"op":"work.cut","record":"{}","name":".catch-up"}})", work.record);
        {
            Opened open = reopened(work.directory, stand);
            const auto first = open.studio().ask(ask);
            expect(fatal(first.done)) << first.text;
            expect(there(cut) && open.studio().ask(ask).done) << "made again over what is there";
            const auto sources = open.studio().ask(R"({"op":"sources","subject":"project"})");
            expect(fatal(sources.done)) << sources.text;
            expect(sources.data.contains("bounce.animation.xdef.json") && !sources.data.contains(".catch-up")) << sources.data;
            expect(!open.studio().ask(R"({"op":"undo"})").done) << "nothing of it to take back";
            const auto data = mlibs::json::Document::parse(open.studio().ask(ask).data, "cut");
            expect(fatal(data.has_value()));
            const std::string hash = data->root()["hash"].text().value_or("");
            const auto taken = open.studio().ask(std::format(R"({{"op":"work.restore","files":[{{"file":".catch-up.timeline.xdef.json","text":null,"left":"{}"}}]}})", hash));
            expect(taken.done) << taken.text;
            expect(!there(cut));
            expect(open.studio().ask(ask).done);
        }
        const Opened next = reopened(work.directory, stand);
        expect(!there(cut)) << "a window that left it behind: gone at the next opening";
    };

    "an act of a cut hidden, or moved another way, and taken back gives both files their bytes"_test = [] {
        for (const bool project : {false, true}) {
            const Worked work = worked(project ? "works-act-project" : "works-act");
            // In a project, the cut is in its data/, its table below it: what stands in data/ itself is the window's.
            if (project) std::ofstream(mcpplibs::os::fs::extended(work.directory / "mcpp.toml")) << "[package]\nname = \"film\"\nversion = \"0.1.0\"\n";
            const std::string at = project ? "data/" : "", tables = project ? "data/cuts/" : "";
            const auto stand = std::make_shared<Stand>();
            Opened open = reopened(work.directory, stand);
            const fs::path cut = work.directory / (at + "first.timeline.xdef.json"), table = work.directory / (tables + "first.acts.xdef.json");
            (void)open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
            open.pump();
            const std::string plain = read(cut);
            expect(fatal(!plain.empty()));

            const auto hidden = open.studio().ask(R"({"op":"work.act","cut":"first","act":2,"hidden":true})");
            expect(fatal(hidden.done)) << hidden.text;
            expect(read(table).contains(R"("#2":"none")")) << read(table);
            const std::string held = read(cut);
            expect(held != plain && held.contains("\"" + tables + "first.acts.xdef.json\"")) << held;

            const auto moved = open.studio().ask(R"({"op":"work.act","cut":"first","act":1,"hand":"press"})");
            expect(fatal(moved.done)) << moved.text;
            expect(read(table).contains(R"("#1":{"hand":"press"})") && read(table).contains(R"("#2":"none")")) << read(table);
            expect(read(cut) == held) << "the clip that holds the table is there already";

            const std::string both = read(table);
            const auto refused = open.studio().ask(R"({"op":"work.act","cut":"first","act":2,"hand":"no such hand at all"})");
            expect(!refused.done);
            expect(!open.studio().ask(R"({"op":"work.act","cut":"first","act":9,"hidden":true})").done);
            expect(read(table) == both) << "a refusal writes nothing";

            expect(open.studio().ask(R"({"op":"undo"})").done);
            expect(read(table).contains(R"("#2":"none")") && !read(table).contains(R"("#1")")) << read(table);
            expect(open.studio().ask(R"({"op":"undo"})").done);
            expect(!there(table)) << "there was none";
            expect(read(cut) == plain) << "its bytes";
        }
    };

    "an act of a cut whose table is elsewhere in the project: written there and taken back; a file that is no table is left as it is"_test = [] {
        const Worked work = worked("works-act-elsewhere");
        Opened open = reopened(work.directory, std::make_shared<Stand>());
        const fs::path cut = work.directory / "first.timeline.xdef.json", styles = work.directory / "styles";
        (void)open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        open.pump();
        expect(fatal(open.studio().ask(R"({"op":"work.act","cut":"first","act":2,"hidden":true})").done));
        const std::string own = read(cut);
        constexpr std::string_view table = "first.acts.xdef.json";
        fs::create_directories(mcpplibs::os::fs::extended(styles));
        // The clip names another's file: what a cut received from someone may say.
        const auto naming = [&](std::string_view file, std::string_view text) {
            std::string other = own;
            other.replace(other.find(table), table.size(), file);
            std::ofstream(mcpplibs::os::fs::extended(cut)) << other;
            std::ofstream(mcpplibs::os::fs::extended(work.directory / std::string(file))) << text;
        };
        const std::string calm = R"({"$format":"acts@1","acts":{"#1":"none"}})";
        naming("styles/calm.acts.xdef.json", calm);
        const auto written = open.studio().ask(R"({"op":"work.act","cut":"first","act":2,"hand":"press"})");
        expect(fatal(written.done)) << written.text;
        expect(read(styles / "calm.acts.xdef.json").contains(R"("#2":{"hand":"press"})")) << read(styles / "calm.acts.xdef.json");
        const auto undone = open.studio().ask(R"({"op":"undo"})");
        expect(undone.done && read(styles / "calm.acts.xdef.json") == calm) << undone.text;
        const std::string drawn = R"({"version":1,"size":[10,10],"objects":[]})";
        naming("styles/ball.animation.xdef.json", drawn);
        const auto refused = open.studio().ask(R"({"op":"work.act","cut":"first","act":2,"hand":"press"})");
        expect(!refused.done && refused.text.contains("not a table")) << refused.text;
        expect(read(styles / "ball.animation.xdef.json") == drawn);
    };

    "two hundred quick changes by one participant to one object are watched, not flashed by, and the caption says how many"_test = [] {
        const fs::path directory = temp_dir() / "works-burst";
        fs::remove_all(mcpplibs::os::fs::extended(directory));
        fs::create_directories(mcpplibs::os::fs::extended(directory));
        expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
        std::string record;
        {
            auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}});
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
            mstudio::Project& project = **opened;
            omui::Headless headless{omui::HeadlessOptions{}};
            project.attach(headless.runtime());
            record = utf8(project.record().filename());
            headless.settle();
            const auto& books = project.workbench().governance();
            agent::SubjectSession ada(project.studio().subjects(), {.actor = {openas::Kind::agent, "ada", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims,
                                                                    .clock = books.clock, .acts = books.acts});
            for (int number = 0; number < 200; ++number) {
                (void)headless.step({}, omui::seconds(2 + 0.5 * number));
                ada.request(std::format(R"({{"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#{:02x}66ff"}})", number), [](std::string_view) {});
            }
            project.detach(headless.runtime());
        }
        record.resize(record.size() - std::string_view(".requests.jsonl").size());
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(directory, stand);
        const auto asked = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"burst"}})", record));
        expect(fatal(asked.done && !asked.later)) << asked.text;
        const auto cut = hanim::timeline::read_timeline(read(directory / "burst.timeline.xdef.json"), "burst.timeline.xdef.json");
        expect(fatal(cut.has_value()));
        mlibs::time::Flicks watched = 0;
        for (const hanim::timeline::Track& track : cut->tracks)
            if (track.name == "work")
                for (const hanim::timeline::Clip& clip : track.clips)
                    if (clip.name == "agent:ada") watched += clip.length;
        // A hundred seconds of it: pressed, and on screen long enough to be seen.
        const double seconds = mlibs::time::to_seconds(watched);
        expect(seconds >= 1.2 && seconds <= 6) << seconds;
        const auto captions = std::ranges::find(cut->tracks, "captions", &hanim::timeline::Track::name);
        expect(fatal(captions != cut->tracks.end() && captions->clips.size() == 1u));
        expect(captions->clips.front().name == "×200") << captions->clips.front().name;
        expect(mlibs::time::to_seconds(captions->clips.front().length) >= 1.2);
    };

    "a film is a job: cancelled, its process ends and there is no file; else it says what it wrote"_test = [] {
        const Worked work = worked("works-film");
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        (void)open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        open.pump();
        open.pump();

        stand->films_end = false;
        const auto film = open.studio().ask(R"({"op":"work.film","cut":"first"})");
        expect(fatal(film.done)) << film.text;
        expect(film.data.contains(R"("job":1)") && film.data.contains(R"("state":"running")")) << film.data;
        open.pump();
        expect(open.studio().ask(R"({"op":"work.job","job":1})").data.contains(R"("state":"running")"));
        const int ended = stand->ended;
        const auto cancelled = open.studio().ask(R"({"op":"work.cancel","job":1})");
        expect(cancelled.done && cancelled.data.contains(R"("state":"cancelled")")) << cancelled.text << cancelled.data;
        expect(stand->ended == ended + 1) << "its process ended";
        expect(!there(work.directory / "out" / "first.webp"));
        expect(!open.studio().ask(R"({"op":"work.cancel","job":1})").done) << "it runs no more";

        stand->films_end = true;
        expect(open.studio().ask(R"({"op":"work.film","cut":"first","out":"out/again.webm","fps":30})").done);
        open.pump();
        const auto made = open.studio().ask(R"({"op":"work.job","job":2})");
        expect(made.data.contains(R"("state":"done")")) << made.data;
        expect(there(work.directory / "out" / "again.webm"));
        expect(!open.studio().ask(R"({"op":"work.film","cut":"first","out":"../outside.webm"})").done);
    };

    "a record and a cut of it open in the window as any design does: among the project's, an act with its values, who acted when, the cut's picture"_test = [] {
        const Worked work = worked("works-window");
        const fs::path pictures = mlibs::testing::scratch_dir("mstudio-works");  // kept, to be looked at
        const auto stand = std::make_shared<Stand>();
        auto opened = mstudio::Project::open(
            {.directory = work.directory,
             .domains = {mstudio::animation({}, [stand](const fs::path& project) -> mstudio::TimelinePictures { return mstudio::work::pictures(project, stand_ins(stand)); }), mstudio::works(stand_ins(stand))},
             .panes = true,
             .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        mstudio::editors::Studio& studio = project.studio();
        omui::Headless window{[] {
            omui::HeadlessOptions options;
            options.size = {1280, 800};
            return options;
        }()};
        project.attach(window.runtime());
        window.mount("main", mstudio::editors::window(studio));
        window.settle();
        (void)studio.ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        project.workbench().plugins().poll();
        studio.refresh();
        for (const std::string_view request : {R"({"op":"workbench.area.open","editor":"timeline","beside":"preview","side":"bottom","id":"when"})",
                                               R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"what"})"})
            expect(studio.ask(request).done) << request;
        window.settle();
        const auto designs = studio.designs();
        expect(std::ranges::contains(designs, "work") && std::ranges::contains(designs, "timeline")) << designs.size();

        // The record: a row for each who acted, and one act's values where any node's are.
        expect(studio.show("work", work.record).done);
        expect(studio.ask(std::format(R"({{"op":"select","subject":"work","at":["{}/agent:ada/#2"]}})", work.record)).done);
        window.settle();
        const std::string rows = window.text("timeline.when.tracks", "rows");
        expect(rows.contains("agent:ada") && rows.contains("person:you")) << rows;
        expect(window.text("properties.what.at") == "#2" && window.bounds("properties.what.why").width > 0) << window.text("properties.what.at");
        expect(window.save_png(pictures / "record.png").has_value());

        // Its cut: a timeline as any other, its picture the work's, drawn elsewhere and here a moment later.
        expect(studio.show("timeline", "first").done);
        for (int turn = 0; turn < 4; ++turn) {
            project.workbench().plugins().poll();
            studio.refresh();
            window.settle();
        }
        expect(std::ranges::contains(stand->asked, "mstudio.work.still")) << stand->asked.size();
        const auto shown = studio.ask(R"({"op":"preview","subject":"timeline","at":"first","time":0})");
        expect(shown.done && shown.data.contains(R"("width":64)")) << shown.text << shown.data.substr(0, 200);
        expect(window.save_png(pictures / "cut.png").has_value());
        project.detach(window.runtime());
    };

    "a cut's picture: blank until it is drawn, one asked at a time, the latest moment next; a timeline of no work is not its to draw"_test = [] {
        const Worked work = worked("works-picture");
        const auto stand = std::make_shared<Stand>();
        {
            Opened open = reopened(work.directory, stand);
            (void)open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
            open.pump();
        }
        const std::string cut = read(work.directory / "first.timeline.xdef.json");
        const int made = stand->made;
        {
            double now = 0;  // the clock by which the process ends unasked
            const mstudio::work::Pictures pictures = mstudio::work::pictures(work.directory, stand_ins(stand), [&now] { return now; });
            const auto at = [&](double time) { return pictures.draw("first", cut, {.at = "first", .asset = {}, .time = time, .format = {}, .scale = 1}); };
            stand->asked.clear();
            // The stand-in answers at the next look at it, which the call itself is: a picture is there at once, or soon.
            auto first = at(0.5);
            expect(fatal(first.has_value())) << (first ? "" : first.error());
            for (int turn = 0; turn < 3 && first->pending; ++turn) first = at(0.5);
            expect(!first->pending && first->width == 64 && first->height == 32 && first->format == agent::rgba8);
            expect(first->bytes.size() == std::size_t{64} * 32 * 4 && static_cast<std::uint8_t>(first->bytes.front()) == 200);
            expect(stand->asked.size() == 1u) << "kept, not asked again";
            expect(at(0.5).has_value() && stand->asked.size() == 1u);

            // It ends by its own rule: not asked for ten minutes, or its cut gone; a picture asked starts it again.
            const int ended = stand->ended;
            now = 599, pictures.look();
            expect(stand->ended == ended) << "kept while it was asked of late";
            now = 600, pictures.look();
            expect(stand->ended == ended + 1) << "not asked for ten minutes";
            expect(at(0.7).has_value() && stand->made == made + 2) << "started again";
            pictures.look();
            expect(stand->ended == ended + 1);
            std::filesystem::remove(mcpplibs::os::fs::extended(work.directory / "first.timeline.xdef.json"));
            pictures.look();
            expect(stand->ended == ended + 2) << "its cut is gone";

            const auto plain = pictures.draw("made", hanim::timeline::write_timeline({.name = "made"}), {.at = "made", .asset = {}, .time = 0, .format = {}, .scale = 1});
            expect(!plain.has_value() && plain.error().contains("no cut of work")) << (plain ? "" : plain.error());
        }
        expect(stand->made == made + 2) << "one process at a time, kept";
        expect(stand->ended == stand->made) << "and none left";
    };

    "back after a while, what others did is offered, played in the preview and put away: the window and the files as they were"_test = [] {
        const Worked work = worked("works-window");
        const fs::path cut = work.directory / ".catch-up.timeline.xdef.json";
        Attended at(work.directory);
        at.colour("#00ff00");
        expect(!at.shows("workbench.catchup.away")) << "they are here";
        at.back_after_two_minutes();
        expect(fatal(at.shows("workbench.catchup.away"))) << at.window.text("workbench.told");
        expect(at.window.text("workbench.catchup.away") == "Away 2 min, 1 change") << at.window.text("workbench.catchup.away");
        expect(there(cut));
        omui::languages().request({*mlibs::i18n::Locale::parse("zh-Hans")});
        (void)at.window.advance(omui::seconds(0.5));
        expect(at.window.text("workbench.catchup.away") == "离开 2 分钟，1 处改动") << at.window.text("workbench.catchup.away");
        omui::languages().request({*mlibs::i18n::Locale::parse("en")});
        (void)at.window.advance(omui::seconds(0.5));

        const std::string layout = at.layout();
        std::map<std::string, std::string> files = files_of(work.directory);
        files.erase(".catch-up.timeline.xdef.json");
        expect(fatal(at.window.click("workbench.catchup.play")));
        (void)at.window.advance(omui::seconds(0.2));
        expect(at.project->studio().catching_up());
        expect(at.window.text("workbench.catchup.playing") == "Catching up");
        expect(at.layout().contains(".catch-up")) << at.layout();
        (void)at.window.advance(omui::seconds(1));
        const std::string moment(at.window.text("preview.preview.run.time"));
        expect(!moment.empty() && !moment.starts_with("00.00")) << "the preview's bar goes with the film: " << moment;
        at.colour("#00ffff");  // someone goes on while it plays
        (void)at.window.advance(omui::seconds(25));  // (at most 20 s of film)
        expect(!at.project->studio().catching_up() && !at.shows("workbench.catchup.playing") && !at.shows("workbench.catchup.away"));
        expect(at.layout() == layout) << at.layout() << "\n" << layout;
        expect(!there(cut));
        std::map<std::string, std::string> after = files_of(work.directory);
        expect(after["bounce.animation.xdef.json"].contains("#00ffff")) << "what was done meanwhile stays";
        after.erase("bounce.animation.xdef.json"), files.erase("bounce.animation.xdef.json");
        expect(after == files);

        // Escape, part way; then not looked at; then nothing to tell.
        (void)at.window.advance(omui::seconds(1));
        at.here();
        at.colour("#ff0000");
        at.back_after_two_minutes();
        expect(fatal(at.window.click("workbench.catchup.play")));
        (void)at.window.advance(omui::seconds(0.2));
        at.window.key(omui::Key::escape);
        (void)at.window.advance(omui::seconds(0.5));
        expect(!at.project->studio().catching_up() && !there(cut));
        expect(at.layout() == layout) << at.layout();

        at.colour("#ff00ff");
        at.back_after_two_minutes();
        expect(fatal(at.window.click("workbench.catchup.dismiss")));
        (void)at.window.advance(omui::seconds(0.5));
        expect(!at.shows("workbench.catchup.away") && !there(cut));
        expect(at.stand->ended == at.stand->made) << at.stand->made << " made, " << at.stand->ended << " ended";

        at.back_after_two_minutes();
        expect(!at.shows("workbench.catchup.away")) << "nobody else changed anything";
    };

    "ten minutes unpressed, the press shows the first picture with the drawer not asked, and no moment is passed over while it starts again"_test = [] {
        const Worked work = worked("works-cold");
        Attended at(work.directory);
        at.colour("#00ff00");
        at.back_after_two_minutes();
        expect(fatal(at.shows("workbench.catchup.play"))) << at.window.text("workbench.told");
        (void)at.window.advance(omui::seconds(1));  // drawn while it is offered
        mstudio::editors::Studio& studio = at.project->studio();
        const auto kept = studio.missed_picture(".catch-up", 0);
        expect(fatal(kept != nullptr)) << at.stand->made;
        const int ended = at.stand->ended;
        at.skipped = 600;
        (void)at.window.advance(omui::seconds(1));
        expect(at.stand->ended == ended + 1) << "what drew it was let go";

        const int made = at.stand->made;
        at.stand->hold = true;
        expect(fatal(at.window.click("workbench.catchup.play")));
        (void)at.window.step();
        expect(at.stand->made == made) << "shown with what draws it not asked";
        const auto shown = studio.picture(".catch-up", 0, 2, "timeline");
        expect(fatal(shown.has_value()));
        expect(*shown == kept) << "at any scale, the one kept";

        // It is slow to start: the film waits at its beginning, then goes on from there.
        (void)at.window.advance(omui::seconds(2));
        expect(at.stand->made == made + 1);
        const auto moment = [&] { return studio.running.peek() ? studio.running.peek()->time : -1.0; };
        expect(moment() == 0) << moment();
        at.stand->hold = false;
        double last = 0, widest = 0;
        for (int frame = 0; frame < 30; ++frame) {
            (void)at.window.advance(omui::seconds(1.0 / 30));
            widest = std::max(widest, moment() - last), last = moment();
        }
        expect(last > 0.5 && widest < 0.1) << std::format("at {} s after a second, the widest step {} s", last, widest);
    };

    "what is done while the film plays reaches the project at once, and is offered the next time they are back"_test = [] {
        const Worked work = worked("works-meanwhile");
        Attended at(work.directory);
        at.colour("#00ff00");
        at.back_after_two_minutes();
        expect(fatal(at.window.click("workbench.catchup.play")));
        (void)at.window.advance(omui::seconds(0.2));
        at.colour("#00ffff");
        expect(read(work.directory / "bounce.animation.xdef.json").contains("#00ffff")) << "done at once, on the project the film plays a copy of";
        at.window.key(omui::Key::escape);
        (void)at.window.advance(omui::seconds(0.5));
        expect(fatal(!at.project->studio().catching_up()));
        // Gone again: the film did not show what was done while it played, so the stretch begins where the film did.
        at.back_after_two_minutes();
        expect(fatal(at.shows("workbench.catchup.away")));
        expect(at.window.text("workbench.catchup.away") == "Away 2 min, 1 change") << at.window.text("workbench.catchup.away");
    };

    "closed while it plays: the passing cut is gone, what drew it has ended, and the person's layout on disk is as it was"_test = [] {
        const Worked work = worked("works-closed");
        const fs::path cut = work.directory / ".catch-up.timeline.xdef.json", kept = work.directory / ".mstudio" / "workbench.json";
        auto at = std::make_unique<Attended>(work.directory, true);
        const auto stand = at->stand;
        expect(at->project->studio().ask(R"({"op":"workbench.area.maximize","area":"preview"})").done);
        at->colour("#00ff00");
        at->back_after_two_minutes();
        (void)at->window.advance(omui::seconds(1));  // (at rest: kept)
        const std::string layout = read(kept);
        expect(fatal(!layout.empty())) << "the person has a layout of their own";
        expect(fatal(at->window.click("workbench.catchup.play")));
        (void)at->window.advance(omui::seconds(1));
        expect(at->project->studio().catching_up() && there(cut) && stand->made > stand->ended);
        expect(read(kept) == layout) << "not the person's to keep while it plays";
        at.reset();
        expect(!there(cut)) << "its passing cut";
        expect(eq(stand->ended, stand->made)) << "what drew it";
        expect(read(kept) == layout) << read(kept) << "\n" << layout;
    };
}};
