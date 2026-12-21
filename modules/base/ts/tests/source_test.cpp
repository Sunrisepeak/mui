// Where each value of a document is written, and the document changed there (mlibs.ts:source): a JSON text and a
// data module's TypeScript, addressed by JSON pointer; a change spliced into its literal, the rest byte for byte;
// its inverse gives the text back; what is added follows its neighbours' layout; a computed value is refused with
// where it is computed and the two ways out.
import std;
import mcpplibs.mtest;
import mlibs.ts;

using namespace mcpplibs::mtest;
namespace source = mlibs::ts::source;

namespace {

constexpr std::string_view document = R"({
  "objects": [
    { "id": "a", "at": [1, 2] },
    { "id": "b", "at": [3, 4], "fill": "#ffffff" }
  ],
  "program": { "do": "sequence", "items": [] }
}
)";

constexpr std::string_view module = R"(// A world's entities.
import { defineWorld } from "meng/define";
import { crate } from "./parts";

const ground: number = 0;

const world = {
  // the look, shared
  ...look,
  settings: { hz: 120, gravity: [0, -9.81, 0] },
  entities: [
    {
      id: "floor",
      at: [0, ground, 0],
      size: 2 * 10,
    },
    { id: "box", label: 'A box', at: [0, 1, 0] } as const,
    crate("c1"),
  ],
};

export default defineWorld<World>(world);
)";

std::string text_of(const std::expected<std::string, std::string>& value) { return value ? *value : "error: " + value.error(); }

}  // namespace

