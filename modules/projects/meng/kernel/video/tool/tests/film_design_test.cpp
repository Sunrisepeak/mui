// A project's films as a subject (meng.video.tool.design): the tree of shots, pieces and cues; each value written where
// the code writes it and taken back to the byte; the timeline's rows and the requests that move a cue; a moment drawn by
// the film's own sources.
import std;
import openas;
import meng.agent;
import meng.agent.cts;
import meng.agent.documents.code;
import meng.audio;
import meng.video;
import meng.video.tool;
import meng.video.tool.design;
import mlibs.image;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
namespace contract = meng::agent::cts;
namespace vid = meng::video;
namespace tool = meng::video::tool;
namespace design = meng::video::tool::design;

namespace {

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

constexpr std::string_view manifest = "[package]\nname = \"p\"\nversion = \"0.1.0\"\n\n[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"\n";
constexpr std::string_view sounds = R"(import { sounds } from "meng/audio";

export const bank = sounds({
  tick: { layers: [{ wave: "sine", length: 0.2, pitch: 880 }] },
  tock: { layers: [{ wave: "sine", length: 0.3, pitch: 440 }] },
});
)";
constexpr std::string_view film = R"(import { film } from "meng/video";
import { bank } from "./sounds.ts";

const late = 1;

export default film({
  size: [64, 36],
  fps: 10,
  cut: [{ flat: "#ff0000", seconds: 1 }, { flat: "#00ff00", seconds: 1 }],
  audio: { sounds: bank, cues: [{ sound: "tick", at: 0.5 }, { sound: "tock", at: late + 0.5 }] },
});
)";

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "video-film-design" / name;
    std::filesystem::remove_all(directory);
    write(directory / "mcpp.toml", manifest);
    write(directory / "src" / "sounds.ts", sounds);
    write(directory / "src" / "film.ts", film);
    return directory;
}

// A source of the test's own: a flat colour ("#rrggbb"), its frames drawn in order alone, as an animation's are.
tool::Source flat() {
    struct Frames final : vid::FrameSource {
        std::vector<std::uint8_t> pixels;
        int width = 0, height = 0;
        std::int64_t next = 0;
        std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
            if (index != next) return std::unexpected(std::format("frames come in order (frame {} after {})", index, next - 1));
            ++next;
            return mlibs::image::View{pixels.data(), width, height, width * 4, mlibs::image::Alpha::premultiplied};
        }
    };
    return {.extent = {},
            .frames = [](const vid::Description& shot, const std::filesystem::path&, std::int64_t first) -> std::expected<std::unique_ptr<vid::FrameSource>, tool::Source::Refused> {
                auto made = std::make_unique<Frames>();
                made->next = first;
                made->width = shot.width, made->height = shot.height;
                made->pixels.assign(static_cast<std::size_t>(shot.width) * static_cast<std::size_t>(shot.height) * 4, 255);
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    std::uint8_t value = 0;
                    std::from_chars(shot.source.data() + 1 + 2 * channel, shot.source.data() + 3 + 2 * channel, value, 16);
                    for (std::size_t at = channel; at < made->pixels.size(); at += 4) made->pixels[at] = value;
                }
                return made;
            }};
}

std::unique_ptr<design::Films> films_of(const std::filesystem::path& directory) {
    auto project = std::make_shared<code::Project>(directory, std::vector<mlibs::ts::NamedModule>{{"meng/video", std::string(vid::typescript())}, {"meng/audio", std::string(meng::audio::typescript())}});
    tool::Sources sources;
    sources.kinds.emplace("flat", flat());
    return std::make_unique<design::Films>(std::move(project), std::move(sources));
}

struct Said {
    bool done = false;
    std::string data, code, text;
};
Said ask(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && out.data.empty()) out.data = root["data"].dump();
        if (root["kind"].text() == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

}  // namespace

