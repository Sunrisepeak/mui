// One Dot opened as `mstudio open` opens its code, films and sounds (D-425): read whole; a step put into a shot by a
// passage of code, and taken back to the byte; a cue moved as a hand on the timeline moves it; a film's moment the
// pictures of its shots as their documents draw them.
import std;
import openas;
import meng.agent;
import meng.agent.documents.code;
import meng.cli;
import mlibs.image;
import meng.audio;
import hanim.document;
import mlibs.xdef.tool;
import meng.video;
import meng.video.tool;
import mlibs.json;
import mstudio.project.content;
import mrender.asset;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace code = meng::agent::documents::code;

namespace {

// One Dot, beside this package's modules: a test changes its own copy.
std::filesystem::path one_dot() {
    return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path().parent_path().parent_path() / "examples" / "one-dot";
}
std::filesystem::path copy_of(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "mstudio-content" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    for (const char* part : {"src", "assets", "mcpp.toml"})
        std::filesystem::copy(one_dot() / part, directory / part, std::filesystem::copy_options::recursive);
    return directory;
}
std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
// Every module of a project's src, by its path.
std::map<std::string, std::string> modules(const std::filesystem::path& directory) {
    std::map<std::string, std::string> out;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(directory / "src"))
        if (entry.is_regular_file()) out.emplace(entry.path().lexically_relative(directory).generic_string(), read(entry.path()));
    return out;
}

struct Opened {
    std::unique_ptr<mstudio::Plugin> documents;  // the shots' documents, where they are shared with the film
    std::unique_ptr<mstudio::Plugin> plugin;
    std::shared_ptr<agent::Changes> changes = std::make_shared<agent::Changes>();
    std::unique_ptr<agent::SubjectSession> session;
    [[nodiscard]] std::vector<agent::Subject*> subjects() const {
        std::vector<agent::Subject*> out = plugin->subjects();
        if (documents) out.append_range(documents->subjects());
        return out;
    }
    agent::Design& design(std::string_view name) {
        for (agent::Subject* subject : subjects())
            if (subject->name() == name) return *subject->design();
        std::abort();
    }
};
// `shared`: the film's shots drawn by their documents, as a window has them.
Opened open(const std::filesystem::path& directory, const std::shared_ptr<mstudio::Shared>& shared = {}) {
    Opened out;
    if (shared) out.documents = mstudio::animation({}, {}, shared).make(directory);
    out.plugin = mstudio::content(meng::cli::video_sources(), {}, shared).make(directory);
    out.session = std::make_unique<agent::SubjectSession>(out.subjects(), agent::SessionOptions{.actor = {openas::Kind::agent, "ada", {}}, .changes = out.changes});
    return out;
}

struct Said {
    bool done = false;
    std::string data, text;
};
Said ask(Opened& opened, const std::string& line) {
    Said out;
    opened.session->request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && out.data.empty()) out.data = root["data"].dump();
        if (root["kind"].text() == "error") out.text = root["text"].text().value_or("");
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

// A cue written out as a value of its own, put before the film's first (`cues/0` from then on): One Dot's cues come
// from functions of its code, which a hand on the timeline does not rewrite.
void add_cue(Opened& opened, std::string_view cue) {
    const std::string_view first = "      heard(\"fall\", \"falls\", 0.5),";
    const Said said = ask(opened, std::format(R"({{"op":"code.write","subject":"code","file":"src/film.ts","was":{},"now":{}}})",
                                              agent::json_text(first), agent::json_text(std::format("      {},\n{}", cue, first))));
    expect(fatal(said.done)) << said.text;
}
// The values a write's answer says it changed besides the one asked.
std::size_t changed_values(const Said& said) {
    auto read = mlibs::json::Document::parse(said.data, "set");
    expect(fatal(read.has_value())) << said.data;
    return read->root()["also"].items().size();
}

