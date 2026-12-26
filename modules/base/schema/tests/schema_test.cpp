// A structure declared once (mlibs.schema): laid out by alignment with nothing padded between fields; defaults, a
// value to and from JSON with each problem at its pointer and nothing written on one; a parameter checked; the fields
// two values differ in; a declaration's problems; the generated C++ and TypeScript.
import std;
import mcpplibs.mtest;
import mlibs.json;
import mlibs.schema;
import mlibs.schema.cts;

using namespace mcpplibs::mtest;
namespace schema = mlibs::schema;

namespace {

constexpr std::string_view snapshot = R"({"$format":"schema@1","schema":{"module":"game.parts","namespace":"game","generated":"src","components":{
 "Health":{"doc":"How much a body can take.","fields":{"current":{"type":"u16","unit":"hp","max":999,"default":100},"regen":{"type":"f32","unit":"hp/s"},"alive":"bool"}},
 "Motion":{"fields":{"velocity":{"type":"vec3","unit":"m/s"},"mass":{"type":"f64","unit":"kg","min":0.001,"default":1},"mode":{"type":"choice","values":["walk","run","fly"],"default":"walk"},"owner":"id"}}}}})";

const schema::Schema& parts() {
    static const schema::Schema read = [] {
        auto schema = schema::Schema::read(snapshot, "parts.schema.xdef.json");
        if (!schema) std::println(std::cerr, "{}", schema.error().front());
        return std::move(*schema);
    }();
    return read;
}

std::uint32_t offset_of(const schema::ComponentInfo& component, std::string_view field) {
    return std::ranges::find(component.fields, field, &schema::FieldInfo::name)->offset;
}

mlibs::json::Document parsed(std::string_view text) { return *mlibs::json::Document::parse(text, "value"); }

}  // namespace

