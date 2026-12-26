// Documents composed of others by id (mlibs.xdef.compose): an instance of another document at any depth, layers laid
// over it weakest first, the document over those, overrides and chosen variants over it; arrays of entries merged by
// id, one taken out; every value with the file, pointer and way it came; a part loaded later; each problem named.
import std;
import mcpplibs.mtest;
import mlibs.xdef.compose;

using namespace mcpplibs::mtest;
namespace compose = mlibs::xdef::compose;

namespace {

const std::map<std::string, std::string, std::less<>> files{
    {"crate.world.xdef.json", R"({"$format":"world@2","world":{"label":"Crate","matter":"wood","size":[1,1,1]}})"},
    {"base.world.xdef.json", R"({"$format":"world@2","world":{"settings":{"hz":60,"gravity":[0,-9.81,0]},"entities":[{"id":"floor","matter":"stone"},{"id":"lamp","matter":"glass"}]}})"},
    {"night.world.xdef.json", R"({"$format":"world@2","world":{"settings":{"light":"night"},"entities":[{"id":"lamp","lit":true}]}})"},
    {"room-2.world.xdef.json", R"({"$format":"world@2","world":{"entities":[{"id":"chair","matter":"wood"}]}})"},
    {"level.world.xdef.json", R"({"$format":"world@2","world":{
        "$from": "base.world.xdef.json",
        "$layers": ["night.world.xdef.json"],
        "settings": {"hz": 120},
        "entities": [
            {"id": "crate-1", "$from": "crate.world.xdef.json", "at": [2, 0, 0]},
            {"id": "floor", "$remove": true},
            {"id": "door", "matter": "wood", "open": false}
        ],
        "rooms": [{"$lazy": "room-2.world.xdef.json"}],
        "$override": [{"id": "door", "open": true}],
        "$variants": {"damaged": [{"id": "crate-1", "matter": "ash"}]}
    }})"},
    {"loop.world.xdef.json", R"({"world":{"$from":"loop.world.xdef.json"}})"},
    {"stray.world.xdef.json", R"({"world":{"$override":[{"id":"nobody","x":1}]}})"},
};

compose::Options reading(std::vector<std::string> variants = {}) {
    return {.read = [](std::string_view file) -> std::optional<std::string> {
                const auto found = files.find(file);
                return found == files.end() ? std::nullopt : std::optional(found->second);
            },
            .variants = std::move(variants)};
}

}  // namespace

static UTest cases{"xdef.compose", [] {
    "from, layers, the document, its overrides: weakest to strongest; entries merged by id"_test = [] {
        const auto level = compose::Composed::of("level.world.xdef.json", reading());
        expect(fatal(level.has_value())) << (level ? std::string() : level.error());
        expect(eq(level->json(),
                  std::string(R"({"$format":"world@2","world":{"settings":{"hz":120,"gravity":[0,-9.81,0],"light":"night"},)"
                              R"("entities":[{"id":"lamp","matter":"glass","lit":true},{"id":"crate-1","at":[2,0,0],"label":"Crate","matter":"wood","size":[1,1,1]},)"
                              R"({"id":"door","matter":"wood","open":true}],"rooms":[{"$lazy":"room-2.world.xdef.json"}]}})")));
    };

    "every value says where it was written and how it came"_test = [] {
        const auto level = compose::Composed::of("level.world.xdef.json", reading());
        expect(fatal(level.has_value()));
        const auto said = [&](std::string_view pointer) {
            const auto origin = level->origin(pointer);
            return origin ? std::format("{} {} {}", origin->file, origin->pointer, origin->how) : std::string("none");
        };
        expect(eq(said("/settings/hz"), std::string("level.world.xdef.json /world/settings/hz document")));
        expect(eq(said("/settings/gravity"), std::string("base.world.xdef.json /world/settings/gravity from")));
        expect(eq(said("/settings/light"), std::string("night.world.xdef.json /world/settings/light layer")));
        expect(eq(said("/entities/1/label"), std::string("crate.world.xdef.json /world/label from")));
        expect(eq(said("/entities/1/at"), std::string("level.world.xdef.json /world/entities/0/at document")));
        expect(eq(said("/entities/1"), std::string("level.world.xdef.json /world/entities/0 document"))) << "the instance is where it is written";
        expect(eq(said("/entities/2/open"), std::string("level.world.xdef.json /world/$override/0/open override")));
        expect(eq(said("/nowhere"), std::string("none")));
    };

    "a chosen variant over everything; one no document declares is a problem"_test = [] {
        const auto damaged = compose::Composed::of("level.world.xdef.json", reading({"damaged"}));
        expect(fatal(damaged.has_value()));
        expect(damaged->json().contains(R"({"id":"crate-1","at":[2,0,0],"label":"Crate","matter":"ash")")) << damaged->json();
        expect(damaged->origin("/entities/1/matter")->how == "variant:damaged");
        const auto unknown = compose::Composed::of("level.world.xdef.json", reading({"flooded"}));
        expect(!unknown.has_value() && unknown.error().contains("`flooded` is declared by no document"));
    };

    "a part loaded when asked for"_test = [] {
        auto level = compose::Composed::of("level.world.xdef.json", reading());
        expect(fatal(level.has_value()));
        expect(level->lazy() == std::vector<std::string>{"/rooms/0"});
        expect(level->expand("/rooms/0").has_value() && level->lazy().empty());
        expect(level->json().contains(R"("rooms":[{"entities":[{"id":"chair","matter":"wood"}]}])"));
        expect(level->origin("/rooms/0/entities/0/matter")->file == "room-2.world.xdef.json");
        expect(!level->expand("/rooms/0").has_value()) << "nothing left there";
    };

    "problems: itself again, an id no entry has, a document not there"_test = [] {
        const auto loop = compose::Composed::of("loop.world.xdef.json", reading());
        expect(!loop.has_value() && loop.error().contains("composed of itself")) << (loop ? std::string() : loop.error());
        const auto stray = compose::Composed::of("stray.world.xdef.json", reading());
        expect(!stray.has_value() && stray.error().contains("names `nobody`, which no entry has"));
        const auto missing = compose::Composed::of("gone.world.xdef.json", reading());
        expect(!missing.has_value() && missing.error().contains("cannot be read"));
    };
}};
