// The work's record as a subject of the workbench (D-442): a session recorded and then read — who did what, at which
// moment, from what to what, nothing run —; a first cut made of it by another process (here a stand-in), one act of the
// cut hidden and taken back to the byte, a film cancelled that leaves no file, and the cut's picture asked one at a
// time.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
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
    return fs::exists(file, error);
}
std::string utf8(const fs::path& file) { return mcpplibs::os::fs::generic_utf8(file); }

// What a stand-in for `mstudio serve` was asked, and what became of its processes.
struct Stand {
    int                      made = 0, ended = 0;
    std::vector<std::string> asked;  // each request's operation
    bool                     films_end = true;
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
    fs::remove_all(directory);
    fs::create_directories(directory);
    expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
    auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}});
    expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
    mstudio::Project& project = **opened;
    omui::Headless headless{omui::HeadlessOptions{}};
    project.attach(headless.runtime());
    fs::path record = project.record();
    headless.settle();
    expect(project.studio().ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#2266ff"})").done);
    const auto& books = project.workbench().governance();
    agent::SubjectSession ada(project.studio().subjects(), {.actor = {openas::Kind::agent, "ada", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims,
                                                            .clock = books.clock, .acts = books.acts});
    ada.request(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#aa00ff","intent":"a colder ball"})", [](std::string_view) {});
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

}  // namespace

UTest cases{"mstudio.project.works", [] {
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
        for (const std::string_view line : {"person:you · 1 acts", "agent:ada · 2 acts", "#1 · document.set", "#2 · document.set", "#3 · props"}) expect(tree.data.contains(line)) << line << tree.data;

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

        // The stand-in's cut is 4 s of the record at its own pace: the stretch from 1 s to 3 s of it is 2 s of film.
        (void)open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"part","from":1,"to":3}})", work.record));
        open.pump();
        const auto part = hanim::timeline::read_timeline(read(work.directory / "part.timeline.xdef.json"), "part.timeline.xdef.json");
        expect(fatal(part.has_value()));
        expect(part->duration() == mlibs::time::from_seconds(2)) << mlibs::time::to_seconds(part->duration());
        expect(part->tracks.front().clips.front().at == 0 && part->tracks.front().clips.front().in == mlibs::time::from_seconds(1));
    };

    "a cut is made by another process, its undo takes it away"_test = [] {
        const Worked work = worked("works-cut");
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const fs::path cut = work.directory / "first.timeline.xdef.json";

        const auto asked = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        expect(asked.later) << asked.text;
        expect(!there(cut)) << "the window did not wait";
        open.pump();
        expect(there(cut));
        expect(stand->asked == std::vector<std::string>{"mstudio.work.cut"});
        open.pump();
        expect(stand->ended == stand->made) << "its process ends with it";

        const auto again = open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        expect(!again.done && again.code == "exists") << again.code << again.text;

        const auto undone = open.studio().ask(R"({"op":"undo"})");
        expect(undone.done) << undone.text;
        expect(!there(cut));
    };

    "an act of a cut hidden, or moved another way, and taken back gives both files their bytes"_test = [] {
        const Worked work = worked("works-act");
        const auto stand = std::make_shared<Stand>();
        Opened open = reopened(work.directory, stand);
        const fs::path cut = work.directory / "first.timeline.xdef.json", table = work.directory / "first.acts.xdef.json";
        (void)open.studio().ask(std::format(R"({{"op":"work.cut","record":"{}","name":"first"}})", work.record));
        open.pump();
        const std::string plain = read(cut);
        expect(fatal(!plain.empty()));

        const auto hidden = open.studio().ask(R"({"op":"work.act","cut":"first","act":2,"hidden":true})");
        expect(fatal(hidden.done)) << hidden.text;
        expect(read(table).contains(R"("#2":"none")")) << read(table);
        const std::string held = read(cut);
        expect(held != plain && held.contains("first.acts.xdef.json")) << held;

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
        expect(!there(work.directory / "boards" / "first.webp"));
        expect(!open.studio().ask(R"({"op":"work.cancel","job":1})").done) << "it runs no more";

        stand->films_end = true;
        expect(open.studio().ask(R"({"op":"work.film","cut":"first","out":"boards/again.webm","fps":30})").done);
        open.pump();
        const auto made = open.studio().ask(R"({"op":"work.job","job":2})");
        expect(made.data.contains(R"("state":"done")")) << made.data;
        expect(there(work.directory / "boards" / "again.webm"));
        expect(!open.studio().ask(R"({"op":"work.film","cut":"first","out":"../outside.webm"})").done);
    };

    "a record and a cut of it open in the window as any design does: among the project's, an act with its values, who acted when, the cut's picture"_test = [] {
        const Worked work = worked("works-window");
        const fs::path pictures = mlibs::testing::scratch_dir("mstudio-works");  // kept, to be looked at
        const auto stand = std::make_shared<Stand>();
        auto opened = mstudio::Project::open(
            {.directory = work.directory,
             .domains = {mstudio::animation({}, [stand](const fs::path& project) -> mstudio::TimelinePictures { return mstudio::work::pictures(project, stand_ins(stand)); }), mstudio::works(stand_ins(stand))},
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
            const mstudio::work::Pictures pictures = mstudio::work::pictures(work.directory, stand_ins(stand));
            const auto at = [&](double time) { return pictures("first", cut, {.at = "first", .asset = {}, .time = time, .format = {}, .scale = 1}); };
            stand->asked.clear();
            // The stand-in answers at the next look at it, which the call itself is: a picture is there at once, or soon.
            auto first = at(0.5);
            expect(fatal(first.has_value())) << (first ? "" : first.error());
            for (int turn = 0; turn < 3 && first->sharp; ++turn) first = at(0.5);
            expect(!first->sharp && first->width == 64 && first->height == 32 && first->format == agent::rgba8);
            expect(first->bytes.size() == std::size_t{64} * 32 * 4 && static_cast<std::uint8_t>(first->bytes.front()) == 200);
            expect(stand->asked.size() == 1u) << "kept, not asked again";
            expect(at(0.5).has_value() && stand->asked.size() == 1u);

            const auto plain = pictures("made", hanim::timeline::write_timeline({.name = "made"}), {.at = "made", .asset = {}, .time = 0, .format = {}, .scale = 1});
            expect(!plain.has_value() && plain.error().contains("no cut of work")) << (plain ? "" : plain.error());
        }
        expect(stand->made == made + 1) << "one process, kept";
        expect(stand->ended == stand->made) << "and ended with the pictures";
    };
}};
