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
import mlibs.delivery;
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

double x_of(const Said& seen, std::string_view id, std::size_t axis = 0) {
    const auto document = seen.json();
    for (const auto& entity : document.root()["view"]["entities"].items())
        if (entity["id"].text() == id) return entity["at"][axis].number().value_or(-1e9);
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

    "the participant contract (WO16): a player, a character and a developer — one identity, one decision, one book; lockstep; the episode replays"_test = [] {
        namespace contract = meng::agent::cts;
        contract::declare_participant(
            {
                .make = []() -> std::unique_ptr<agent::Subject> { return std::make_unique<meng::runtime::World>(fresh("participant")); },
                .start = R"({"op":"world.play","node":"yard"})",
                .lockstep = R"({"op":"world.play","node":"yard","pace":"lockstep"})",
                .player = "yard/entities/hero",
                .npc = "yard/entities/guard",
                .act = R"({"op":"world.act","seat":{"$address":{}},"axis":[1,0]})",
                .observe = R"({"op":"world.observe","seat":{"$address":{}}})",
                .step = R"({"op":"world.step","steps":1})",
                .developer = "yard/entities/crate",
                .write = R"({"op":"world.set","node":"yard/entities/crate","property":"at","value":[-3,1.5,0]})",
                .replay = R"({"op":"world.replay"})",
            },
            {.subject = "meng.runtime.world"});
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

    "an empty seat plays itself by its behaviour; a person who sits takes it over; who leaves gives it back"_test = [] {
        const auto directory = fresh("behavior");
        std::ofstream(directory / "beat.world.xdef.json", std::ios::binary) << R"({"$format":"world@2","world":{"settings":{"hz":60,"duration":4},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[20,0.5,20]},"at":[0,-0.5,0]},
  {"id":"guard","character":{},"at":[0,0.05,0],"seat":"player","behavior":"patrol"}]}})";
        std::ofstream(directory / "patrol.system.xdef.json", std::ios::binary)
            << R"({"$format":"system@1","system":{"name":"patrol","reads":["at_x","move_x"],"writes":["move_x"],"each":{"$function":"each(e) { e.move_x = e.at_x > 2 ? -1 : e.at_x < -2 ? 1 : (e.move_x == 0 ? 1 : e.move_x); }"}}})";
        meng::runtime::World world(directory);
        double now = 0;
        auto claims = std::make_shared<agent::Claims>();
        agent::SubjectSession person({&world}, {.actor = openas::Actor{openas::Kind::person, "ana", {}}, .claims = claims, .clock = [&] { return now; }});
        expect(fatal(ask(person, R"({"op":"world.play","node":"beat"})").done));
        double most = -1e9, least = 1e9;
        for (int turn = 0; turn < 48; ++turn) {
            (void)ask(person, R"({"op":"world.step","steps":5})");
            const double at = x_of(ask(person, R"({"op":"world.observe"})"), "guard");
            most = std::max(most, at), least = std::min(least, at);
        }
        expect(most > 1.8 && least < -1.8 && most < 2.6 && least > -2.6) << std::format("it walked between {} and {}", least, most);
        expect(ask(person, R"({"op":"sit","subject":"world","at":"beat/entities/guard"})").done);
        (void)ask(person, R"({"op":"world.act","seat":"beat/entities/guard","axis":[0,0]})");
        (void)ask(person, R"({"op":"world.step","steps":30})");
        const double held = x_of(ask(person, R"({"op":"world.observe"})"), "guard");
        (void)ask(person, R"({"op":"world.step","steps":60})");
        expect(std::abs(x_of(ask(person, R"({"op":"world.observe"})"), "guard") - held) < 0.05) << "the person holds it still";
        expect(ask(person, R"({"op":"leave","subject":"world","at":"beat/entities/guard"})").done);
        (void)ask(person, R"({"op":"world.step","steps":60})");
        expect(std::abs(x_of(ask(person, R"({"op":"world.observe"})"), "guard") - held) > 0.5) << "left, it walks again";
        std::ofstream(directory / "broken.world.xdef.json", std::ios::binary)
            << R"({"$format":"world@2","world":{"entities":[{"id":"lost","character":{},"behavior":"wander"}]}})";
        const Said lost = ask(person, R"({"op":"world.play","node":"broken"})");
        expect(lost.code == "invalid-argument" && lost.text.contains("no behaviour `wander`")) << lost.text;
    };

    "a thousand bodies, a behaviour each: one batch a step, the step's time measured"_test = [] {
        const auto directory = fresh("crowd");
        std::string entities = R"({"id":"floor","body":"fixed","shape":{"box":[200,0.5,200]},"at":[0,-0.5,0]})";
        for (int index = 0; index < 1000; ++index)
            entities += std::format(R"(,{{"id":"b{}","shape":{{"box":[0.25,0.25,0.25]}},"at":[{},0.25,{}],"behavior":"drift"}})", index, (index % 40) * 1.5 - 30, (index / 40) * 1.5 - 18);
        std::ofstream(directory / "crowd.world.xdef.json", std::ios::binary) << std::format(R"({{"$format":"world@2","world":{{"settings":{{"hz":60}},"entities":[{}]}}}})", entities);
        std::ofstream(directory / "drift.system.xdef.json", std::ios::binary)
            << R"({"$format":"system@1","system":{"name":"drift","reads":["at_x","at_z"],"writes":["move_x","move_z"],"each":{"$function":"(e) => { e.move_x = e.at_x > 0 ? -0.2 : 0.2; e.move_z = e.at_z > 0 ? -0.2 : 0.2; }"}}})";
        meng::runtime::World world(directory);
        agent::SubjectSession session({&world});
        expect(fatal(ask(session, R"({"op":"world.play","node":"crowd"})").done));
        (void)ask(session, R"({"op":"world.step","steps":10})");
        const auto started = std::chrono::steady_clock::now();
        expect(ask(session, R"({"op":"world.step","steps":60})").done);
        const double each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() / 60;
        std::println("    a step of 1000 bodies driven by one behaviour: {:.3f} ms", each);
        expect(each < 50) << each;
    };

    "a picture between two steps: places mixed straight, turns along the shortest arc — 120 frames a second over 60 steps"_test = [] {
        const auto directory = fresh("between");
        std::ofstream(directory / "fall.world.xdef.json", std::ios::binary) << R"({"$format":"world@2","world":{"settings":{"hz":60},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[10,0.5,10]},"at":[0,-0.5,0]},
  {"id":"crate","shape":{"box":[0.25,0.25,0.25]},"at":[0,5,0],"spin":[0,3,1]}]}})";
        meng::runtime::World world(directory);
        agent::SubjectSession session({&world});
        expect(world.placed().empty()) << "nothing played, nothing placed";
        expect(fatal(ask(session, R"({"op":"world.play","node":"fall"})").done));
        double last = 1e9;
        for (int frame = 0; frame < 40; ++frame) {
            if (frame % 2 == 0) (void)ask(session, R"({"op":"world.step","steps":1})");
            const double between = frame % 2 == 0 ? 0.5 : 1.0;  // a 120 Hz picture: halfway, then the step itself
            const auto placed = world.placed(between);
            const auto crate = std::ranges::find(placed, std::string("crate"), &meng::runtime::World::Placed::id);
            expect(fatal(crate != placed.end()));
            expect(crate->at[1] < last) << std::format("frame {}: {} after {}", frame, crate->at[1], last);
            last = crate->at[1];
            const double length = std::sqrt(crate->turn[0] * crate->turn[0] + crate->turn[1] * crate->turn[1] + crate->turn[2] * crate->turn[2] + crate->turn[3] * crate->turn[3]);
            expect(std::abs(length - 1) < 1e-5) << "a turn between two turns is a turn";
        }
        const auto before = world.placed(0), now = world.placed(1), half = world.placed(0.5);
        const auto y_of = [](const std::vector<meng::runtime::World::Placed>& placed) { return std::ranges::find(placed, std::string("crate"), &meng::runtime::World::Placed::id)->at[1]; };
        expect(std::abs(y_of(half) - (y_of(before) + y_of(now)) / 2) < 1e-5) << "halfway between the two steps";
        expect(std::abs(y_of(now) - x_of(ask(session, R"({"op":"world.observe"})"), "crate", 1)) < 1e-3) << "a whole step is where the world is";
    };

    "a world's emitter pours particles of matter: born by hanim's rule, landing on the floor, counted by material, the same bits twice"_test = [] {
        const auto directory = fresh("pour");
        std::ofstream(directory / "rain.world.xdef.json", std::ios::binary) << R"({"$format":"world@2","world":{"settings":{"hz":60},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[10,0.5,10]},"at":[0,-0.5,0]}],
  "emitters":[{"id":"drip","at":[0,2,0],"direction":[0,-1,0],"cone":0.2,"speed":1,"rate":60,"life":3,"material":"water"}]}})";
        std::uint64_t hashes[2]{};
        for (std::uint64_t& hash : hashes) {
            meng::runtime::World world(directory);
            agent::SubjectSession session({&world});
            expect(fatal(ask(session, R"({"op":"world.play","node":"rain"})").done));
            (void)ask(session, R"({"op":"world.step","steps":90})");
            const auto particles = world.particles();
            expect(particles.size() >= 88 && particles.size() <= 91) << particles.size();
            expect(std::ranges::all_of(particles, [](const auto& one) { return one.at[1] > -0.05 && one.material == "water"; })) << "none fell through the floor";
            expect(std::ranges::count_if(particles, [](const auto& one) { return one.at[1] < 0.1; }) > 30) << "the first have landed";
            const Said seen = ask(session, R"({"op":"world.observe"})");
            expect(seen.json().root()["view"]["particles"]["by"]["water"].integer() == static_cast<std::int64_t>(particles.size())) << seen.data;
            hash = world.state_hash();
        }
        expect(hashes[0] == hashes[1]) << "two plays, one hash";
        std::ofstream(directory / "odd.world.xdef.json", std::ios::binary)
            << R"({"$format":"world@2","world":{"entities":[],"emitters":[{"id":"glow","material":"unobtainium"}]}})";
        meng::runtime::World world(directory);
        agent::SubjectSession session({&world});
        const Said odd = ask(session, R"({"op":"world.play","node":"odd"})");
        expect(odd.code == "invalid-argument" && odd.text.contains("unobtainium")) << odd.text;
    };

    "an entity's look: loaded through the host's resolver when played, its users listed; one that does not load refuses the play"_test = [] {
        const auto directory = fresh("looks");
        // A release's pack holding the crate's mesh (mlibs.delivery): the same contract a project's store keeps.
        const std::string mesh = "crate mesh bytes";
        const mlibs::delivery::AssetRef crate{"mesh", mlibs::delivery::hash_of(mesh)};
        const std::array wanted{crate};
        expect(fatal(mlibs::delivery::write_pack(directory / "pack", wanted, [&](const mlibs::delivery::AssetRef&) { return std::optional(mesh); }).has_value()));
        mlibs::delivery::PackResolver pack(directory / "pack");
        std::ofstream(directory / "dressed.world.xdef.json", std::ios::binary) << std::format(R"({{"$format":"world@2","world":{{"entities":[
  {{"id":"floor","body":"fixed","shape":{{"box":[5,0.5,5]}},"at":[0,-0.5,0]}},
  {{"id":"crate","shape":{{"box":[0.5,0.5,0.5]}},"at":[0,1,0],"look":{{"kind":"mesh","hash":"{}"}}}},
  {{"id":"twin","shape":{{"box":[0.5,0.5,0.5]}},"at":[2,1,0],"look":{{"kind":"mesh","hash":"{}"}}}}]}}}})", crate.hash, crate.hash);
        meng::runtime::World world(directory);
        agent::SubjectSession session({&world});
        const Said used = ask(session, R"({"op":"assets","subject":"world"})");
        expect(used.data.contains(std::format(R"("id":"{}")", crate.hash)) && used.data.contains(R"("dressed/entities/crate")") && used.data.contains(R"("dressed/entities/twin")"))
            << used.data;
        const Said unloaded = ask(session, R"({"op":"world.play","node":"dressed"})");
        expect(unloaded.done && unloaded.data.contains(R"("looks":{"named":1,"loaded":0})")) << "no resolver: named, not loaded" << unloaded.data;
        world.resolve_with(&pack);
        const Said played = ask(session, R"({"op":"world.play","node":"dressed"})");
        expect(played.done && played.data.contains(R"("looks":{"named":1,"loaded":1})")) << played.data;
        expect(world.asset(crate.hash) == std::optional<std::string_view>(mesh)) << "the mesh's bytes, held while it plays";
        expect(ask(session, R"({"op":"world.stop"})").done && !world.asset(crate.hash) && pack.held() == 0u) << "stopped: let go";
        std::ofstream(directory / "bare.world.xdef.json", std::ios::binary) << std::format(R"({{"$format":"world@2","world":{{"entities":[
  {{"id":"ghost","shape":{{"box":[0.5,0.5,0.5]}},"look":{{"kind":"mesh","hash":"{}"}}}}]}}}})", mlibs::delivery::hash_of("nothing here"));
        const Said missing = ask(session, R"({"op":"world.play","node":"bare"})");
        expect(missing.code == "not-found" && missing.text.contains("`ghost`'s look")) << missing.text;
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
