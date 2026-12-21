// A world as one subject (the world plan §6; feature `world`): its document designed and played at the same
// addresses — `world.play` builds what the document says now and offers each entity's seat at the entity's address;
// a person sits in the hero, an agent in the guard (a character's seat, the preset `npc`: its senses), both through
// the kernel's `sit`; the hero walks; the document is changed while it plays and played again; `world.stop` ends it.
import std;
import openas;
import meng.agent;
import meng.agent.cts;
import mlibs.json;
import meng.runtime.world;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

constexpr std::string_view yard = R"({"$format":"world@2","world":{"settings":{"hz":60,"duration":4},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[20,0.5,20]},"at":[0,-0.5,0]},
  {"id":"hero","character":{"height":1.8,"radius":0.3},"at":[0,0.05,0],"seat":"player"},
  {"id":"guard","character":{},"at":[4,0.05,0],"seat":"npc"},
  {"id":"crate","shape":{"box":[0.5,0.5,0.5]},"at":[-3,0.5,0]}]}}
)";

// The world the catalogs' tasks name (`level`, its `crate`), with a hero to play.
constexpr std::string_view level = R"({"$format":"world@2","world":{"settings":{"hz":120},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[10,0.5,10]},"at":[0,-0.5,0]},
  {"id":"hero","character":{},"at":[0,0.05,0],"seat":"player"},
  {"id":"crate","shape":{"box":[0.5,0.5,0.5]},"at":[2,2,0]}]}}
)";

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "meng-runtime-world" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "yard.world.xdef.json", std::ios::binary) << yard;
    std::ofstream(directory / "level.world.xdef.json", std::ios::binary) << level;
    return directory;
}

struct Said {
    bool done = false;
    std::string code, text, data = "{}";
    [[nodiscard]] mlibs::json::Document json() const { return *mlibs::json::Document::parse(data, "data"); }
};
Said ask(agent::SubjectSession& session, std::string_view line) {
    Said out;
    bool given = false;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && !given) out.data = root["data"].dump(), given = true;
        if (root["kind"].text() == "error") out.code = root["code"].text().value_or(""), out.text = root["text"].text().value_or("");
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

std::string read_file(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

double x_of(const Said& seen, std::string_view id) {
    const auto document = seen.json();
    for (const auto& entity : document.root()["view"]["entities"].items())
        if (entity["id"].text() == id) return entity["at"][0].number().value_or(-1e9);
    return -1e9;
}

}  // namespace

