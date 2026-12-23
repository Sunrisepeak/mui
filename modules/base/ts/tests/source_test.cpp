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

    "a project's modules: an export followed through names and imports to what writes it, a value of an item from the literal that made it"_test = [] {
        const std::map<std::string, std::string> files{
            {"src/stage.ts", "export const ORANGE: string = \"#f80\";\nexport const water = { id: \"water\" };\n"
                             "const sizes = { big: 2 };\nexport const extra = () => [water];\nexport default ORANGE;\n"},
            {"src/shots/walk.ts", "import { animation } from \"hanim\";\nimport ink, { ORANGE as warm, extra } from \"../stage\";\n"
                                  "import { unknown } from \"meng\";\n"
                                  "const seconds = 4 * 2;\nconst curve = { id: \"curve\", stroke: { color: warm, width: 5 } };\n"
                                  "export const walk = animation({\n  seconds,\n  ink,\n  tint: unknown,\n"
                                  "  objects: [...extra(), curve, { id: \"law\", glow: 1.1 }, extra()],\n});\n"
                                  "const fall = animation({ speed: 3 });\nexport default fall;\nexport { walk as stroll };\n"},
        };
        const source::Imports imports = [&](std::string_view from, std::string_view specifier) -> std::optional<source::Module> {
            const auto file = (std::filesystem::path(from).parent_path() / specifier).lexically_normal().generic_string() + ".ts";
            const auto found = files.find(file);
            return found == files.end() ? std::nullopt : std::optional(source::Module{file, found->second});
        };
        const std::string& text = files.at("src/shots/walk.ts");
        const source::Module walk{"src/shots/walk.ts", text};
        const auto export_of = [&](std::string_view name, std::string_view pointer) { return source::From{.module = walk, .exported = std::string(name), .literal = 0, .pointer = std::string(pointer)}; };
        const auto literal = [&](std::string_view written, std::string_view pointer) { return source::From{.module = walk, .exported = {}, .literal = text.find(written), .pointer = std::string(pointer)}; };
        const auto where = [&](const source::From& from) {
            const auto found = source::place(from, imports);
            if (!found) return found.error();
            return std::format("{}:{}:{}{}", found->file, found->place.line, found->place.column, found->place.literal ? "" : " " + found->place.what);
        };
        expect(eq(where(export_of("default", "/speed")), std::string("src/shots/walk.ts:12:33")));
        expect(eq(where(export_of("walk", "/ink")), std::string("src/stage.ts:1:31"))) << "a default import, to what writes it";
        expect(eq(where(export_of("stroll", "/seconds")), std::string("src/shots/walk.ts:4:17 an expression"))) << "computed where it is computed";
        expect(source::place(export_of("default", "/loops"), imports).transform([](const source::Written& one) { return one.absent; }) == true) << "not written is not computed";
        expect(eq(where(export_of("walk", "/tint")), std::string("src/shots/walk.ts:9:9 a name"))) << "an import that is no file of the project's";
        // The data's second object is `curve`: in the source it follows a spread. What made it says where it is.
        expect(eq(where(literal("{ id: \"curve\"", "/stroke/width")), std::string("src/shots/walk.ts:5:60")));
        expect(eq(where(literal("{ color: warm", "/color")), std::string("src/stage.ts:1:31"))) << "a const of another module, under another name";
        expect(where(export_of("walk", "/objects/1/stroke/width")).contains("a spread")) << "from the export alone nothing says which it is";

        const auto set = source::set(literal("{ id: \"law\"", "/glow"), "2", imports);
        std::string law = text;
        law.replace(law.find("1.1"), 3, "2");
        expect(set && set->file == "src/shots/walk.ts" && set->text == law) << (set ? set->text : set.error());
        const auto shared = source::set(export_of("walk", "/ink"), "\"#08f\"", imports);
        expect(shared && shared->file == "src/stage.ts" && shared->text.contains("ORANGE: string = \"#08f\";")) << (shared ? shared->text : shared.error());
        const auto added = source::set(export_of("default", "/loops"), "true", imports);
        expect(added && added->text.contains("animation({ speed: 3, loops: true })")) << (added ? added->text : added.error());
        // Taken out again, what was added leaves the text as it was, byte for byte.
        const auto taken = added ? source::unset({.module = *added, .exported = "default", .literal = 0, .pointer = "/loops"}, imports) : added;
        expect(taken && taken->text == text) << (taken ? taken->text : taken.error());
        expect(!source::unset(export_of("walk", "/seconds/nothing"), imports).has_value());
        const auto refused = source::set(export_of("walk", "/seconds"), "9", imports);
        expect(!refused && refused.error().starts_with("`/seconds` is computed at src/shots/walk.ts:4:17 (an expression: `4 * 2`)"))
            << (refused ? std::string("set") : refused.error());
        expect(!source::place({.module = walk, .exported = {}, .literal = 3, .pointer = "/a"}, imports).has_value()) << "no bracket is there: another text";
        // What a define function nests under a member of its own is written without it.
        const source::Module film{"src/film.ts", "export default video({ fps: 24, cut: [{ seconds: 3 }] });\n"};
        const auto nested = source::set({.module = film, .exported = "default", .literal = 0, .pointer = "/from/cut/0/seconds"}, "4", imports);
        expect(nested && nested->text == "export default video({ fps: 24, cut: [{ seconds: 4 }] });\n") << (nested ? nested->text : nested.error());
        const auto made = source::set({.module = film, .exported = "default", .literal = 0, .pointer = "/timeline/length"}, "9", imports);
        expect(!made && made.error().starts_with("`/timeline` is computed at src/film.ts:1:16 (by the call there")) << (made ? made->text : made.error());
        expect(!source::place(export_of("run", "/a"), imports).has_value());

        const std::string knobs = "const a = knob(\"pace\", 1.15, { max: 2 }), b = knob(\"lift\", 1 + 1);\n";
        const auto turned = source::set_knob(knobs, 1, "pace", "1.4");
        expect(turned && *turned == "const a = knob(\"pace\", 1.4, { max: 2 }), b = knob(\"lift\", 1 + 1);\n") << (turned ? *turned : turned.error());
        const auto computed = source::set_knob(knobs, 1, "lift", "3");
        expect(!computed && computed.error().contains("computed at 1:60")) << (computed ? *computed : computed.error());
        expect(!source::set_knob(knobs, 2, "pace", "1").has_value());
    };

    "a list of a project's: added to, taken from and put in another order where it is written, its items by what made them"_test = [] {
        const std::string text = "import { grains, shot, water, word } from \"./stage\";\n"
                                 "export const gone = animation(\n  shot(4, [water, ...word(),\n      // its dark body\n      { id: \"body\", color: \"#000\" },\n"
                                 "      grains(0.3), { id: \"dot\", at: [1, 2] }]));\n";
        const source::Module gone{"src/gone.ts", text}, stage{"src/stage.ts", "export const water = { id: \"water\", rough: 0.1 };\n"};
        const source::Imports imports = [&](std::string_view, std::string_view specifier) { return specifier == "./stage" ? std::optional(stage) : std::nullopt; };
        // The data: water, the two a spread gives, body, what `grains` gives, dot — each with the literal that made it.
        const std::vector<source::Made> elements{{"src/stage.ts", stage.text.find('{')}, {"src/stage.ts", 900}, {"src/stage.ts", 900}, {"src/gone.ts", text.find("{ id: \"body\"")}, {"src/stage.ts", 950},
                                                 {"src/gone.ts", text.find("{ id: \"dot\"")}};
        const source::From list{.module = gone, .exported = {}, .literal = text.find("[water"), .pointer = {}, .elements = elements};
        const auto with = [&](std::string_view was, std::string_view now) {
            std::string out = text;
            return out.replace(out.find(was), was.size(), now);
        };
        const auto said = [](const auto& one) { return one ? std::string("done") : one.error(); };
        const auto put = [&](std::size_t index) { return source::insert(list, index, "{ id: \"new\" }", imports); };
        const auto last = put(6), before = put(3), after_water = put(1), between = put(2);
        expect(last && last->text == with("[1, 2] }]", "[1, 2] },\n      { id: \"new\" }]")) << said(last) << (last ? last->text : "");
        expect(before && before->text == with("{ id: \"body\"", "{ id: \"new\" },\n      { id: \"body\"")) << said(before) << (before ? before->text : "");
        expect(after_water && after_water->text.contains("[water, { id: \"new\" },") && after_water->text.contains("...word()")) << said(after_water) << (after_water ? after_water->text : "");
        expect(!between && between.error().contains("/2` is made by what the list at src/gone.ts:3:")) << said(between) << " between two that one spread gives";

        const auto taken = source::remove(list, 4, imports);
        expect(taken && taken->item == "grains(0.3)" && !taken->module.text.contains("0.3")) << said(taken) << " a call between two known by what made them";
        if (taken) {
            auto fewer = elements;
            fewer.erase(fewer.begin() + 4);
            fewer[4].literal = taken->module.text.find("{ id: \"dot\"");
            const auto back = source::insert({.module = taken->module, .exported = {}, .literal = taken->module.text.find("[water"), .pointer = {}, .elements = fewer}, 4, taken->item, imports);
            expect(back && source::same_code(back->text, text)) << said(back) << (back ? back->text : "");
        }
        const auto first = source::move(list, 5, 3, imports), whole = source::move(list, 3, 6, imports);
        expect(first && first->text.find("\"dot\"") < first->text.find("\"body\"") && first->text.find("\"body\"") < first->text.find("grains(0.3)")) << said(first) << (first ? first->text : "");
        expect(whole && whole->text.find("\"dot\"") < whole->text.find("\"body\"")) << said(whole) << (whole ? whole->text : "");
        expect(!source::remove(list, 1, imports).has_value()) << "what a spread gives is not taken out by itself";
        // An element of it, written after a spread: known by its place among the data's.
        auto light = list;
        light.pointer = "/4";
        const auto where = source::place(light, imports);
        expect(where && where->place.what == "a call" && text.substr(where->place.begin).starts_with("grains(0.3)")) << (where ? where->place.what : where.error());
        expect(source::same_code("a([1, 2]) // two\n", "a([1,\n2])") && !source::same_code("a([1, 2])", "a([2, 1])"));
        expect(source::one_item("low[0]") && source::one_item("{ a: 1 }") && !source::one_item("1, 2") && !source::one_item("...low") && !source::one_item("1]); evil(["));
    };

    "a script's literals marked: each object and list as it is made, no block, parameter, pattern or place in a list; the lines as they were"_test = [] {
        const auto marked = [](std::string_view script) {
            const auto out = source::marked(script, 1);
            return out ? out->code : std::string("not read");
        };
        expect(eq(marked("const a = { b: [1, 2], c: d ? [3] : { e: 1 } };"), std::string("const a = __made(1,{ b: __made(2,[1, 2]), c: d ? __made(3,[3]) : __made(4,{ e: 1 }) });")));
        expect(eq(marked("export default make({ at: from[0], [key]: 1 }, ...[x]);"), std::string("export default make(__made(1,{ at: from[0], [key]: 1 }), ...__made(2,[x]));")));
        expect(eq(marked("const [a, { b }] = pair; ({ c } = one); for (const [k, v] of [[1, 2]]) { use(k); }"),
                  std::string("const [a, { b }] = pair; ({ c } = one); for (const [k, v] of __made(1,[__made(2,[1, 2])])) { use(k); }")));
        expect(eq(marked("const f = ({ speed = 5, more = {} } = {}, [x, y]) => ({ speed, at: [x, y] });"),
                  std::string("const f = ({ speed = 5, more = __made(1,{}) } = __made(2,{}), [x, y]) => (__made(3,{ speed, at: __made(4,[x, y]) }));")));
        expect(eq(marked("function g([a]) { if (a) { return { a }; } label: { a; } return\n[a]; }"), std::string("function g([a]) { if (a) { return __made(1,{ a }); } label: { a; } return\n[a]; }")));
        expect(eq(marked("switch (k) { case 1: { break; } } const h = () => { k; }, i = () => [k], t = `${[1][0]}`;"),
                  std::string("switch (k) { case 1: { break; } } const h = () => { k; }, i = () => __made(1,[k]), t = `${[1][0]}`;")));
        expect(eq(marked("const o = { each(e) { e; }, get x() { return 1; }, y: () => { }, ...{ z: 1 } };\nimport { p } from \"q\";\nexport { o };"),
                  std::string("const o = __made(1,{ each(e) { e; }, get x() { return 1; }, y: () => { }, ...__made(2,{ z: 1 }) });\nimport { p } from \"q\";\nexport { o };")));
        const std::string script = "const a = [1,\n  { b: 2 }];\n";
        const auto where = source::marked(script, 7);
        expect(where && where->literals == std::vector<std::size_t>{script.find('['), script.find('{')} && where->code.contains("__made(7,[") && where->code.contains("__made(8,{"));
        expect(where && std::ranges::count(where->code, '\n') == 2 && where->added.size() == 4);
    };

    "the numbers of an expression, those added first; one of them written with the fewest digits is its reader's"_test = [] {
        const std::string text = "const at = [STEM.x + 1.5, 0.7 * SIZE - 0.4, -(front / 2), 0x10 + a[3]];\n";
        const auto of = [&](std::string_view expression) {
            std::string out;
            const std::size_t begin = text.find(expression);
            for (const source::Number& one : source::numbers(text, begin, begin + expression.size())) out += std::format("{} ", text.substr(one.begin, one.end - one.begin));
            return out;
        };
        expect(eq(of("STEM.x + 1.5"), std::string("1.5 "))) << of("STEM.x + 1.5");
        expect(eq(of("0.7 * SIZE - 0.4"), std::string("0.4 0.7 "))) << of("0.7 * SIZE - 0.4");
        expect(eq(of("-(front / 2)"), std::string("2 "))) << of("-(front / 2)");
        expect(eq(of("0x10 + a[3]"), std::string("3 "))) << of("0x10 + a[3]");
    };
}};