static UTest cases{"meng.video.tool.design", [] {
    contract::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                  static int made = 0;
                                  return films_of(fresh(std::format("cts-{}", ++made)));
                              },
                              .address = "src/film.ts/cues/0",
                              .property = "at",
                              .value = "0.25",
                              .x = 10,
                              .y = 10,
                              .time = 0.5,
                              .drawn = "src/film.ts/cut/0"},
                             {.subject = "film"});

    "a cue moved by the timeline's request changes its time in the film's module alone, and is taken back to the byte"_test = [] {
        const auto directory = fresh("cue");
        const auto subject = films_of(directory);
        auto changes = std::make_shared<agent::Changes>();
        agent::SubjectSession session({subject.get()}, {.changes = changes});
        const Said time = ask(session, R"({"op":"time","subject":"film"})");
        auto rows = mlibs::json::Document::parse(time.data, "time");
        expect(fatal(rows.has_value())) << time.text;
        std::string moves;
        for (const auto& span : rows->root()["spans"].items())
            if (span["address"].text() == "src/film.ts/cues/1") moves = span["moves"].dump();
        const auto request = agent::fill(moves, {.value = "1.75", .parent = {}, .address = {}, .index = {}});
        expect(fatal(request.has_value())) << moves;
        const Said said = ask(session, *request);
        expect(fatal(said.done)) << said.text;
        const std::string now = read(directory / "src" / "film.ts");
        expect(now.contains("at: late + 0.75")) << "a number in the expression: " << now;
        expect(read(directory / "src" / "sounds.ts") == sounds);
        const Said props = ask(session, R"({"op":"props","subject":"film","at":"src/film.ts/cues/1"})");
        expect(props.data.contains(R"("value":1.75)")) << props.data;
        const Said back = ask(session, R"({"op":"undo"})");
        expect(back.done) << back.text;
        expect(read(directory / "src" / "film.ts") == film);
    };

    "the film's sound measured for one who cannot listen: a level a second, a stretch saying what the whole says, a cue's gain seen at its second alone"_test = [] {
        const auto directory = fresh("listen");
        const auto subject = films_of(directory);
        auto claims = std::make_shared<agent::Claims>();
        agent::SubjectSession session({subject.get()}, {.claims = claims, .clock = [] { return 1.0; }});
        // Listening is no write: a place another holds does not refuse it.
        expect(fatal(claims->claim({.part = "film/src/film.ts", .property = {}, .subtree = true, .intent = "cutting", .seconds = 60}, "agent:bo", 0).has_value()));
        const auto levels = [&](std::string_view request) {
            const Said said = ask(session, request);
            expect(fatal(said.done)) << said.text;
            auto read = mlibs::json::Document::parse(said.data, "listen");
            expect(fatal(read.has_value())) << said.data;
            std::vector<std::string> out;
            for (const auto& level : read->root()["levels"].items()) out.push_back(level.dump());
            return out;
        };
        const auto whole = levels(R"({"op":"film.listen","subject":"film","out":"out/film.wav"})");
        expect(fatal(eq(whole.size(), std::size_t{2})));
        expect(std::filesystem::exists(directory / "out" / "film.wav"));
        const auto second = levels(R"({"op":"film.listen","subject":"film","at":1,"seconds":1})");
        expect(fatal(eq(second.size(), std::size_t{1})));
        expect(second[0] == whole[1]) << second[0] << " " << whole[1];
        const Said past = ask(session, R"({"op":"film.listen","subject":"film","at":1,"seconds":5})");
        expect(!past.done && past.code == "invalid-argument") << past.text;
        const Said cue = ask(session, R"({"op":"film.listen","subject":"film","node":"src/film.ts/cues/0"})");
        expect(!cue.done) << cue.data;
        (void)claims->release("film/src/film.ts", {}, "agent:bo", false);
        const Said set = ask(session, R"({"op":"film.set","subject":"film","node":"src/film.ts/cues/0","property":"gain","value":0.25})");
        expect(fatal(set.done)) << set.text;
        const auto after = levels(R"({"op":"film.listen","subject":"film"})");
        expect(after[0] != whole[0] && after[1] == whole[1]) << after[0] << " " << after[1] << " was " << whole[0] << " " << whole[1];
    };

    "the moment seen is the shot's own picture, and another once its colour is changed"_test = [] {
        const auto directory = fresh("preview");
        const auto subject = films_of(directory);
        const auto before = subject->preview({.at = {}, .asset = {}, .time = 1.5, .format = {}, .scale = 1});
        expect(fatal(before.has_value())) << before.error();
        expect(before->width == 64u && before->height == 36u && static_cast<std::uint8_t>(before->bytes[1]) == 255) << "the second shot is green";
        // Any moment, in any order, as a hand on the timeline asks: the same again, one before, one further on.
        for (const double time : {1.5, 1.5, 0.5, 1.9, 1.2}) {
            const auto again = subject->preview({.at = {}, .asset = {}, .time = time, .format = {}, .scale = 1});
            expect(fatal(again.has_value())) << time << ": " << again.error();
            expect(static_cast<std::uint8_t>(again->bytes[time < 1 ? 0 : 1]) == 255) << time;
        }
        agent::SubjectSession session({subject.get()});
        const Said said = ask(session, R"({"op":"film.set","subject":"film","node":"src/film.ts/cut/1","property":"flat","value":"#0000ff"})");
        expect(fatal(said.done)) << said.text;
        const auto after = subject->preview({.at = {}, .asset = {}, .time = 1.5, .format = {}, .scale = 1});
        expect(fatal(after.has_value())) << after.error();
        expect(static_cast<std::uint8_t>(after->bytes[2]) == 255 && static_cast<std::uint8_t>(after->bytes[1]) == 0);
    };
}};
