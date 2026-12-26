// A world's design service (meng.dynamics.design; the world plan §6): the design suite on it; every change written
// where its value is — a literal in place, an instance's own member over what its prefab gives, an override by id
// for an entity a layer gives, `$remove` for one taken out — built before it is written, taken back byte for byte;
// a world in TypeScript written as its literals; each value's file, line and column; where things are a moment on.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.agent.cts;
import mlibs.json;
import meng.dynamics.design;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace contract = meng::agent::cts;
namespace design = meng::dynamics::design;

namespace {

constexpr std::string_view crate = R"({"$format":"world@2","world":{"label":"Crate","shape":{"box":[0.5,0.5,0.5]},"material":{"density":600}}})";
constexpr std::string_view night = R"({"$format":"world@2","world":{"entities":[{"id":"lamp","shape":{"sphere":0.2},"at":[3,2,0],"body":"fixed"}]}})";
constexpr std::string_view level = R"({
  "$format": "world@2",
  "world": {
    "$layers": ["night.world.xdef.json"],
    "settings": {"hz": 60, "duration": 4},
    "entities": [
      {"id": "floor", "body": "fixed", "shape": {"box": [5, 0.5, 5]}, "at": [0, -0.5, 0]},
      {"id": "crate", "$from": "crate.world.xdef.json", "at": [0, 2, 0]}
    ]
  }
}
)";
constexpr std::string_view garden = R"(import { defineWorld } from "meng/define";

const ground = { id: "ground", body: "fixed", shape: { box: [4, 0.5, 4] }, at: [0, -0.5, 0] };

export default defineWorld({
  settings: { hz: 120 },
  entities: [
    ground,
    { id: "ball", shape: { sphere: 0.25 }, at: [0, 3, 0] },
  ],
});
)";

constexpr std::string_view drop = R"({"$format":"world@2","world":{"settings":{"duration":2},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[5,0.5,5]},"at":[0,-0.5,0]},
  {"id":"crate","shape":{"box":[0.5,0.5,0.5]},"at":[0,2,0]},
  {"id":"ball","shape":{"sphere":0.25},"at":[0,4,0]}],
  "expectations":[{"id":"rests","at":2,"of":"crate","value":"y","is":"below","than":1},
                  {"id":"lands","at":2,"of":"crate","value":"touching","is":"touching","than":"floor"},
                  {"id":"flies","at":2,"of":"crate","value":"y","is":"above","than":3},
                  {"id":"settles","owner":"person:ana","by":1.5,"holds":"crate.y < 0.6 && crate.speed < 0.2"},
                  {"id":"above","at":0.5,"holds":"ball.y > crate.y + 1"},
                  {"id":"sinks","owner":"agent:helper","by":2,"holds":"crate.y < 0"}]}}
)";

std::filesystem::path fresh(std::string_view name) {
    const auto directory = temp_dir() / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "crate.world.xdef.json", std::ios::binary) << crate;
    std::ofstream(directory / "night.world.xdef.json", std::ios::binary) << night;
    std::ofstream(directory / "level.world.xdef.json", std::ios::binary) << level;
    std::ofstream(directory / "garden.world.xdef.ts", std::ios::binary) << garden;
    std::ofstream(directory / "drop.world.xdef.json", std::ios::binary) << drop;
    return directory;
}

std::string read(const std::filesystem::path& file) { return std::string(mcpplibs::os::fs::read(file).value_or("")); }

struct Said {
    bool done = false;
    std::string data, code, text, records;
};
Said ask(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        out.records += std::string(record) + "\n";
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && out.data.empty()) out.data = root["data"].dump();
        if (root["kind"].text() == "error") out.code = root["code"].text().value_or(""), out.text = root["text"].text().value_or("");
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

}  // namespace