static UTest cases{"runtime.world", [] {
    "the agent contract on the one subject, played: its catalog, guide and listing hold together"_test = [] {
        namespace contract = meng::agent::cts;
        const contract::Probe probe{
            .make = []() -> std::unique_ptr<agent::Subject> {
                auto world = std::make_unique<meng::runtime::World>(fresh("contract"));
                agent::SubjectSession session({world.get()});
                (void)ask(session, R"({"op":"world.play","node":"level"})");
                return world;
            },
            .read = R"({"op":"world.observe"})",
            .change = R"({"op":"world.step","steps":3})",
            .undo = R"({"op":"world.seek","frame":0})",
            .preview = R"({"op":"world.branch","steps":30,"axis":[1]})",
            .script = {R"({"op":"world.act","axis":[1]})", R"({"op":"world.step","steps":45})", R"({"op":"world.observe"})", R"({"op":"world.state"})"},
            .source = R"({"op":"world.get","node":"level/entities/crate"})",
        };
        contract::declare(probe, {.subject = "meng.runtime.world"});
    };

    "one subject: designed and played at the same addresses; a person and an agent seated alike; the document played again"_test = [] {
        meng::runtime::World world(fresh("one"));
        double now = 0;
        auto claims = std::make_shared<agent::Claims>();
        agent::SubjectSession person({&world}, {.actor = openas::Actor{openas::Kind::person, "ana", {}}, .claims = claims, .clock = [&] { return now; }});
        agent::SubjectSession npc({&world}, {.actor = openas::Actor{openas::Kind::agent, "npc", {}}, .claims = claims, .clock = [&] { return now; }});
        const auto names = world.operations();
        for (const std::string_view op : {"world.get", "world.set", "world.consequences", "world.play", "world.stop", "world.observe", "world.act", "world.step"})
            expect(std::ranges::contains(names, op, [](const auto& entry) { return entry.operation.name; })) << op;
        const Said early = ask(person, R"({"op":"world.observe"})");
        expect(early.code == "not-found" && early.text.contains("world.play")) << early.text;
        expect(ask(person, R"({"op":"world.get","node":"yard/entities/hero"})").done) << "designed while not played";

        const Said played = ask(person, R"({"op":"world.play","node":"yard"})");
        expect(fatal(played.done)) << played.text;
        expect(played.json().root()["seats"].size() == 2u && played.json().root()["seats"][1].text() == "yard/entities/guard") << played.data;
        expect(ask(person, R"({"op":"sit","subject":"world","at":"yard/entities/guard"})").code == "refused") << "the npc preset is for agents";
        expect(ask(person, R"({"op":"sit","subject":"world","at":"yard/entities/hero"})").done && ask(npc, R"({"op":"sit","subject":"world","at":"yard/entities/guard"})").done);
        const double before = x_of(ask(person, R"({"op":"world.observe"})"), "hero");
        expect(ask(person, R"({"op":"world.act","seat":"yard/entities/hero","axis":[1,0]})").done);
        expect(ask(npc, R"({"op":"world.act","seat":"yard/entities/hero","axis":[-1,0]})").code == "refused") << "the hero is the person's";
        expect(ask(npc, R"({"op":"world.step","steps":60})").done);
        const double after = x_of(ask(person, R"({"op":"world.observe"})"), "hero");
        expect(after - before > 2 && after - before < 3.1) << std::format("walked {} m in a second", after - before);
        const Said senses = ask(npc, R"({"op":"world.observe","seat":"yard/entities/guard"})");
        const auto sensed = senses.json();
        expect(sensed.root()["view"]["id"].text() == "guard" && sensed.root()["view"]["near"][0]["id"].text() == "hero") << senses.data;

        // The document changed while it plays: the play is the document as it was; played again, the change.
        expect(ask(person, R"({"op":"world.set","node":"yard/entities/crate","property":"at","value":[-6,0.5,0]})").done);
        expect(x_of(ask(person, R"({"op":"world.observe"})"), "crate") > -3.5);
        expect(ask(person, R"({"op":"world.play","node":"yard"})").done);
        expect(x_of(ask(person, R"({"op":"world.observe"})"), "crate") < -5.5);
        expect(ask(person, R"({"op":"world.act","seat":"yard/entities/hero","axis":[0,1]})").done) << "still seated: the kernel's book says so";
        expect(ask(person, R"({"op":"world.stop"})").done && !world.played().has_value() && world.seats().empty());
        expect(ask(person, R"({"op":"world.step"})").code == "not-found");
    };

    "a playtest: the hero's seat played on a copy by a script; the world's expectations held or not; nothing played or written"_test = [] {
        const auto directory = fresh("playtest");
        std::ofstream(directory / "trial.world.xdef.json", std::ios::binary) << R"({"$format":"world@2","world":{"settings":{"hz":60,"duration":2},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[20,0.5,20]},"at":[0,-0.5,0]},
  {"id":"hero","character":{},"at":[0,0.05,0],"seat":"player"}],
  "expectations":[{"id":"reaches","at":2,"of":"hero","value":"x","is":"above","than":4}]}})";
        const std::string before = read_file(directory / "trial.world.xdef.json");
        meng::runtime::World world(directory);
        agent::SubjectSession session({&world});
        const Said walked = ask(session, R"({"op":"world.playtest","node":"trial","seat":"hero","script":[{"step":0,"axis":[1,0]}]})");
        expect(fatal(walked.done)) << walked.text;
        expect(walked.json().root()["expectations"][0]["held"].boolean() == true) << walked.data;
        const Said idle = ask(session, R"({"op":"world.playtest","node":"trial","seat":"trial/entities/hero","script":[{"step":0,"axis":[1,0]},{"step":30,"axis":[0,0]}]})");
        expect(idle.json().root()["expectations"][0]["held"].boolean() == false) << "stopped after half a second: short of 4 m. " << idle.data;
        expect(ask(session, R"({"op":"world.playtest","node":"trial","seat":"ghost"})").code == "not-found");
        expect(!world.played().has_value() && read_file(directory / "trial.world.xdef.json") == before) << "nothing played, nothing written";
    };

    "the same play, the same bits: two plays of one document with the same actions end on one hash"_test = [] {
        const auto run = [](std::string_view name) {
            meng::runtime::World world(fresh(name));
            agent::SubjectSession session({&world});
            (void)ask(session, R"({"op":"world.play","node":"yard","pace":"lockstep"})");
            for (int turn = 0; turn < 6; ++turn) {
                (void)ask(session, std::format(R"({{"op":"world.act","axis":[{},{}]}})", turn % 2 ? -1 : 1, turn % 3 ? 0.5 : 0));
                (void)ask(session, R"({"op":"world.step","steps":10})");
            }
            return ask(session, R"({"op":"world.state"})").json().root()["hash"].text().value_or("");
        };
        const auto one = run("bits-1"), two = run("bits-2");
        expect(!one.empty() && one == two) << one << " " << two;
    };
}};
