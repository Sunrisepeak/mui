// mlibs.xdef.tool: the registry read from a workspace's manifests (one kind, one owner), a module's canonical
// snapshot, the checker over a tree, and the migration from the earlier suffix.
import std;
import mcpplibs.mtest;
import mlibs.xdef.tool;

using namespace mcpplibs::mtest;
namespace xdef = mlibs::xdef;

namespace {

void write(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// A workspace of two members: one owns `note` (with a define module) and `log` (written by tools).
std::filesystem::path workspace(std::string_view name, std::string_view second = "") {
    const auto root = temp_dir() / name;
    write(root / "mcpp.toml", "[workspace]\nmembers = [\"a\", \"b\"]\n");
    write(root / "a" / "mcpp.toml",
          "[package]\nnamespace = \"demo\"\nname = \"a\"\n[package.metadata.openmui]\nkind = \"module\"\n"
          "[package.metadata.openmui.xdef]\nkinds = { note = 1, log = 2 }\nmodules = { \"demo/define\" = [\"note\"] }\n");
    write(root / "b" / "mcpp.toml", std::format("[package]\nname = \"b\"\n{}", second));
    return root;
}

}  // namespace

UTest cases{"mlibs.xdef.tool", [] {
    "the registry: each owner's kinds from its manifest; one kind, one owner"_test = [] {
        const auto registry = xdef::Registry::read(workspace("registry"));
        expect(registry.has_value()) << (registry ? "" : registry.error());
        if (!registry) return;
        const auto* note = registry->find("note");
        expect(note && note->owner == "demo.a" && note->module == "demo/define" && note->major == 1);
        const auto* log = registry->find("log");
        expect(log && log->module.empty() && log->major == 2);
        expect(registry->problems.empty());
        const auto twice = xdef::Registry::read(workspace("twice", "[package.metadata.openmui.xdef]\nkinds = { note = 1 }\n"));
        expect(twice && twice->problems.size() == 1 && twice->problems[0].contains("two owners")) << "a second owner is a problem";
        expect(xdef::workspace_of(temp_dir() / "registry" / "a") == std::optional(temp_dir() / "registry"));
    };

    "the registry of a repository of its own: the kinds of the packages it takes by path beside it, and its root's"_test = [] {
        // mlibs beside omui, as the split's drill writes them: omui's member takes mlibs' package by path.
        const auto beside = temp_dir() / "beside";
        write(beside / "low" / "mcpp.toml", "[workspace]\nmembers = [\"kinds\"]\n");
        write(beside / "low" / "kinds" / "mcpp.toml",
              "[package]\nnamespace = \"low\"\nname = \"kinds\"\n[package.metadata.openmui.xdef]\nkinds = { note = 1 }\nmodules = { \"low/define\" = [\"note\"] }\n");
        write(beside / "high" / "mcpp.toml",
              "[package]\nname = \"high\"\n[dependencies]\nlow.kinds = { path = \"../low/kinds\" }\n[package.metadata.openmui.xdef]\nkinds = { log = 1 }\n");
        const auto registry = xdef::Registry::read(beside / "high");
        expect(registry.has_value()) << (registry ? "" : registry.error());
        if (!registry) return;
        const auto* note = registry->find("note");
        expect(note && note->owner == "low.kinds" && note->module == "low/define") << "the kind of a package reached by path";
        expect(registry->find("log") != nullptr) << "the root package's own kind";
    };

    "a snapshot: the module's define module from the registry, one canonical form"_test = [] {
        const auto root = workspace("snapshot");
        const auto registry = xdef::Registry::read(root);
        write(root / "a" / "first.note.xdef.ts", "import { defineNote } from \"demo/define\";\nconst size: number = 2;\nexport default defineNote({ b: size, a: [1, \"x\"] });\n");
        const auto text = xdef::snapshot(root / "a" / "first.note.xdef.ts", *registry);
        expect(text && *text == "{\"$format\":\"note@1\",\"note\":{\"b\":2,\"a\":[1,\"x\"]}}\n") << (text ? *text : text.error().text());
        write(root / "a" / "other.note.xdef.ts", "import { defineLog } from \"demo/define\";\nexport default defineLog({});\n");
        expect(!xdef::snapshot(root / "a" / "other.note.xdef.ts", *registry)) << "log has no define module";
    };

    "content made in code: a module's export by its address, the modules owners offer by name, its project's files"_test = [] {
        const auto root = workspace("content", "[package.metadata.typescript.contributes]\nmodule = { name = \"demo/tune\", file = \"typescript/tune.js\" }\n");
        write(root / "b" / "typescript" / "tune.js", "export const tune = (value) => ({ kind: \"tune\", format: \"tune@1\", value });\n");
        const auto registry = xdef::Registry::read(root);
        expect(registry && registry->problems.empty() && registry->offered.size() == 1 && registry->offered[0].name == "demo/tune");
        write(root / "a" / "src" / "keys.ts", "export const low: number[] = [1, 2];\n");
        write(root / "a" / "src" / "songs" / "all.ts", "import { tune } from \"demo/tune\";\nimport { low } from \"../keys\";\n"
                                                      "export const verse = tune({ notes: low });\nexport const chorus = tune({ notes: [...low, 3] });\nexport default chorus;\n");
        const auto at = [&](std::string_view address) { return xdef::content(std::format("{}/a/src/songs/{}", root.generic_string(), address)); };
        const auto whole = at("all.ts"), verse = at("all.ts#verse"), none = at("all.ts#bridge");
        expect(whole && whole->text() == "{\"$format\":\"tune@1\",\"tune\":{\"notes\":[1,2,3]}}\n") << (whole ? whole->text() : whole.error());
        expect(verse && verse->data.kind == "tune" && verse->data.json == "{\"notes\":[1,2]}");
        expect(verse && verse->base == root / "a") << "the paths in it are from its project";
        expect(!none && none.error().contains("no `bridge`") && none.error().contains("chorus, default, verse")) << (none ? "" : none.error());
        // A program's own module comes before the one a workspace offers.
        const std::array own{mlibs::ts::NamedModule{"demo/tune", "export const tune = () => ({ kind: \"own\", format: \"own@1\", value: 1 });\n"}};
        const auto built_in = xdef::content(std::format("{}/a/src/songs/all.ts", root.generic_string()), own);
        expect(built_in && built_in->data.kind == "own");
        // The whole project's: what its entries export and reach, each once; the default export before its other names.
        write(root / "a" / "mcpp.toml", "[package]\nnamespace = \"demo\"\nname = \"a\"\n[package.metadata.openmui.entries]\nsongs = \"src/songs/all.ts#verse\"\n");
        const auto all = xdef::contents(root / "a");
        std::string listed;
        if (all)
            for (const auto& one : all->exports) listed += std::format("{} {};", one.address, one.data.kind);
        expect(eq(listed, std::string("src/songs/all.ts tune;src/songs/all.ts#verse tune;"))) << (all ? "" : all.error());
        expect(all && all->files.size() == 2) << "the entry and what it imports";
        // A value changed where it is written: a constant of another file, followed; what else that changes is said.
        const auto keys = root / "a" / "src" / "keys.ts", songs = root / "a" / "src" / "songs" / "all.ts";
        const auto made = xdef::Made::open(root / "a");
        expect(made && made->entries.size() == 1);
        if (!made) return;
        const auto low = xdef::change(*made, {"src/songs/all.ts#verse", "/notes/1", "7"});
        expect(low && low->file == keys && low->after == "export const low: number[] = [1, 7];\n" && low->was == "2" && low->written == "2") << (low ? low->after : low.error());
        expect(low && low->also == std::vector<std::string>{"src/songs/all.ts /notes/1"}) << "the chorus spreads the same list";
        const auto mine = xdef::change(*made, {"src/songs/all.ts", "/notes/2", "9"});
        expect(!mine && mine.error().contains("`/notes/2` is computed at")) << (mine ? mine->after : mine.error()) << " a list behind a spread has no place by number";
        const auto now = made->contents();
        expect(now && xdef::computed_at(*made, *now, "src/songs/all.ts", "/notes/2") == "src/songs/all.ts:4") << "where code makes it";
        expect(now && !xdef::computed_at(*made, *now, "src/songs/all.ts#verse", "/notes/1") && !xdef::computed_at(*made, *now, "src/songs/all.ts#verse", "/loud"))
            << "a literal, and what is not written";
        const auto absent = xdef::change(*made, {"src/songs/all.ts#bridge", "/notes/0", "1"});
        expect(!absent && absent.error().contains("src/songs/all.ts#verse")) << (absent ? "" : absent.error());
        const std::map<std::filesystem::path, std::string> held{{keys, "export const low: number[] = [0x04, 5];\n"}};
        const auto over = xdef::change(*made, {"src/songs/all.ts#verse", "/notes/0", "6"}, held);
        expect(over && over->before == held.at(keys) && over->after == "export const low: number[] = [6, 5];\n" && over->written == "0x04") << (over ? over->after : over.error());
        // Taken back with what was written there, the bytes are as they were; what is no literal is not written.
        const std::map<std::filesystem::path, std::string> changed{{keys, "export const low: number[] = [6, 5];\n"}};
        const auto back = xdef::change(*made, {"src/songs/all.ts#verse", "/notes/0", "4", "0x04"}, changed);
        expect(back && back->after == held.at(keys)) << (back ? back->after : back.error());
        expect(!xdef::change(*made, {"src/songs/all.ts#verse", "/notes/0", "4", "2 + 2"}, changed).has_value());
        expect(!xdef::change(*made, {"src/songs/all.ts#verse", "/notes/0", "9", "0x04"}, changed).has_value()) << "it does not give the value";
        std::ofstream(songs, std::ios::binary) << "import { tune } from \"demo/tune\";\nimport { knob } from \"mlibs/knob\";\n"
                                                  "export const verse = tune({ notes: [knob(\"first\", 1)], twice: 1 });\n";
        const auto turned = xdef::change(*made, {"src/songs/all.ts", "knob/first", "3"});
        expect(turned && turned->was == "1" && turned->after.contains("knob(\"first\", 3)")) << (turned ? turned->after : turned.error());
        expect(turned && turned->also == std::vector<std::string>{"src/songs/all.ts#verse /notes/0"}) << "what the knob is in";
        const auto added = xdef::change(*made, {"src/songs/all.ts#verse", "/loud", "true"});
        expect(added && added->written.empty() && added->was.empty()) << (added ? added->after : added.error());
        if (added) {
            const std::map<std::filesystem::path, std::string> with{{songs, added->after}};
            const auto out = xdef::change(*made, {"src/songs/all.ts#verse", "/loud", "null"}, with);
            expect(out && out->after == added->before) << (out ? out->after : out.error()) << " a member added is taken out, byte for byte";
        }
        const auto none_entered = xdef::contents(root / "b");
        expect(none_entered && none_entered->exports.empty());
        write(root / "a" / "plain.json", "{\"a\":1}");
        const auto plain = xdef::content(std::format("{}/a/plain.json", root.generic_string()));
        expect(plain && plain->text() == "{\"a\":1}" && plain->data.kind.empty() && plain->base == root / "a") << "any other file as it is";
        const auto twice = xdef::Registry::read(workspace("content-twice", "[package.metadata.typescript.contributes]\nmodule = [{ name = \"x\", file = \"x.js\" }, { name = \"y\" }]\n"));
        expect(twice && twice->problems.size() == 2) << "one that is not there, one that says no file";
    };

    "the checker: an unregistered kind, a stale snapshot"_test = [] {
        const auto root = workspace("check");
        const auto registry = xdef::Registry::read(root);
        write(root / "a" / "first.note.xdef.ts", "import { defineNote } from \"demo/define\";\nexport default defineNote({ a: 1 });\n");
        write(root / "a" / "first.note.xdef.json", "{\"$format\":\"note@1\",\"note\":{\"a\":1}}\n");
        write(root / "a" / "day.log.xdef.jsonl", "{}\n");
        expect(xdef::check(root, *registry).empty()) << "current and registered";
        write(root / "a" / "first.note.xdef.json", "{\"$format\":\"note@1\",\"note\":{\"a\":0}}\n");
        write(root / "b" / "x.stray.xdef.json", "{}\n");
        write(root / "target" / "y.stray.xdef.json", "{}\n");
        write(root / "a" / std::format("z.note.{}.json", xdef::earlier_container), "{}\n");
        write(root / "a" / "bare.note.xdef.json", "{\"note\":{}}\n");
        write(root / "a" / "made.log.xdef.ts", "export default {};\n");
        const auto problems = xdef::check(root, *registry);
        expect(problems.size() == 5);
        expect(std::ranges::any_of(problems, [](const auto& problem) { return problem.file == "a/made.log.xdef.ts" && problem.text.contains("not declared data"); }))
            << "a kind with no define module is made in code, not declared";
        expect(std::ranges::any_of(problems, [](const auto& problem) { return problem.file == "a/bare.note.xdef.json" && problem.text.contains("no \"$format\""); }))
            << "a snapshot names its format";
        expect(std::ranges::any_of(problems, [](const auto& problem) { return problem.text.contains("xdef migrate"); })) << "the earlier suffix";
        expect(std::ranges::any_of(problems, [](const auto& problem) { return problem.file == "a/first.note.xdef.json" && problem.text.contains("evaluates to now"); }));
        expect(std::ranges::any_of(problems, [](const auto& problem) { return problem.file == "b/x.stray.xdef.json" && problem.text.contains("registers the kind stray"); }));
    };

    "a migration: the earlier container's files renamed, the texts that name them rewritten, notes kept"_test = [] {
        // The earlier suffix composed, not written: a migration of this repository leaves this test as it is.
        const auto old = [](std::string_view name, std::string_view extension) { return std::format("{}.{}.{}", name, xdef::earlier_container, extension); };
        const auto root = workspace("migrate");
        const auto registry = xdef::Registry::read(root);
        write(root / "a" / old("first.note", "ts"), "import { defineNote } from \"demo/define\";\nexport default defineNote({ a: 1 });\n");
        write(root / "a" / old("day.log", "jsonl"), "{}\n");
        write(root / "a" / old("other.unknown", "json"), "{}\n");
        write(root / "a" / "src" / "read.cpp", std::format("// reads {}, any {}; skill.{}.md and {} stay\n", old("first.note", "ts"), old("*", "json"),
                                                          xdef::earlier_container, old("x", "tsx")));
        write(root / "notes" / "old.md", old("first.note", "ts") + "\n");
        write(root / "spec" / ".git", "gitdir: elsewhere\n");
        write(root / "spec" / old("x.note", "json"), "{}\n");
        const std::vector<std::string> notes{"notes/"};
        const auto planned = xdef::migrate(root, *registry, false, notes);
        expect(planned.renamed.size() == 2) << "registered kinds only, not another repository's";
        expect(std::filesystem::exists(root / "a" / old("first.note", "ts"))) << "nothing changes without write";
        const auto done = xdef::migrate(root, *registry, true, notes);
        expect(std::filesystem::exists(root / "a" / "first.note.xdef.ts") && std::filesystem::exists(root / "a" / "day.log.xdef.jsonl"));
        expect(std::filesystem::exists(root / "a" / old("other.unknown", "json"))) << "a kind no one registers stays";
        std::ifstream in(root / "a" / "src" / "read.cpp", std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        expect(text == std::format("// reads first.note.xdef.ts, any *.xdef.json; skill.{}.md and {} stay\n", xdef::earlier_container, old("x", "tsx"))) << text;
        std::ifstream note(root / "notes" / "old.md", std::ios::binary);
        expect(std::string{std::istreambuf_iterator<char>(note), {}} == old("first.note", "ts") + "\n");
        expect(std::filesystem::exists(root / "spec" / old("x.note", "json")));
        expect(done.replacements == 2);
    };
    "an embedded tag's table: every file by name with its text, its partitions exported through it"_test = [] {
        const std::vector<std::pair<std::string, std::string>> files{{"b-two.webp", "b_two_art"}, {"a-one.webp", "a_one_art"}};
        const std::string out = mlibs::xdef::emit_embed_index(files, "m", "omui::files", "art_files");
        expect(out.find("export module m:art_files;") != std::string::npos) << out;
        expect(out.find("export import :a_one_art;\nexport import :b_two_art;") != std::string::npos) << "its partitions, sorted, exported";
        expect(out.find("std::array<std::pair<std::string_view, std::string_view>, 2> art_files{{\n    {\"a-one.webp\", a_one_art},\n    {\"b-two.webp\", b_two_art},\n}};") !=
                  std::string::npos) << out;
    };

    "embedding bytes (a picture, a sound): escaped, NULs kept, the length given"_test = [] {
        const std::string bytes("\x89PNG\r\n\x1a\n\0\xff", 10);
        const std::string out = mlibs::xdef::emit_embed(bytes, "art.png", "m", "omui::files", "art_png");
        expect(out.find("\\x89\\x50\\x4e\\x47") != std::string::npos && out.find(", 10}") != std::string::npos) << out;
        expect(out.find("R\"omui(") == std::string::npos) << "not a raw string";
        const std::string text = mlibs::xdef::emit_embed("plain text", "a.toml", "m", "omui::files", "a_toml");
        expect(text.find("R\"omui(plain text)omui\"") != std::string::npos) << text;
    };

    "a unit's header names who makes it again: xdef by default, its owner's generator when it is another's"_test = [] {
        const std::string by_xdef = mlibs::xdef::emit_embed("text", "a.txt", "m", "m", "a_txt");
        expect(by_xdef.starts_with("// Generated by xdef from a.txt. Do not edit: change the file and run\n// xdef embed.\n")) << by_xdef;
        const std::string by_other = mlibs::xdef::emit_embed("text", "a.txt", "m", "m", "a_txt", {.program = "acme-gen", .note = " (acme's test)"});
        expect(by_other.starts_with("// Generated by acme-gen from a.txt. Do not edit: change the file and run\n// acme-gen embed (acme's test).\n")) << by_other;
    };
}};
