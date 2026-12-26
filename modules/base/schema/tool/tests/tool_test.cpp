// schema-gen's library (mlibs.schema.tool): a declaration in TypeScript evaluated (outside a workspace, with
// "mlibs/define"'s defineSchema alone), laid out, and its outputs named beside it.
import std;
import mcpplibs.mtest;
import mlibs.schema.tool;

using namespace mcpplibs::mtest;
namespace tool = mlibs::schema::tool;

static UTest cases{"schema.tool", [] {
    "a declaration in TypeScript to its generated code"_test = [] {
        const auto directory = temp_dir() / "schema";
        std::filesystem::create_directories(directory);
        const auto file = directory / "game.schema.xdef.ts";
        std::ofstream(file, std::ios::binary) << R"(import { defineSchema } from "mlibs/define";
const hp = { type: "u16", unit: "hp" } as const;
export default defineSchema({
  module: "game.parts",
  namespace: "game",
  generated: "src",
  components: {
    Health: { fields: { current: { ...hp, max: 999, default: 100 }, regen: { type: "f32", unit: "hp/s" } } },
  },
});
)";
        const auto schema = tool::read_file(file);
        expect(fatal(schema.has_value())) << (schema ? std::string() : schema.error().front());
        expect(schema->components().size() == 1 && schema->find("Health")->size == 8);
        const auto files = tool::outputs(*schema, file);
        expect(files.size() == 2 && files[0].first == directory / "src" / "schema.cppm" && files[1].first == directory / "game.schema.d.ts");
        expect(files[0].second.contains("std::uint16_t current = 100;  // hp"));
        std::ofstream(directory / "broken.schema.xdef.ts", std::ios::binary)
            << "import { defineSchema } from \"mlibs/define\";\nexport default defineSchema({ components: { A: { fields: { x: \"u3\" } } } });\n";
        const auto broken = tool::read_file(directory / "broken.schema.xdef.ts");
        expect(!broken.has_value() && broken.error().front().contains("`u3` is no type"));
    };
}};