// The film's picture at a moment, small.
std::vector<std::byte> moment(Opened& opened, double seconds) {
    const auto picture = opened.design("film").preview({.at = "src/film.ts", .time = seconds, .scale = 0.125});
    expect(fatal(picture.has_value())) << (picture ? std::string() : picture.error());
    return {reinterpret_cast<const std::byte*>(picture->bytes.data()), reinterpret_cast<const std::byte*>(picture->bytes.data()) + picture->bytes.size()};
}
// The film's cues mixed (its music left out), one side of it: what its code gives now, evaluated afresh.
std::vector<float> cues_heard(const std::filesystem::path& directory) {
    code::Project project(directory, {{"hanim", std::string(hanim::document::typescript())}, {"meng/audio", std::string(meng::audio::typescript())}, {"meng/video", std::string(meng::video::typescript())}});
    const auto* now = project.now();
    expect(fatal(now != nullptr));
    const auto exported = std::ranges::find(now->contents.exports, std::string("src/film.ts"), &mlibs::ts::Export::address);
    expect(fatal(exported != now->contents.exports.end()));
    auto film = meng::video::tool::film_description(exported->data.snapshot(), "src/film.ts", directory, meng::cli::video_sources());
    expect(fatal(film.has_value())) << (film ? std::string() : film.error());
    film->laid.clear();
    const auto track = meng::video::soundtrack(*film, directory);
    expect(fatal(track.has_value())) << (track ? std::string() : track.error().front().text());
    std::vector<float> out;
    for (std::size_t at = 0; at < track->size(); at += 2) out.push_back((*track)[at]);
    return out;
}
// The span of a node in the film's time.
agent::TimeSpan span(Opened& opened, std::string_view node) {
    const auto time = opened.design("film").time("src/film.ts");
    expect(fatal(time.has_value())) << (time ? std::string() : time.error());
    const auto found = std::ranges::find(time->spans, node, &agent::TimeSpan::address);
    expect(fatal(found != time->spans.end())) << std::string(node);
    return *found;
}

// A film of two flat shots in a project of its own, the second coming in through a dissolve: at One Dot's size.
std::filesystem::path two_shots(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "mstudio-content" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory / "src");
    const auto write = [&](std::string_view file, std::string_view text) { std::ofstream(directory / file, std::ios::binary) << text; };
    write("mcpp.toml", "[package]\nname = \"two\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\", \"meng.video\"]\n"
                       "[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"\n");
    write("src/shots.ts", "import { animation } from \"hanim\";\n"
                          "export const first = animation({ size: [1920, 804], background: \"#102030\", objects: [{ id: \"dot\", shape: { circle: 60 }, fill: \"#ffffff\", at: [200, 400] }],\n"
                          "  program: { do: \"move_to\", object: \"dot\", to: [1700, 400], duration: 2 } });\n"
                          "export const second = animation({ size: [1920, 804], background: \"#804020\", objects: [{ id: \"box\", shape: { rect: [300, 200] }, fill: \"#3366cc\", at: [960, 402] }],\n"
                          "  program: { do: \"wait\", duration: 2 } });\n");
    write("src/film.ts", "import { film } from \"meng/video\";\nimport { first, second } from \"./shots\";\n"
                         "export default film({ size: [1920, 804], fps: 24, cut: [{ animation: first, seconds: 2 }, { animation: second, seconds: 2, dissolve: 0.5 }] });\n");
    return directory;
}
// A node's picture at a quarter of its size (480 × 201 of One Dot's).
agent::Picture quarter(Opened& opened, std::string_view subject, std::string_view at, double time) {
    auto picture = opened.design(subject).preview({.at = std::string(at), .time = time, .scale = 0.25});
    expect(fatal(picture.has_value())) << (picture ? std::string() : picture.error());
    return std::move(*picture);
}
mlibs::image::View view(const agent::Picture& picture) {
    return {reinterpret_cast<const std::uint8_t*>(picture.bytes.data()), static_cast<std::int32_t>(picture.width), static_cast<std::int32_t>(picture.height), static_cast<std::int32_t>(picture.width) * 4,
            mlibs::image::Alpha::premultiplied};
}

}  // namespace