static UTest cases{"ts.source", [] {
    "JSON: an edit is spliced where it is, and its inverse gives the text back byte for byte"_test = [] {
        const auto replaced = source::set(document, "/objects/1/fill", R"("#3366ff")");
        expect(replaced.has_value() && replaced->contains(R"("fill": "#3366ff")")) << text_of(replaced);
        expect(source::set(*replaced, "/objects/1/fill", R"("#ffffff")") == std::string(document)) << "set back";
        const auto added = source::set(document, "/objects/0/fill", R"("#000000")");
        expect(added.has_value() && added->contains(R"({ "id": "a", "at": [1, 2], "fill": "#000000" })")) << text_of(added);
        expect(source::remove(*added, "/objects/0/fill") == std::string(document)) << "a member added, then taken out";
        const auto inserted = source::insert(document, "/objects", 1, R"({ "id": "c" })");
        expect(inserted.has_value() && inserted->find(R"("id": "c")") < inserted->find(R"("id": "b")")) << text_of(inserted);
        expect(source::remove(*inserted, "/objects/1") == std::string(document)) << "inserted, then removed";
        const auto first = source::insert(document, "/program/items", 0, R"({ "do": "wait" })");
        expect(first.has_value() && first->contains(R"("items": [{ "do": "wait" }])")) << text_of(first);
        const auto moved = source::move(document, "/objects/1", "/objects", 0);
        expect(moved.has_value() && moved->find(R"("id": "b")") < moved->find(R"("id": "a")")) << text_of(moved);
        expect(source::move(*moved, "/objects/1", "/objects", 0) == std::string(document)) << "moved back";
        expect(!source::set(document, "/objects/5/fill", "1").has_value() && !source::remove(document, "/nowhere").has_value());
        expect(source::value_at(document, "/objects/1/at") == std::optional<std::string_view>("[3, 4]"));
    };

    "JSON on several lines: a member added on its own line, at its neighbours' indentation, and taken out the same"_test = [] {
        constexpr std::string_view lines = "{\n  \"a\": 1,\n  \"b\": [\n    1,\n    2\n  ]\n}\n";
        const auto added = source::set(lines, "/c", "true");
        expect(added == std::string("{\n  \"a\": 1,\n  \"b\": [\n    1,\n    2\n  ],\n  \"c\": true\n}\n")) << text_of(added);
        expect(source::remove(*added, "/c") == std::string(lines));
        const auto element = source::insert(lines, "/b", 1, "9");
        expect(element == std::string("{\n  \"a\": 1,\n  \"b\": [\n    1,\n    9,\n    2\n  ]\n}\n")) << text_of(element);
        expect(source::remove(*element, "/b/1") == std::string(lines));
        const auto taken = source::remove(lines, "/a");
        expect(taken == std::string("{\n  \"b\": [\n    1,\n    2\n  ]\n}\n")) << text_of(taken);
    };

    "TypeScript: through the define call and the const it names; literals change, keys as their neighbours write them"_test = [] {
        const auto hz = source::place(module, "/settings/hz");
        expect(hz.has_value() && hz->literal && hz->line == 10 && module.substr(hz->begin, hz->end - hz->begin) == "120");
        const auto set = source::set(module, "/settings/hz", "60");
        expect(set.has_value() && set->contains("settings: { hz: 60, gravity") && set->size() == module.size() - 1) << text_of(set);
        const auto added = source::set(module, "/settings/seed", "7");
        expect(added.has_value() && added->contains("gravity: [0, -9.81, 0], seed: 7 }")) << text_of(added);
        expect(source::remove(*added, "/settings/seed") == std::string(module)) << "added, then taken out";
        const auto label = source::set(module, "/entities/1/label", R"("A crate")");
        expect(label.has_value() && label->contains(R"(label: "A crate", at)")) << text_of(label);
        expect(source::value_at(module, "/entities/1/label") == std::optional<std::string_view>("'A box'")) << "through `as const`";
        const auto quoted = source::set(module, "/entities/0/a-b", "1");
        expect(quoted.has_value() && quoted->contains("size: 2 * 10,\n      \"a-b\": 1,\n    },")) << text_of(quoted);
        const auto removed = source::remove(module, "/entities/1");
        expect(removed.has_value() && !removed->contains("A box") && removed->contains("    },\n    crate(\"c1\"),")) << text_of(removed);
        const auto gravity = source::set(module, "/settings/gravity/1", "-1.62");
        expect(gravity.has_value() && gravity->contains("gravity: [0, -1.62, 0]")) << text_of(gravity);
    };

    "a member renamed: its key alone, written as it was, its value and place kept"_test = [] {
        constexpr std::string_view plain = "export default define({ idle: { to: 'a' }, 'b-c': 1, \"d\": 2, note });\n";
        const auto bare = source::rename(plain, "/idle", "resting");
        expect(bare == std::string("export default define({ resting: { to: 'a' }, 'b-c': 1, \"d\": 2, note });\n")) << text_of(bare);
        expect(source::rename(*bare, "/resting", "idle") == std::string(plain));
        expect(source::rename(plain, "/idle", "at-rest") == std::string("export default define({ \"at-rest\": { to: 'a' }, 'b-c': 1, \"d\": 2, note });\n"));
        expect(source::rename(plain, "/b-c", "b") == std::string("export default define({ idle: { to: 'a' }, 'b': 1, \"d\": 2, note });\n"));
        expect(source::rename(plain, "/note", "said") == std::string("export default define({ idle: { to: 'a' }, 'b-c': 1, \"d\": 2, said: note });\n"));
        expect(source::rename(R"({"a": {"b": 1}})", "/a/b", "c") == std::string(R"({"a": {"c": 1}})"));
        expect(!source::rename(plain, "/idle", "d") && !source::rename(plain, "/nowhere", "x") && !source::rename(R"({"a": [1]})", "/a/0", "x"));
    };

    "computed values are placed where they are computed and refused, with the two ways out"_test = [] {
        const auto size = source::place(module, "/entities/0/size");
        expect(size.has_value() && !size->literal && size->what == "an expression" && size->line == 15) << (size ? size->what : size.error());
        const auto refused = source::set(module, "/entities/0/size", "12");
        expect(!refused.has_value() && refused.error().contains("computed at 15:13") && refused.error().contains("change the code there") &&
               refused.error().contains("override `/entities/0/size`"))
            << text_of(refused);
        const auto ground = source::place(module, "/entities/0/at/1");
        expect(ground.has_value() && ground->literal && ground->line == 5) << "a const named once is followed";
        const auto crate = source::place(module, "/entities/2/id");
        expect(crate.has_value() && !crate->literal && crate->what == "a call" && crate->line == 18);
        expect(!source::set(module, "/entities/2/id", R"("c2")").has_value());
        const auto shared = source::place(module, "/theme");
        expect(shared.has_value() && !shared->literal && shared->what == "a spread") << "a member a spread may give";
        expect(source::remove(module, "/entities/2").has_value()) << "an element written as a call is taken out as it is written";
        const auto moved = source::move(module, "/entities/2", "/entities", 0);
        expect(moved.has_value() && moved->find("crate(\"c1\")") < moved->find("id: \"floor\"")) << text_of(moved);
    };

    "a module with no default export, and text that does not read, are said so"_test = [] {
        expect(!source::place("const a = 1;\n", "/a").has_value());
        const auto open = source::place("{ \"a\": [1, 2 }", "/a");
        expect(!open.has_value() && open.error().contains("closes a")) << (open ? std::string("read") : open.error());
        const auto blank = source::Code::of("const a: Map<string, number> = new Map();\nexport default define({ a: 1 });\n");
        expect(blank.has_value() && !blank->json() && blank->text().contains("Map<string, number>")) << "the text kept, its types lexed blank";
    };
}};