static UTest cases{"dynamics.world.design", [] {
    contract::declare_design({.make = [] { return std::make_unique<design::Worlds>(fresh("world-cts")); },
                              .address = "level/entities/floor",
                              .property = "at",
                              .value = "[0,-1,0]",
                              .world = "level"},
                             {.subject = "meng.world.design"});

    "a literal changed in place; an instance's own member over its prefab; an override by id; each taken back byte for byte"_test = [] {
        const auto where = fresh("world-writes");
        design::Worlds worlds(where);
        agent::SubjectSession session({&worlds});
        const std::string before = read(where / "level.world.xdef.json");
        const Said moved = ask(session, R"({"op":"world.set","node":"level/entities/floor","property":"at","value":[0,-1,0]})");
        expect(moved.done) << moved.records;
        expect(read(where / "level.world.xdef.json").contains(R"("at": [0,-1,0]})")) << read(where / "level.world.xdef.json");
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before) << "the literal back as it was";
        // The crate's label is its prefab's: set on this world's instance, the prefab untouched.
        expect(ask(session, R"({"op":"world.set","node":"level/entities/crate","property":"label","value":"Big crate"})").done);
        expect(read(where / "level.world.xdef.json").contains(R"("$from": "crate.world.xdef.json", "at": [0, 2, 0], "label": "Big crate")"))
            << read(where / "level.world.xdef.json");
        expect(read(where / "crate.world.xdef.json") == crate) << "the prefab untouched";
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before);
        // A nested member the instance does not write: its object written.
        expect(ask(session, R"({"op":"world.set","node":"level/entities/crate","property":"material.friction","value":0.9})").done);
        expect(read(where / "level.world.xdef.json").contains(R"("material": {"friction": 0.9})")) << read(where / "level.world.xdef.json");
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before);
        // The lamp is the night layer's: an override with its id in this world's own text.
        expect(ask(session, R"({"op":"world.set","node":"level/entities/lamp","property":"at","value":[3,3,0]})").done);
        expect(read(where / "level.world.xdef.json").contains(R"("$override": [{"id": "lamp", "at": [3,3,0]}])")) << read(where / "level.world.xdef.json");
        const Said got = ask(session, R"({"op":"world.get","node":"level/entities/lamp"})");
        expect(got.data.contains(R"("at":{"file":"level.world.xdef.json","pointer":"/world/$override/0/at","how":"override")")) << got.data;
        expect(ask(session, R"({"op":"undo"})").done);
    };

    "taken out and given back: the world's own entity, and one a layer gives (`$remove`); moved; several edits as one"_test = [] {
        const auto where = fresh("world-structure");
        design::Worlds worlds(where);
        agent::SubjectSession session({&worlds});
        const std::string before = read(where / "level.world.xdef.json");
        expect(ask(session, R"({"op":"world.remove","node":"level/entities/crate"})").done);
        expect(!read(where / "level.world.xdef.json").contains("crate.world"));
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before) << read(where / "level.world.xdef.json");
        expect(ask(session, R"({"op":"world.remove","node":"level/entities/lamp"})").done);
        expect(read(where / "level.world.xdef.json").contains(R"({"id": "lamp", "$remove": true})"));
        const auto without = worlds.world("level").value().entities;
        expect(!without.empty() && std::ranges::find(without, "lamp", &design::Entity::id) == without.end());
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before);
        expect(ask(session, R"({"op":"world.move","node":"level/entities/crate","index":0})").done);
        const auto order = worlds.world("level").value().entities;
        expect(std::ranges::find(order, "crate", &design::Entity::id) < std::ranges::find(order, "floor", &design::Entity::id)) << "the world's own order";
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before);
        const Said many = ask(session, R"({"op":"world.edit","edits":[{"op":"world.add","node":"level","entity":{"id":"ball","shape":{"sphere":0.3},"at":[1,4,0]}},)"
                                       R"({"op":"world.set","node":"level/settings","property":"hz","value":120}]})");
        expect(many.done) << many.records;
        expect(worlds.world("level").value().settings.hz == 120 && worlds.world("level").value().entities.size() == 4);
        expect(ask(session, R"({"op":"undo"})").done && read(where / "level.world.xdef.json") == before) << "two edits taken back as one";
    };

    "a change the world cannot read is refused, nothing written; the problem at its pointer"_test = [] {
        const auto where = fresh("world-refused");
        design::Worlds worlds(where);
        agent::SubjectSession session({&worlds});
        const std::string before = read(where / "level.world.xdef.json");
        const Said refused = ask(session, R"({"op":"world.set","node":"level/entities/floor","property":"material.density","value":-3})");
        expect(!refused.done && refused.text.contains("/world/entities/1/material/density")) << refused.text;
        expect(read(where / "level.world.xdef.json") == before);
        const Said checked = ask(session, R"({"op":"world.check","node":"level"})");
        expect(checked.done && checked.data.contains(R"("entities":3,"bodies":3)")) << checked.data;
    };

    "a world in TypeScript: its literals written in place, a value named once followed; each value's line and column"_test = [] {
        const auto where = fresh("world-ts");
        design::Worlds worlds(where);
        agent::SubjectSession session({&worlds});
        const std::string before = read(where / "garden.world.xdef.ts");
        expect(ask(session, R"({"op":"world.set","node":"garden/entities/ball","property":"at","value":[0,5,0]})").done);
        expect(read(where / "garden.world.xdef.ts").contains("{ id: \"ball\", shape: { sphere: 0.25 }, at: [0,5,0] }")) << read(where / "garden.world.xdef.ts");
        expect(ask(session, R"({"op":"world.set","node":"garden/entities/ground","property":"at","value":[0,-1,0]})").done) << "through the const named once";
        expect(read(where / "garden.world.xdef.ts").contains("at: [0,-1,0] };"));
        const Said got = ask(session, R"({"op":"world.get","node":"garden/entities/ball"})");
        expect(got.data.contains(R"("shape":{"file":"garden.world.xdef.ts","pointer":"/world/entities/1/shape","how":"document","line":9,"column":26,"literal":true})"))
            << got.data;
        expect(ask(session, R"({"op":"undo"})").done && ask(session, R"({"op":"undo"})").done && read(where / "garden.world.xdef.ts") == before);
    };

    "where each entity is a moment on: the crate falls to the floor, the floor stays"_test = [] {
        design::Worlds worlds(fresh("world-placed"));
        const auto start = worlds.placements("level", 0), later = worlds.placements("level", 2);
        expect(fatal(start.has_value() && later.has_value()));
        const auto of = [](const std::vector<agent::DesignPlacement>& all, std::string_view id) {
            return *std::ranges::find(all, std::format("level/entities/{}", id), &agent::DesignPlacement::address);
        };
        expect(of(*start, "crate").position[1] == 2 && of(*later, "crate").position[1] < 0.6 && of(*later, "crate").position[1] > 0.4)
            << of(*later, "crate").position[1];
        expect(of(*later, "floor").position[1] == -0.5 && of(*later, "crate").size[0] == 1 && of(*later, "lamp").shape == "sphere");
        expect(!worlds.placements("level", 1000).has_value()) << "past what a design looks at";
    };

    "consequences, asked and not played: the events, the expectations held or not, why, and two versions compared"_test = [] {
        const auto where = fresh("world-consequences");
        design::Worlds worlds(where);
        agent::SubjectSession session({&worlds});
        const Said ran = ask(session, R"({"op":"world.consequences","node":"drop"})");
        expect(fatal(ran.done)) << ran.records;
        auto read = mlibs::json::Document::parse(ran.data, "ran");
        expect(fatal(read.has_value()));
        const auto root = read->root();
        expect(root["complete"].boolean() == true && root["steps"].integer() == 120);
        std::optional<std::size_t> landed, ball;
        for (std::size_t index = 0; index < root["marks"].size(); ++index) {
            const auto mark = root["marks"][index];
            if (mark["kind"].text() == "touch" && mark["one"].text() == "floor" && mark["other"].text() == "crate" && !landed) landed = index;
            if (mark["kind"].text() == "touch" && mark["other"].text() == "ball" && !ball) ball = index;
        }
        expect(fatal(landed.has_value() && ball.has_value() && *landed < *ball)) << ran.data;
        expect(root["expectations"][0]["held"].boolean() == true && root["expectations"][1]["held"].boolean() == true &&
               root["expectations"][2]["held"].boolean() == false)
            << root["expectations"].dump();
        // Predicates (mlibs.expr over every entity's values): by a deadline, at a moment; each with its owner.
        const auto settles = root["expectations"][3], above = root["expectations"][4], sinks = root["expectations"][5];
        expect(settles["held"].boolean() == true && settles["owner"].text() == "person:ana" && settles["actual"].text().value_or("").starts_with("held at ")) << settles.dump();
        expect(above["held"].boolean() == true) << above.dump();
        expect(sinks["held"].boolean() == false && sinks["actual"].text() == "not by 2 s" && sinks["owner"].text() == "agent:helper") << sinks.dump();
        const Said because = ask(session, std::format(R"({{"op":"world.why","node":"drop","mark":{}}})", *ball));
        expect(because.data.contains(R"("kind":"touch","one":"floor","other":"crate")")) << "the ball's landing goes back to the crate's" << because.data;
        // Another version: the crate a step to the side — the two part at once, the crate ends elsewhere.
        std::string moved_text(drop);
        constexpr std::string_view at_first = R"("at":[0,2,0])";
        moved_text.replace(moved_text.find(at_first), at_first.size(), R"("at":[3,2,0])");
        const Said compared = ask(session, std::format(R"({{"op":"world.consequences","node":"drop","against":{{"drop.world.xdef.json":{}}}}})", agent::json_text(moved_text)));
        expect(fatal(compared.done)) << compared.records;
        expect(compared.data.contains(R"("difference":{"parted":1,"moved":[{"id":"crate","by":3)")) << compared.data;
        expect(compared.data.contains(R"("only_after":[)") && compared.data.contains("\"ball\"")) << "the ball meets the floor there, not the crate";
    };

    "a world of cells: its label, legend, rows and scenery, the game's numbers as a component; an uneven row refused; seats by preset"_test = [] {
        const auto document = mlibs::json::Document::parse(
            R"({"label":"a cavern","cells":{"legend":{"#":"stone","P":"start"},"rows":["#####","#P..#","#####"],
                "scenery":[{"at":[1,0,2,1],"material":"wood"}]},"components":{"kiln":{"bombs":2}}})",
            "cavern");
        expect(fatal(document.has_value()));
        const auto read = design::read_world(document->root());
        expect(fatal(read.has_value() && read->cells.has_value())) << (read ? "" : read.error().front());
        expect(read->label == "a cavern" && read->cells->legend.size() == 2 && read->cells->rows.size() == 3 && read->cells->scenery.front().at[2] == 2);
        expect(read->components == R"({"kiln":{"bombs":2}})") << read->components;
        const auto uneven = mlibs::json::Document::parse(R"({"cells":{"legend":{".":"air"},"rows":["###","#"]}})", "uneven");
        const auto refused = design::read_world(uneven->root());
        expect(fatal(!refused.has_value() && refused.error().size() == 2)) << (refused ? "read" : refused.error().front());
        expect(refused.error()[0].starts_with("/cells/legend/.: ") && refused.error()[1].starts_with("/cells/rows/1: every row is as wide as the first"))
            << refused.error()[0] << " | " << refused.error()[1];
        // Seats by preset (the world plan §4.3): a player's, a character's any agent plays by its senses; no other.
        const auto seated = mlibs::json::Document::parse(
            R"({"entities":[{"id":"hero","character":{},"seat":"player"},{"id":"guard","character":{},"seat":"npc"},{"id":"ghost","character":{},"seat":"spirit"}]})", "seats");
        const auto seats = design::read_world(seated->root());
        expect(fatal(!seats.has_value() && seats.error().size() == 1)) << (seats ? "read" : seats.error().front());
        expect(seats.error().front().starts_with("/entities/2/seat: `spirit` is no seat preset")) << seats.error().front();
        const auto two = mlibs::json::Document::parse(R"({"entities":[{"id":"hero","character":{},"seat":"player"},{"id":"guard","character":{},"seat":"npc"}]})", "two");
        const auto both = design::read_world(two->root());
        expect(fatal(both.has_value()));
        expect(both->entities[0].seat->view == "player" && both->entities[1].seat->view == "senses" && both->entities[1].seat->who == std::vector<std::string>{"agent:*"});
        // Emitters (§5.6): read with their numbers; a cone past π, a still direction, an id taken and no material refused.
        const auto poured = mlibs::json::Document::parse(
            R"({"entities":[{"id":"floor","body":"fixed"}],"emitters":[{"id":"drip","at":[0,2,0],"direction":[0,-1,0],"rate":30,"material":"water","kelvin":280}]})", "poured");
        const auto emitters = design::read_world(poured->root());
        expect(fatal(emitters.has_value() && emitters->emitters.size() == 1));
        expect(emitters->emitters[0].material == "water" && emitters->emitters[0].kelvin == 280.0 && emitters->emitters[0].direction[1] == -1);
        const auto wrong = mlibs::json::Document::parse(R"({"entities":[{"id":"floor"}],"emitters":[{"id":"floor","cone":4,"direction":[0,0,0]}]})", "wrong");
        const auto refusals = design::read_world(wrong->root());
        expect(fatal(!refusals.has_value()));
        expect(refusals.error().size() == 4u) << std::format("{}", refusals.error());
    };

    "a behaviour in TypeScript: `each` kept as its text, read as assignments, compiled and run over a batch; what it cannot say refused"_test = [] {
        const auto where = fresh("world-behavior");
        std::ofstream(where / "patrol.system.xdef.ts", std::ios::binary) << R"(import { defineSystem } from "meng/define";
export default defineSystem({
  name: "patrol",
  reads: ["at_x", "move_x"],
  writes: ["move_x", "jump"],
  each(e) {
    e.move_x = e.at_x > 4 ? -1 : e.at_x < -4 ? 1 : (e.move_x === 0 ? 1 : e.move_x);
    e.jump = Math.abs(e.at_x) > 3.5;
  },
});
)";
        design::Worlds worlds(where);
        const auto patrol = worlds.behavior("patrol");
        expect(fatal(patrol.has_value())) << (patrol ? "" : patrol.error().front());
        expect(patrol->program.writes() == std::vector<std::string>{"move_x", "jump"} && !patrol->reads_near);
        std::vector<design::Brain> brains(3);
        brains[0].at_x = 5, brains[1].at_x = -5, brains[2].at_x = 0;
        patrol->program.run(std::as_writable_bytes(std::span(brains)), sizeof(design::Brain));
        expect(brains[0].move_x == -1 && brains[1].move_x == 1 && brains[2].move_x == 1 && brains[0].jump == 1 && brains[2].jump == 0);
        const auto refused = [&](std::string_view each, std::string_view writes = R"(["move_x"])") {
            std::ofstream(where / "bad.system.xdef.json", std::ios::binary)
                << std::format(R"({{"$format":"system@1","system":{{"name":"bad","reads":["at_x","near_x"],"writes":{},"each":{}}}}})", writes, agent::json_text(each));
            const auto read = worlds.behavior("bad");
            return read ? std::string("read") : read.error().front();
        };
        expect(refused("each(e) { if (e.at_x > 0) { e.move_x = 1; } }").contains("assignments only")) << refused("each(e) { if (e.at_x > 0) { e.move_x = 1; } }");
        expect(refused("each(e) { e.at_x = 1; }", R"(["at_x"])").contains("a behaviour writes what its entity does"));
        expect(refused("each(e) { e.move_x = 1; e.move_z = e.move_x; }", R"(["move_x","move_z"])").contains("reads `move_x` after writing it"));
        expect(refused("each(e) { e.move_x = Math.sin(e.at_x); }").contains("`sin` differs between machines"));
        expect(refused("each(e) { e.move_x = e.near_x; }").starts_with("bad.system.xdef.json: each reads") == false && refused("(e) => { e.move_x = e.near_x > 0 ? 1 : -1; }") == "read")
            << refused("(e) => { e.move_x = e.near_x > 0 ? 1 : -1; }");
        expect(!worlds.behavior("ghost").has_value());
    };

    "a component a schema declares: checked against its table, its fields typed properties written where they are"_test = [] {
        const auto where = fresh("world-schema");
        std::ofstream(where / "parts.schema.xdef.ts", std::ios::binary) << R"(import { defineSchema } from "mlibs/define";
export default defineSchema({ module: "game.parts", namespace: "game", components: {
  Health: { fields: { current: { type: "u16", unit: "hp", max: 999, default: 100 }, regen: { type: "f32", unit: "hp/s" } } },
  Team: { fields: { side: { type: "choice", values: ["red", "blue"], default: "red" } } } } });
)";
        std::ofstream(where / "arena.world.xdef.json", std::ios::binary) << R"({"$format":"world@2","world":{"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[5,0.5,5]},"at":[0,-0.5,0]},
  {"id":"hero","character":{},"components":{"Health":{"current":50},"Team":{"side":"blue"},"Notes":{"free":"as written"}}}]}}
)";
        design::Worlds worlds(where);
        agent::SubjectSession session({&worlds});
        const Said props = ask(session, R"({"op":"props","subject":"world","at":"arena/entities/hero"})");
        expect(fatal(props.done)) << props.records;
        expect(props.data.contains(R"("name":"components.Health.current","type":"integer","value":50,)") && props.data.contains(R"("unit":"hp")") &&
               props.data.contains(R"("maximum":999)"))
            << props.data;
        expect(props.data.contains(R"("name":"components.Health.regen","type":"number","value":0,)")) << "a field not written: its default";
        expect(props.data.contains(R"("name":"components.Team.side","type":"choice","value":"blue","values":["red","blue"])")) << props.data;
        expect(!props.data.contains("components.Notes.")) << "a component no schema declares stays as written";
        // Written through its property: the file has it where it is.
        expect(ask(session, R"({"op":"world.set","node":"arena/entities/hero","property":"components.Health.current","value":70})").done);
        expect(read(where / "arena.world.xdef.json").contains(R"("Health":{"current":70})")) << read(where / "arena.world.xdef.json");
        // Past its table: refused at its pointer, nothing written.
        const Said past = ask(session, R"({"op":"world.set","node":"arena/entities/hero","property":"components.Health.current","value":5000})");
        expect(past.code == "failed" && past.text.contains("/world/entities/1/components/Health/current: current 5000 is above its most, 999")) << past.text;
        expect(read(where / "arena.world.xdef.json").contains(R"("current":70)"));
    };

    "a run that ran out of its budget goes on from where it stopped: the same steps, the same bits"_test = [] {
        design::Worlds worlds(fresh("world-budget"));
        const auto spec = worlds.world("drop");
        expect(fatal(spec.has_value()));
        const auto whole = design::run(*spec, 120);
        const auto part = design::run(*spec, 120, 1, std::chrono::milliseconds(0));
        expect(fatal(whole.has_value() && part.has_value()));
        expect(!part->complete && part->steps < 120) << part->steps;
        const auto rest = design::run(*spec, 120, 1, std::nullopt, &*part);
        expect(fatal(rest.has_value()));
        expect(rest->complete && rest->hashes == whole->hashes && rest->marks.size() == whole->marks.size());
        const auto timed = worlds.time("drop");
        expect(timed.has_value() && !timed->markers.empty() && timed->markers.front().name == "floor touches crate") << "its events as markers";
    };
}};