static UTest cases{"mstudio.project.content", [] {
    "One Dot opened reads each asset once: its shots' documents, the film over them and a second copy of the domains take one reading"_test = [] {
        const auto directory = copy_of("read-once");
        // (A file written a moment ago is read again each time: these have stood.)
        for (const auto& entry : std::filesystem::directory_iterator(directory / "assets"))
            std::filesystem::last_write_time(entry.path(), std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));
        const std::uint64_t before = mrender::asset::readings().reads();
        const auto own = std::make_shared<mstudio::Shared>(), apart = std::make_shared<mstudio::Shared>();
        Opened window = open(directory, own), drawing = open(directory, apart);  // the second as the pictures' thread has it
        for (const double at : {1.0, 9.0, 17.0, 25.0}) {
            expect(!moment(window, at).empty());
            expect(!moment(drawing, at).empty());
        }
        expect(eq(mrender::asset::readings().reads() - before, std::uint64_t{1}));
    };

    "One Dot is read whole: its twelve shots, its music, every cue by name"_test = [] {
        const auto directory = copy_of("whole");
        const auto before = std::chrono::steady_clock::now();
        Opened opened = open(directory);
        agent::Design& film = opened.design("film");
        const auto films = film.children("");
        expect(fatal(films.has_value())) << (films ? std::string() : films.error());
        const auto cut = film.children("src/film.ts/cut");
        const auto cues = film.children("src/film.ts/cues");
        const auto laid = film.children("src/film.ts/laid");
        const auto time = film.time("src/film.ts");
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
        expect(fatal(cut.has_value() && cues.has_value() && laid.has_value() && time.has_value()));
        expect(eq(films->size(), std::size_t{2})) << "film and teaser";
        expect(eq(cut->size(), std::size_t{12}));
        std::string shots;
        for (const auto& shot : *cut) shots += shot.label + " ";
        expect(shots == "fall wake touch walk reveal missing run throws flight light gone home ") << shots;
        expect(eq(laid->size(), std::size_t{4})) << "the music, four parts of it";
        const auto bank = opened.design("sound").children("src/sounds.ts#bank");
        expect(fatal(bank.has_value())) << (bank ? std::string() : bank.error());
        for (const auto& cue : *cues)
            expect(std::ranges::any_of(*bank, [&](const agent::DesignNode& sound) { return sound.label == cue.label; })) << cue.label;
        std::string rows;
        for (const auto& one : time->spans)
            if (one.address.starts_with("src/film.ts/cut/")) rows += one.label + " ";
        expect(rows == shots) << "the timeline's row of pictures names them as the outline does: " << rows;
        const std::size_t timed = std::ranges::count_if(time->spans, [](const agent::TimeSpan& one) { return one.address.starts_with("src/film.ts/cues/"); });
        expect(eq(timed, cues->size()));
        std::println("One Dot opened: {} cues, {:.1f} s of film, read in {:.2f} s", cues->size(), time->duration, took);
    };

    "a step put into a shot by a passage of code: the shot alone changed, another picture, taken back to the byte"_test = [] {
        const auto directory = copy_of("step");
        Opened opened = open(directory);
        const double at = span(opened, "src/film.ts/cut/3").start + 1.5;  // in walk
        const auto was = moment(opened, at);
        const auto files = modules(directory);
        const auto asked = std::chrono::steady_clock::now();
        const Said said = ask(opened, std::format(R"({{"op":"code.write","subject":"code","file":"src/shots/walk.ts","was":{},"now":{}}})",
                                                  agent::json_text("      sequence(...steps),\n"),
                                                  agent::json_text("      sequence({ do: \"fade_out\", object: \"curve\", duration: 0.5 }),\n      sequence(...steps),\n")));
        const auto answered = std::chrono::steady_clock::now();
        expect(fatal(said.done)) << said.text;
        (void)moment(opened, at);
        std::println("One Dot: code.write of a shot answered in {:.2f} s, its first picture {:.2f} s after", std::chrono::duration<double>(answered - asked).count(),
                     std::chrono::duration<double>(std::chrono::steady_clock::now() - answered).count());
        const auto told = opened.changes->read({.since = 0, .subject = {}, .at = {}, .limit = 4096});
        expect(fatal(!told.empty()));
        for (const auto& one : told) expect(one.address.starts_with("src/shots/walk.ts")) << one.address;
        expect(moment(opened, at) != was) << "the curve is gone from the walk";
        const Said back = ask(opened, R"({"op":"undo"})");
        expect(fatal(back.done)) << back.text;
        expect(modules(directory) == files);
        expect(moment(opened, at) == was);
    };

    "a passage that does not read is refused, the files as they were"_test = [] {
        const auto directory = copy_of("broken");
        Opened opened = open(directory);
        const auto files = modules(directory);
        const Said said = ask(opened, R"({"op":"code.write","subject":"code","file":"src/shots/walk.ts","was":"sequence(...steps),","now":"sequence(...steps,"})");
        expect(!said.done && said.text.contains("walk.ts")) << said.text;
        expect(modules(directory) == files);
    };

    "the film's sound measured whole and between two moments, the two agreeing; a cue's gain seen where it sounds and nowhere else"_test = [] {
        const auto directory = copy_of("listen");
        Opened opened = open(directory);
        add_cue(opened, R"({ sound: "strikes", at: 20.25, gain: 3 })");
        const auto levels = [&](const std::string& request) {
            const Said said = ask(opened, request);
            expect(fatal(said.done)) << said.text;
            auto read = mlibs::json::Document::parse(said.data, "listen");
            expect(fatal(read.has_value())) << said.data;
            std::vector<double> out;
            for (const auto& level : read->root()["levels"].items()) out.push_back(level.number().value_or(-1000.0));
            return out;
        };
        const auto before = std::chrono::steady_clock::now();
        const auto whole = levels(R"({"op":"film.listen","subject":"film","node":"src/film.ts"})");
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
        expect(levels(R"({"op":"film.listen","subject":"film","node":"src/film.ts"})") == whole) << "twice unchanged, the same";
        expect(fatal(whole.size() == 65u || whole.size() == 64u)) << whole.size();
        const auto part = levels(R"({"op":"film.listen","subject":"film","node":"src/film.ts","at":20,"seconds":8})");
        expect(fatal(eq(part.size(), std::size_t{8})));
        for (std::size_t second = 0; second < part.size(); ++second) expect(eq(part[second], whole[20 + second])) << second;
        // The cue put in: made much quieter.
        const agent::TimeSpan at = span(opened, "src/film.ts/cues/0");
        expect(fatal(at.label == "strikes"));
        const Said set = ask(opened, R"({"op":"film.set","subject":"film","node":"src/film.ts/cues/0","property":"gain","value":0.1})");
        expect(fatal(set.done)) << set.text;
        expect(eq(changed_values(set), std::size_t{0})) << set.data;
        const auto after = levels(R"({"op":"film.listen","subject":"film","node":"src/film.ts"})");
        expect(fatal(eq(after.size(), whole.size())));
        // Its seconds: from where it begins to where it has rung out (its length and the room's tail).
        const auto begins = static_cast<std::size_t>(at.start), ends = static_cast<std::size_t>(at.end + 4);
        double inside = 0, outside = 0;
        std::string moved;
        for (std::size_t second = 0; second < whole.size(); ++second) {
            const double by = std::abs(after[second] - whole[second]);
            if (second >= begins && second <= ends) inside = std::max(inside, by);
            else outside = std::max(outside, by);
            if (by > 0.1) moved += std::format(" {}:{:.2f}", second, after[second] - whole[second]);
        }
        std::println("One Dot listened whole in {:.2f} s; the cue at {:.2f}..{:.2f} s, quieter: seconds moved{}", took, at.start, at.end, moved);
        expect(inside > 0.5) << inside;
        expect(outside <= 0.1) << moved;
        for (std::size_t second = 0; second < begins; ++second) expect(eq(after[second], whole[second])) << "nothing before it: " << second;
    };

    "a cue a function of the code makes: its `at` and `gain` changed in the call that made it alone, taken back to the byte"_test = [] {
        const auto directory = copy_of("call");
        Opened opened = open(directory);
        const auto files = modules(directory);
        const double strikes = span(opened, "src/film.ts/cues/1").start;
        const Said moved = ask(opened, R"({"op":"film.set","subject":"film","node":"src/film.ts/cues/0","property":"at","value":0.75})");
        expect(fatal(moved.done)) << moved.text;
        expect(eq(changed_values(moved), std::size_t{0})) << moved.data;
        const Said quieter = ask(opened, R"({"op":"film.set","subject":"film","node":"src/film.ts/cues/0","property":"gain","value":0.5})");
        expect(fatal(quieter.done)) << quieter.text;
        expect(eq(changed_values(quieter), std::size_t{0})) << quieter.data;
        const std::string film = read(directory / "src/film.ts");
        expect(film.contains(R"(heard("fall", "falls", 0.75, { gain: 0.5 }), heard("fall", "strikes", strikes, { gain: 0.36 }),)")) << film;
        expect(film.contains("({ sound, at: begins(shot) + after, ...more })")) << film;
        expect(eq(span(opened, "src/film.ts/cues/0").start, 0.75));
        expect(eq(span(opened, "src/film.ts/cues/1").start, strikes));
        for (int step = 0; step < 2; ++step) {
            const Said back = ask(opened, R"({"op":"undo"})");
            expect(fatal(back.done)) << back.text;
        }
        expect(modules(directory) == files);
    };

    "a cue moved by the timeline's request changes its `at` in film.ts alone, the sound has it at its new sample, taken back"_test = [] {
        const auto directory = copy_of("cue");
        Opened opened = open(directory);
        add_cue(opened, R"({ sound: "falls", at: 20.25 })");
        const auto files = modules(directory);
        const std::vector<float> was = cues_heard(directory);
        const agent::TimeSpan falls = span(opened, "src/film.ts/cues/0");
        expect(fatal(falls.label == "falls" && !falls.moves.empty()));
        std::string move = falls.moves;
        const std::string_view hole = R"({"$value":{}})";
        move.replace(move.find(hole), hole.size(), "20");
        const Said said = ask(opened, move);
        expect(fatal(said.done)) << said.text;
        expect(eq(changed_values(said), std::size_t{0})) << said.data;
        const auto after = modules(directory);
        for (const auto& [path, text] : after) expect(path == "src/film.ts" ? text != files.at(path) : text == files.at(path)) << path;
        expect(eq(span(opened, "src/film.ts/cues/0").start, 20.0));
        // At 48000 a second: nothing differs before its new sample (960000), and it sounds from there.
        const std::vector<float> moved = cues_heard(directory);
        expect(fatal(eq(moved.size(), was.size())));
        const auto first = std::ranges::mismatch(moved, was).in1 - moved.begin();
        expect(first >= 960000 && first < 960000 + 480) << first;
        const Said back = ask(opened, R"({"op":"undo"})");
        expect(fatal(back.done)) << back.text;
        expect(modules(directory) == files);
    };

    "a film's moment is its shots' own pictures, byte for byte, and through a dissolve the two mixed"_test = [] {
        const auto directory = two_shots("borrowed");
        Opened opened = open(directory, std::make_shared<mstudio::Shared>());
        const auto alone = quarter(opened, "film", "src/film.ts", 1.0);
        expect(eq(alone.width, 480u) && eq(alone.height, 201u));
        expect(alone.bytes == quarter(opened, "document", "src/shots.ts#first", 1.0).bytes);
        // 1.75 s, frame 42: the first at its frame 42, the second at its frame 6 (it comes in at 36), 7/13 of it over.
        const auto mixed = quarter(opened, "film", "src/film.ts", 1.75);
        const auto before = quarter(opened, "document", "src/shots.ts#first", 1.75), after = quarter(opened, "document", "src/shots.ts#second", 0.25);
        expect(before.bytes != after.bytes);
        std::string both(before.bytes.size(), '\0');
        meng::video::dissolved(view(before), view(after), 7.0f / 13.0f, std::span(reinterpret_cast<std::uint8_t*>(both.data()), both.size()));
        expect(mixed.bytes == both);
        // On the window's device: the shot's vectors, the one coming in while a dissolve is on its way, else the picture.
        const auto shared = std::make_shared<mstudio::Shared>();
        Opened window = open(directory, shared);
        double now = 100;
        const mstudio::Domain films = mstudio::content(meng::cli::video_sources(), {}, shared);
        films.clock(*window.plugin, [&now] { return now; });
        const auto drawer = films.draws->of(*window.plugin);
        const auto still = drawer("src/film.ts", 1.0);
        expect(fatal(still.has_value())) << (still ? std::string() : still.error());
        expect(eq(still->width, 1920.0) && eq(still->height, 804.0) && still->list != nullptr && !still->sharp);
        now += 1;
        const auto moving = drawer("src/film.ts", 1.75);
        expect(fatal(moving.has_value())) << (moving ? std::string() : moving.error());
        expect(moving->sharp) << "asked again once it stands";
        now += 1;
        expect(!drawer("src/film.ts", 1.75).has_value()) << "standing in a dissolve, the two mixed: its picture";
    };

    "a change of a shot shows in the film's preview as soon as in its document's"_test = [] {
        const auto directory = two_shots("changed");
        Opened opened = open(directory, std::make_shared<mstudio::Shared>());
        const auto was = quarter(opened, "film", "src/film.ts", 1.0);
        (void)quarter(opened, "document", "src/shots.ts#first", 1.0);
        const auto change = [&](std::string_view colour, std::string_view subject, std::string_view at) {
            const Said said = ask(opened, std::format(R"({{"op":"document.set","subject":"document","node":"src/shots.ts#first/objects/dot","property":"fill","value":"{}"}})", colour));
            expect(fatal(said.done)) << said.text;
            const auto asked = std::chrono::steady_clock::now();
            auto picture = quarter(opened, subject, at, 1.0);
            return std::pair{std::move(picture), std::chrono::duration<double>(std::chrono::steady_clock::now() - asked).count()};
        };
        const auto [document, document_took] = change("#ff0000", "document", "src/shots.ts#first");
        const auto [film, film_took] = change("#00ff00", "film", "src/film.ts");
        expect(film.bytes != was.bytes && film.bytes != document.bytes);
        expect(film.bytes == quarter(opened, "document", "src/shots.ts#first", 1.0).bytes);
        std::println("a shot changed: its document's picture {:.0f} ms after, the film's {:.0f} ms", document_took * 1000, film_took * 1000);
        expect(document_took < 0.2 && film_took < 0.2) << document_took << " " << film_took;
    };

    "what the project starts from leads: its subject first in the window"_test = [] {
        const auto directory = two_shots("leads");
        const auto shared = std::make_shared<mstudio::Shared>();
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation({}, {}, shared), mstudio::content(meng::cli::video_sources(), {}, shared)}, .record = false});
        expect(fatal(opened.has_value())) << (opened ? std::string() : opened.error());
        const auto subjects = (*opened)->studio().subjects();
        expect(fatal(subjects.size() > 2));
        expect(subjects[1]->name() == "film") << subjects[1]->name();
    };
}};
