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

std::filesystem::path fresh(std::string_view name) {
    const auto directory = temp_dir() / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "crate.world.xdef.json", std::ios::binary) << crate;
    std::ofstream(directory / "night.world.xdef.json", std::ios::binary) << night;
    std::ofstream(directory / "level.world.xdef.json", std::ios::binary) << level;
    std::ofstream(directory / "garden.world.xdef.ts", std::ios::binary) << garden;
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
}};