static UTest cases{"schema", [] {
    "the round trip a table promises, over the sample's components (mlibs.schema.roundtrip@1)"_test = [] {
        mlibs::schema::cts::declare_roundtrip(parts().components(), {.subject = "game.parts"});
    };

    "laid out by alignment, largest first: nothing padded between fields, the tail to the alignment"_test = [] {
        const auto* health = parts().find("Health");
        const auto* motion = parts().find("Motion");
        expect(fatal(health != nullptr && motion != nullptr));
        expect(health->size == 8 && health->align == 4 && offset_of(*health, "regen") == 0 && offset_of(*health, "current") == 4 &&
               offset_of(*health, "alive") == 6);
        expect(motion->size == 32 && motion->align == 8 && offset_of(*motion, "mass") == 0 && offset_of(*motion, "owner") == 8 &&
               offset_of(*motion, "velocity") == 16 && offset_of(*motion, "mode") == 28);
        expect(health->fields[0].name == "current") << "the table keeps the declared order";
    };

    "defaults, and a value to and from JSON"_test = [] {
        const auto& health = *parts().find("Health");
        std::array<std::byte, 8> bytes{};
        schema::fill_defaults(health, bytes);
        expect(eq(schema::to_json(health, bytes), std::string(R"({"current":100,"regen":0,"alive":false})")));
        const auto& motion = *parts().find("Motion");
        std::array<std::byte, 32> moving{};
        schema::fill_defaults(motion, moving);
        expect(eq(schema::to_json(motion, moving), std::string(R"({"velocity":[0,0,0],"mass":1,"mode":"walk","owner":0})")));
        const auto value = parsed(R"({"current": 50, "alive": true})");
        expect(!schema::from_json(health, value.root(), bytes).has_value());
        expect(eq(schema::to_json(health, bytes), std::string(R"({"current":50,"regen":0,"alive":true})")));
        const auto fast = parsed(R"({"velocity": [1.5, 0, -2], "mode": "fly", "owner": 42})");
        expect(!schema::from_json(motion, fast.root(), moving).has_value());
        expect(eq(schema::to_json(motion, moving), std::string(R"({"velocity":[1.5,0,-2],"mass":1,"mode":"fly","owner":42})")));
    };

    "a problem at its pointer, and nothing written"_test = [] {
        const auto& health = *parts().find("Health");
        const auto& motion = *parts().find("Motion");
        std::array<std::byte, 8> bytes{};
        schema::fill_defaults(health, bytes);
        const auto before = bytes;
        const auto check = [&](const schema::ComponentInfo& component, std::span<std::byte> into, std::string_view text, std::string_view pointer,
                               std::string_view says) {
            const auto value = parsed(text);
            const auto problem = schema::from_json(component, value.root(), into, "/entities/0/components/x");
            expect(problem.has_value() && problem->pointer == pointer && problem->text.contains(says)) << (problem ? problem->pointer + ": " + problem->text : "read");
        };
        check(health, bytes, R"({"alive": true, "current": 1000})", "/entities/0/components/x/current", "above its most, 999");
        check(health, bytes, R"({"current": 1.5})", "/entities/0/components/x/current", "whole number");
        check(health, bytes, R"({"hp": 1})", "/entities/0/components/x/hp", "no field `hp`");
        check(health, bytes, R"({"current": -1})", "/entities/0/components/x/current", "past what a u16 holds");
        expect(bytes == before) << "a value with a problem writes nothing, not even the fields before it";
        std::array<std::byte, 32> moving{};
        check(motion, moving, R"({"velocity": [1, 2]})", "/entities/0/components/x/velocity", "is not 3 numbers");
        check(motion, moving, R"({"mode": "swim"})", "/entities/0/components/x/mode", "`swim` is not one of its words");
        check(motion, moving, R"({"mass": 0})", "/entities/0/components/x/mass", "below its least");
    };

    "a parameter checked by its field; the fields two values differ in"_test = [] {
        const auto& health = *parts().find("Health");
        const auto& current = health.fields[0];
        expect(!schema::check(current, parsed("12").root()).has_value());
        expect(schema::check(current, parsed("\"12\"").root()).value_or("").contains("not a finite number"));
        std::array<std::byte, 8> before{}, after{};
        schema::fill_defaults(health, before);
        after = before;
        expect(!schema::from_json(health, parsed(R"({"current": 7})").root(), after).has_value());
        const auto differ = schema::changed(health, before, after);
        expect(differ.size() == 1 && differ[0] == "current");
    };

    "a declaration's problems, each at its place"_test = [] {
        const auto bad = schema::Schema::read(
            R"({"$format":"schema@1","schema":{"module":"m","namespace":"n","components":{"A":{"fields":{"x":"u12","y":{"type":"choice"},"z":{"type":"u8","default":300}}}}}})",
            "bad.schema.xdef.json");
        expect(fatal(!bad.has_value()));
        expect(bad.error().size() == 3) << bad.error().size();
        expect(bad.error()[0].contains("/schema/components/A/fields/x") && bad.error()[0].contains("`u12` is no type"));
        expect(bad.error()[1].contains("a choice names its words"));
        expect(bad.error()[2].contains("/fields/z/default") && bad.error()[2].contains("past what a u8 holds"));
    };

    "generated: a plain struct per component with its table, and TypeScript"_test = [] {
        const std::string cpp = parts().emit_cpp("parts.schema.xdef.ts");
        expect(cpp.contains("export module game.parts:schema;") && cpp.contains("struct Health {\n    float regen = 0.0f;  // hp/s\n"
                                                                                  "    std::uint16_t current = 100;  // hp\n    bool alive = false;\n"
                                                                                  "    std::array<std::byte, 1> padding_{};\n};"))
            << cpp;
        expect(cpp.contains("static_assert(sizeof(Health) == 8 && alignof(Health) == 4") && cpp.contains("Motion_mode_values{\"walk\", \"run\", \"fly\"}") &&
               cpp.contains("inline constexpr mlibs::schema::ComponentInfo Health_info{\"Health\", \"How much a body can take.\", 8, 4, Health_fields};"));
        const std::string types = parts().emit_declarations();
        expect(types.contains("export interface Motion {") && types.contains("velocity?: [number, number, number];") &&
               types.contains("mode?: \"walk\" | \"run\" | \"fly\";"))
            << types;
    };
}};
