// A project's banks and music as a subject (meng.audio.design): the data's own lists and objects as nodes, each value
// written where the code writes it, a sound heard by its measures.
import std;
import openas;
import meng.agent;
import meng.agent.cts;
import meng.agent.documents.code;
import meng.audio;
import meng.audio.design;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
namespace contract = meng::agent::cts;
namespace design = meng::audio::design;

namespace {

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

constexpr std::string_view manifest = "[package]\nname = \"p\"\nversion = \"0.1.0\"\n\n[package.metadata.openmui.entries]\nsounds = \"src/sounds.ts\"\n";
constexpr std::string_view sounds = R"(import { sounds } from "meng/audio";

const low = 220;

export const bank = sounds({
  tick: { layers: [{ wave: "sine", length: 0.5, pitch: low * 4, gain: 0.5 }, { wave: "noise", length: 0.3, gain: 0.1 }] },
  tock: { layers: [{ wave: "square", length: 0.4, pitch: low }] },
});
)";

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "audio-design" / name;
    std::filesystem::remove_all(directory);
    write(directory / "mcpp.toml", manifest);
    write(directory / "src" / "sounds.ts", sounds);
    return directory;
}

std::unique_ptr<design::Sounds> sounds_of(const std::filesystem::path& directory) {
    return std::make_unique<design::Sounds>(
        std::make_shared<code::Project>(directory, std::vector<mlibs::ts::NamedModule>{{"meng/audio", std::string(meng::audio::typescript())}}));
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

static UTest cases{"meng.audio.design", [] {
    contract::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                  static int made = 0;
                                  return sounds_of(fresh(std::format("cts-{}", ++made)));
                              },
                              .address = "src/sounds.ts#bank/tick/layers/0",
                              .property = "gain",
                              .value = "0.25"},
                             {.subject = "sound"});

    "a sound is heard by its measures, or written to a WAV below the project"_test = [] {
        const auto directory = fresh("render");
        const auto subject = sounds_of(directory);
        agent::SubjectSession session({subject.get()});
        const Said measured = ask(session, R"({"op":"sound.render","subject":"sound","node":"src/sounds.ts#bank/tick"})");
        expect(fatal(measured.done)) << measured.text;
        expect(measured.data.contains("\"true_peak_dbtp\":-") && measured.data.contains("\"loudness_lufs\":-")) << measured.data;
        const Said written = ask(session, R"({"op":"sound.render","subject":"sound","node":"src/sounds.ts#bank/tock","out":"out/tock.wav"})");
        expect(written.done && std::filesystem::exists(directory / "out" / "tock.wav")) << written.text;
        const Said outside = ask(session, R"({"op":"sound.render","subject":"sound","node":"src/sounds.ts#bank/tock","out":"../tock.wav"})");
        expect(!outside.done && outside.code == "invalid-argument") << outside.code << " " << outside.text;
        const Said drive = ask(session, R"({"op":"sound.render","subject":"sound","node":"src/sounds.ts#bank/tock","out":"D:tock.wav"})");
        expect(!drive.done && drive.code == "invalid-argument") << drive.code << " " << drive.text;
    };

    "hearing is no write: a sound another holds is still rendered"_test = [] {
        const auto subject = sounds_of(fresh("held"));
        auto claims = std::make_shared<agent::Claims>();
        agent::SubjectSession session({subject.get()}, {.claims = claims, .clock = [] { return 1.0; }});
        expect(fatal(claims->claim({.part = "sound/src/sounds.ts#bank/tick", .property = {}, .subtree = true, .intent = "tuning", .seconds = 60}, "agent:bo", 0).has_value()));
        const Said heard = ask(session, R"({"op":"sound.render","subject":"sound","node":"src/sounds.ts#bank/tick"})");
        expect(heard.done) << heard.text;
        const Said written = ask(session, R"({"op":"sound.set","subject":"sound","node":"src/sounds.ts#bank/tick/layers/0","property":"length","value":0.3})");
        expect(!written.done && written.code == "refused") << written.text;
    };

    "a pitch written as an expression is changed by one number in it, and taken back to the byte"_test = [] {
        const auto directory = fresh("pitch");
        const auto subject = sounds_of(directory);
        agent::SubjectSession session({subject.get()});
        const Said said = ask(session, R"({"op":"sound.set","subject":"sound","node":"src/sounds.ts#bank/tick/layers/0","property":"pitch","value":1760})");
        expect(fatal(said.done)) << said.text;
        expect(read(directory / "src" / "sounds.ts").contains("low * 8")) << read(directory / "src" / "sounds.ts");
        const Said back = ask(session, R"({"op":"undo"})");
        expect(back.done) << back.text;
        expect(read(directory / "src" / "sounds.ts") == sounds);
    };
}};
