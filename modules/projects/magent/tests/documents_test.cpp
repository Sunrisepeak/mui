// A kind's files in a directory as a subject's documents (meng.agent.documents): the four changes and what takes each
// back — a JSON file and a data module's TypeScript both to the bytes —, a move whose places shift under it, a change
// that would not read refused whole, the texts put back as one.
import std;
import mcpplibs.mtest;
import mlibs.json;
import mlibs.ts;
import openas;
import meng.agent;
import meng.agent.documents;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace documents = meng::agent::documents;
using mlibs::json::Document;
using mlibs::json::Node;

namespace {

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const std::filesystem::path& path, std::string_view text) { std::ofstream(path, std::ios::binary) << text; }

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "agent-documents" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

// Trees of named items: {"items": [{"name": …, "items": […]}]}; `<stem>/<name>/<name>…`.
std::expected<documents::Located, std::string> locate(const Node& root, const std::string& stem, std::span<const std::string> inside) {
    std::string pointer;
    Node here = root;
    for (const std::string& name : inside) {
        const auto items = here["items"].items();
        const auto found = std::ranges::find_if(items, [&](const Node& item) { return item["name"].text() == name; });
        if (found == items.end()) return std::unexpected(std::format("`{}` has no item `{}`", stem, name));
        pointer += std::format("/items/{}", found - items.begin());
        here = *found;
    }
    return documents::Located{.pointer = pointer, .inside = pointer + "/items"};
}
std::optional<std::string> nameless(const Node& at) {
    for (const Node& item : at["items"].items()) {
        if (!item["name"].text()) return std::string("an item without a name");
        if (auto why = nameless(item)) return why;
    }
    return std::nullopt;
}

documents::Files json_trees(const std::filesystem::path& directory) {
    return {.name = "tree",
            .suffix = ".tree.xdef.json",
            .directory = directory,
            .locate = locate,
            .refused = [](std::string_view text, std::string_view file) -> std::optional<std::string> {
                const auto document = Document::parse(text, std::string(file));
                return document ? nameless(document->root()) : std::optional(document.error().text());
            }};
}
documents::Files ts_trees(const std::filesystem::path& directory) {
    const auto value = [](std::string_view text, std::string_view file) -> std::expected<std::string, std::string> {
        constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"tree", 1}};
        auto data = mlibs::ts::evaluate_source(text, file, {.modules = {{"test/define", mlibs::ts::define_module(kinds)}}});
        if (!data) return std::unexpected(data.error().text());
        return data->json;
    };
    return {.name = "tree",
            .suffix = ".tree.xdef.ts",
            .directory = directory,
            .locate = locate,
            .refused = [value](std::string_view text, std::string_view file) -> std::optional<std::string> {
                const auto json = value(text, file);
                if (!json) return json.error();
                const auto document = Document::parse(*json, std::string(file));
                return document ? nameless(document->root()) : std::optional(document.error().text());
            },
            .value = value};
}

struct Done {
    std::string error, undo, data;
};
Done change(const documents::Files& files, std::string_view request) {
    const auto asked = agent::parse_request(request);
    expect(fatal(asked.has_value())) << request;
    Done out;
    agent::Answer answer(
        [&](std::string_view record) {
            const auto said = Document::parse(record, "record");
            if (said && said->root()["kind"].text() == "error") out.error = said->root()["text"].text().value_or("?");
            if (said && said->root()["kind"].text() == "data") out.data = said->root()["data"].dump();
        },
        "");
    files.change(asked->op, *asked, answer);
    out.undo = answer.noted()->undo;
    return out;
}

constexpr std::string_view json_tree = R"json({
  "items": [
    { "name": "a", "note": "first",
      "items": [ { "name": "a1" }, { "name": "a2", "note": "x" }, { "name": "a3" } ] },
    { "name": "b" },
    {
      "name": "c",
      "items": [
        { "name": "c1", "items": [ { "name": "deep" } ] },
        { "name": "c2" }
      ]
    }
  ]
}
)json";
// The same tree as a person writes a module: comments, single quotes, a name, a trailing comma.
constexpr std::string_view ts_tree = R"ts(// A tree.
import { defineTree } from 'test/define';

const note: string = "shared";

export default defineTree({
  items: [
    { name: 'a', note, items: [{ name: 'a1' }, { name: 'a2', note: 'x' }, { name: 'a3' }] },
    { name: 'b' },  // the plain one
    {
      name: 'c',
      items: [
        { name: 'c1', items: [{ name: 'deep' }] },
        { name: 'c2' },
      ],
    },
  ],
});
)ts";

// Another document of the same kind, to copy into.
constexpr std::string_view json_other = R"json({
  "items": [
    { "name": "b" }
  ]
}
)json";
constexpr std::string_view ts_other = R"ts(// Another tree.
import { defineTree } from 'test/define';

export default defineTree({
  items: [
    { name: 'b' },
  ],
});
)ts";

// Every item's pointer, and every list's (with its length), of a tree's value.
void places(const Node& at, std::string pointer, std::vector<std::string>& items, std::vector<std::pair<std::string, std::size_t>>& lists) {
    const auto inside = at["items"];
    if (!inside) return;
    lists.emplace_back(pointer + "/items", inside.size());
    std::size_t index = 0;
    for (const Node& item : inside.items()) {
        items.push_back(std::format("{}/items/{}", pointer, index++));
        places(item, items.back(), items, lists);
    }
}

}  // namespace

UTest cases{"meng.agent.documents", [] {
    "set, insert and remove by address: the text changed there alone, each taken back to the bytes — JSON, and a module as a person wrote it"_test = [] {
        for (const bool module : {false, true}) {
            const auto directory = fresh(module ? "edit-ts" : "edit-json");
            const auto files = module ? ts_trees(directory) : json_trees(directory);
            const auto file = directory / ("one" + std::string(files.suffix));
            const std::string_view written = module ? ts_tree : json_tree;
            write(file, written);
            const auto one = [&](std::string_view request, std::string_view now_has) {
                const Done done = change(files, request);
                expect(fatal(done.error.empty())) << done.error;
                const std::string text = read(file);
                expect(text != written && text.contains(now_has)) << text;
                const Done back = change(files, done.undo);
                expect(back.error.empty()) << back.error << done.undo;
                expect(eq(read(file), written)) << request;
                // And done again as the undo's own undo says.
                expect(change(files, back.undo).error.empty() && files.read(read(file), "again")->root().dump() == files.read(text, "text")->root().dump());
                write(file, written);
            };
            one(R"({"op":"tree.set","node":"one/a/a2","property":"note","value":"y"})", "\"y\"");
            one(R"({"op":"tree.set","node":"one/b","property":"note","value":"added"})", "\"added\"");
            one(R"({"op":"tree.set","node":"one/a/a2","property":"note","value":null})", "a2");
            one(R"({"op":"tree.insert","node":"one/a","index":1,"value":{"name":"new"}})", "\"new\"");
            one(R"({"op":"tree.insert","node":"one/b","value":{"name":"first"}})", "\"first\"");  // its list made for it
            one(R"({"op":"tree.remove","node":"one/c/c1"})", "c2");
            one(R"({"op":"tree.remove","node":"one/b"})", "a1");
            one(R"({"op":"tree.move","node":"one/a/a1","into":"one/a","index":3})", "a1");
            one(R"({"op":"tree.move","node":"one/a","into":"one/c","index":0})", "a1");
            one(R"({"op":"tree.move","node":"one/a","into":"one/b","index":0})", "a1");  // into one with no list
            // Several as one, each on what the ones before it left: taken back as one.
            one(R"({"op":"tree.edit","edits":[{"op":"tree.insert","node":"one","index":0,"value":{"name":"zero"}},{"op":"tree.set","node":"one/zero","property":"note","value":"n"},{"op":"tree.remove","node":"one/b"},{"op":"tree.move","node":"one/c/c2","into":"one/zero","index":0}]})", "zero");
        }
    };

    "a copy from another document: its text as written, under a name of its own; where a name is not known there, its values"_test = [] {
        for (const bool module : {false, true}) {
            const auto directory = fresh(module ? "copy-ts" : "copy-json");
            const auto files = module ? ts_trees(directory) : json_trees(directory);
            const auto one = directory / ("one" + std::string(files.suffix)), two = directory / ("two" + std::string(files.suffix));
            const std::string_view written = module ? ts_tree : json_tree, other = module ? ts_other : json_other;
            write(one, written), write(two, other);
            const auto copied = [&](std::string_view request, std::string_view now_has) {
                const Done done = change(files, request);
                expect(fatal(done.error.empty())) << done.error;
                expect(read(two).contains(now_has)) << read(two);
                expect(eq(read(one), written)) << "the document copied from is as it was";
                expect(change(files, done.undo).error.empty()) << done.undo;
                expect(eq(read(two), other)) << "taken back to the byte: " << request;
                return done.data;
            };
            const std::string literal = copied(R"({"op":"tree.insert","node":"two/b","from":"one/c/c1"})",
                                               module ? "{ name: 'c1', items: [{ name: 'deep' }] }" : R"({ "name": "c1", "items": [ { "name": "deep" } ] })");
            expect(!literal.contains("copied_as_values")) << literal;
            (void)copied(R"({"op":"tree.insert","node":"two","from":"one/b"})", "b-2");  // the name is taken there
            if (!module) continue;
            // `note` is a name of the first module's own.
            const std::string values = copied(R"({"op":"tree.insert","node":"two/b","from":"one/a"})", "\"shared\"");
            expect(values.contains(R"("unknown":"note")") && values.contains("copied_as_values")) << values;
        }
    };

    "a move taken back wherever it went: 400 of them at random, and the places that shift under it"_test = [] {
        const auto directory = fresh("moves");
        const auto files = json_trees(directory);
        const auto file = directory / "one.tree.xdef.json";
        write(file, json_tree);
        std::uint32_t seed = 7;
        const auto next = [&](std::size_t below) {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<std::size_t>((seed >> 16) % below);
        };
        int moved = 0;
        for (int round = 0; round < 400; ++round) {
            const auto before = files.open("one");
            expect(fatal(before.has_value())) << before.error();
            std::vector<std::string> items;
            std::vector<std::pair<std::string, std::size_t>> lists;
            places(before->root(), "", items, lists);
            const std::string item = items[next(items.size())];
            const auto [list, length] = lists[next(lists.size())];
            if (list.starts_with(item + "/")) continue;  // into itself
            const std::size_t index = next(length + 1);
            const std::string name = before->root().at(item)["name"].text().value_or("");
            const Done done = change(files, std::format(R"({{"op":"tree.move","file":"one.tree.xdef.json","pointer":"{}","to":"{}","index":{}}})", item, list, index));
            expect(fatal(done.error.empty())) << done.error;
            const auto after = files.open("one");
            // The way back names the item where it is.
            const auto back = agent::parse_request(done.undo);
            expect(after->root().at((*back)["pointer"].text().value_or("?"))["name"].text() == name) << done.undo;
            const std::string kept = read(file);
            expect(change(files, done.undo).error.empty()) << done.undo;
            expect(files.open("one")->root().dump() == before->root().dump()) << item << " → " << list << " " << index << "\n" << files.open("one")->root().dump();
            write(file, kept);
            ++moved;
        }
        expect(moved > 250) << moved;
    };

    "refused, and nothing written: a change that would not read, a node not there, a place not said; the texts put back as one"_test = [] {
        const auto directory = fresh("refused");
        const auto files = json_trees(directory);
        const auto file = directory / "one.tree.xdef.json";
        write(file, json_tree);
        write(directory / "other.tree.xdef.json", R"({"items":[]})");
        for (const auto& [request, why] : {std::pair{R"({"op":"tree.set","node":"one/a","property":"name","value":null})", "an item without a name"},
                                           std::pair{R"({"op":"tree.insert","node":"one/a","value":{"note":"?"}})", "an item without a name"},
                                           std::pair{R"({"op":"tree.remove","node":"one/z"})", "no item `z`"}, std::pair{R"({"op":"tree.remove","node":"two/z"})", "no tree `two` here"},
                                           std::pair{R"({"op":"tree.set","node":"one/a","value":1})", "`property`"}, std::pair{R"({"op":"tree.set","node":"one/a","property":"note"})", "needs `value`"},
                                           std::pair{R"({"op":"tree.remove"})", "names where"}, std::pair{R"({"op":"tree.grow","node":"one/a"})", "not one of the tree's changes"},
                                           std::pair{R"({"op":"tree.move","node":"one/a","into":"other","index":0})", "another document"},
                                           std::pair{R"({"op":"tree.edit","edits":[{"op":"tree.remove","node":"one/a"},{"op":"tree.remove","node":"one/a/a1"}]})", "edits/1: `one` has no item `a`"},
                                           std::pair{R"({"op":"tree.edit","edits":[{"op":"tree.remove","node":"one/a"},{"op":"tree.insert","node":"other","value":{"name":"x"}}]})", "edits/1: an edit's changes are of one document"},
                                           std::pair{R"({"op":"tree.edit"})", "`edits` lists"}}) {
            const Done done = change(files, request);
            expect(done.error.contains(why)) << request << ": " << done.error;
        }
        expect(eq(read(file), std::string(json_tree)));
        const auto before = files.texts();
        expect(eq(before.size(), 2u));
        const std::uint64_t hash = files.hash();
        expect(!files.apply({{"one.tree.xdef.json", R"({"items":[{}]})"}}) && !files.apply({{"../one.tree.xdef.json", "{}"}}));
        expect(files.hash() == hash) << "one that does not read: none written, none removed";
        const auto put = files.apply({{"one.tree.xdef.json", R"({"items":[{"name":"z"}]})"}});
        expect(put && *put == R"({"changed":["one.tree.xdef.json"],"removed":["other.tree.xdef.json"]})") << put.value_or("");
        expect(files.apply(before).has_value() && files.hash() == hash);
    };

    "a path given in a request names something inside the directory it is taken from, on every system"_test = [] {
        expect(documents::below("src/a.ts") && documents::below("a.wav"));
        for (const std::string_view path : {"", "D:x.ts", "C:/x", "/x", "../x", "a/../x", "a//b", "a/", ".", "a\\b"}) expect(!documents::below(path)) << path;
    };

    "what is shown is on its way while its moment changes; the first asked for is no move"_test = [] {
        documents::Moves moves;
        expect(!moves.moving("a", 1, 10) && !moves.moving("a", 1, 11));
        expect(moves.moving("a", 2, 11.1) && moves.moving("a", 2, 11.3) && !moves.moving("a", 2, 11.5));
        expect(!moves.moving("b", 2, 11.1)) << "each by its own";
    };

    "written behind: what waits is what a file is, to the folder too; a whole state alone removes; a version writes nothing"_test = [] {
        const auto directory = fresh("folder");
        std::filesystem::create_directories(directory / "below");
        documents::Writes writes;
        documents::Folder folder{.directory = directory / "", .holds = [](std::string_view name) { return name.ends_with(".txt"); }, .writes = &writes};
        write(directory / "kept.md", "not of the kind");
        expect(folder.put("a.txt", "one").has_value() && !folder.put("below/c.txt", "no").has_value() && !folder.put("b.md", "no").has_value());
        writes.write(directory / "below" / "deep.txt", "deep");
        expect(folder.names() == std::vector<std::string>{"a.txt"}) << "one below the folder is not its own";
        expect(folder.text("a.txt") == std::optional<std::string>("one") && !folder.text("kept.md"));
        // Waiting or on disk, it is found from the directory it is below, however that is spelt.
        const auto applied = folder.apply({{"b.txt", "two"}, {"kept.md", "never written"}});
        expect(applied && *applied == R"({"changed":["b.txt"],"removed":["a.txt"]})") << applied.value_or(applied ? "" : applied.error());
        writes.flush();
        expect(writes.waiting().files == 0u && writes.pending(directory).empty());
        expect(read(directory / "b.txt") == "two" && read(directory / "below" / "deep.txt") == "deep" && !std::filesystem::exists(directory / "a.txt"));
        expect(eq(read(directory / "kept.md"), std::string("not of the kind")));

        documents::Folder version = folder;
        version.fixed = std::map<std::string, std::string>{{"z.txt", "of a version"}};
        expect(version.names() == std::vector<std::string>{"z.txt"} && version.text("z.txt") == std::optional<std::string>("of a version"));
        const std::uint64_t was = version.hash();
        expect(version.apply({{"y.txt", "another"}}).has_value() && version.hash() != was && version.texts().contains("y.txt"));
        writes.flush();
        expect(folder.names() == std::vector<std::string>{"b.txt"}) << "a version's state is its own";
    };

    "a project's declared files are in its data/ too: read from both places, each written where it is, a new one there"_test = [] {
        const auto directory = fresh("project");
        documents::Writes writes;
        documents::Folder folder{.directory = directory, .holds = [](std::string_view name) { return name.ends_with(".txt"); }};
        std::filesystem::create_directories(directory / "data" / "below");
        write(directory / "data" / "a.txt", "in data");
        expect(folder.names().empty() && folder.file("a.txt") == directory / "a.txt") << "a directory that is no project: its own files alone";
        write(directory / "mcpp.toml", "[package]\nname = \"p\"\n");
        write(directory / "b.txt", "its own"), write(directory / "data" / "b.txt", "hidden by the directory's"), write(directory / "data" / "below" / "c.txt", "below");
        for (const bool behind : {false, true}) {
            folder.writes = behind ? &writes : nullptr;
            expect(folder.texts() == std::map<std::string, std::string>{{"a.txt", "in data"}, {"b.txt", "its own"}}) << behind;
            expect(folder.put("a.txt", "again").has_value() && folder.put("b.txt", "again").has_value() && folder.put("new.txt", "new").has_value());
            expect(folder.text("a.txt") == std::optional<std::string>("again") && folder.file("new.txt") == directory / "data" / "new.txt");
            writes.flush();
            expect(read(directory / "data" / "a.txt") == "again" && read(directory / "b.txt") == "again" && read(directory / "data" / "new.txt") == "new") << behind;
            const auto applied = folder.apply({{"a.txt", "in data"}, {"b.txt", "its own"}});
            expect(applied && *applied == R"({"changed":["a.txt","b.txt"],"removed":["new.txt"]})") << applied.value_or(applied ? "" : applied.error());
            writes.flush();
            expect(!std::filesystem::exists(directory / "data" / "new.txt") && read(directory / "data" / "b.txt") == "hidden by the directory's");
        }
    };

    "a write that failed behind is tried again by a flush and at the end, and what is left is said"_test = [] {
        const auto directory = fresh("again");
        // A directory where the file is to be: the write fails for as long as it is there.
        const auto blocked = directory / "a.txt";
        std::filesystem::create_directories(blocked / "inside");
        {
            documents::Writes writes;
            writes.write(blocked, "one");
            writes.flush();
            documents::Writes::Waiting left = writes.waiting();
            expect(left.files == 1u && left.why.contains("a.txt")) << left.why;
            expect(writes.read(blocked) == std::optional<std::string>("one")) << "readers have its latest text";
            std::filesystem::remove_all(blocked);
            writes.flush();  // what `save` does: tried again
            left = writes.waiting();
            expect(left.files == 0u && left.why.empty()) << left.files << left.why;
            expect(eq(read(blocked), std::string("one")));

            const auto later = directory / "b.txt";
            std::filesystem::create_directories(later / "inside");
            writes.write(later, "two");
            writes.flush();
            expect(writes.waiting().files == 1u);
            std::filesystem::remove_all(later);
        }  // … and at the end
        expect(std::filesystem::is_regular_file(directory / "b.txt") && read(directory / "b.txt") == "two");
    };

    "what was made of a text is kept while it is the same; a file's hash while the file is"_test = [] {
        documents::Kept<int> kept;
        expect(!kept.find("a", "text") && !kept.has("a"));
        kept.keep("a", "text", 3);
        expect(kept.find("a", "text") && *kept.find("a", "text") == 3 && !kept.find("a", "other") && kept.has("a"));
        kept.drop("a");
        expect(!kept.has("a"));

        const auto file = fresh("hashes") / "f";
        documents::FileHashes hashes;
        expect(!hashes.of(file).has_value());
        write(file, "abc");
        const auto first = hashes.of(file);
        expect(first == std::optional<std::string>("sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")) << first.value_or("");
        write(file, "abcd");
        expect(hashes.of(file).has_value() && hashes.of(file) != first);
    };

    "in one look a file is asked of the disk once, however often it is read; what this program writes is seen at once, what another does in the next look"_test = [] {
        const auto file = fresh("one-look") / "f";
        documents::DiskTexts& texts = documents::disk_texts();
        const auto read = [&] { return documents::read_through(nullptr, file).value_or("none"); };
        write(file, "one");  // written this moment: without a look each reading asks and reads
        expect(read() == "one");
        {
            const documents::Look look;
            const std::uint64_t asked = texts.asked(), reads = texts.reads();
            for (int again = 0; again < 100; ++again) expect(read() == "one");
            expect(eq(texts.asked() - asked, 1u) && eq(texts.reads() - reads, 1u));
            const documents::Look within;  // the same one
            expect(read() == "one" && eq(texts.asked() - asked, 1u));
            expect(documents::write_through(nullptr, file, "two").has_value());
            expect(eq(read(), std::string("two"))) << "its own write";
            documents::Writes behind;
            const auto through = [&] { return documents::read_through(&behind, file).value_or("none"); };
            behind.write(file, "three");
            expect(eq(through(), std::string("three"))) << "waiting to be written";
            behind.flush();
            expect(eq(through(), std::string("three"))) << "and once it is";
            write(file, "four");
        }
        expect(eq(read(), std::string("four"))) << "another program's, after it";
    };

    "a file looked at again and again is read once while it stays; changed, or written a moment ago, it is read again"_test = [] {
        const auto file = fresh("disk-texts") / "f";
        documents::DiskTexts texts(1024);
        const auto look = [&] {
            const auto text = texts.text(file);
            return text ? std::optional<std::string>(text->text) : std::nullopt;
        };
        // As if written a minute ago, or whenever.
        const auto written = [&](std::string_view text, std::chrono::seconds ago) {
            write(file, text);
            std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() - ago);
        };
        expect(!look().has_value() && texts.reads() == 0u);
        written("abc", std::chrono::seconds(60));
        for (int again = 0; again < 100; ++again) expect(look() == "abc");
        expect(eq(texts.reads(), 1u)) << "a hundred looks, one read";
        expect(texts.text(file)->hash == documents::text_hash("abc"));
        written("xyz", std::chrono::seconds(30));  // the same size, another time
        expect(look() == "xyz" && look() == "xyz");
        expect(eq(texts.reads(), 2u));
        // Written this moment: a second write may leave its size and its time as they are, so every look reads.
        write(file, "one");
        expect(look() == "one");
        const auto when = std::filesystem::last_write_time(file);
        write(file, "two");
        std::filesystem::last_write_time(file, when);
        expect(look() == "two") << "the same size and the same time, and still seen";
        // Gone, and there again; one larger than what may be kept is read each time, and is whole.
        std::filesystem::remove(file);
        expect(!look().has_value());
        written(std::string(4096, 'x'), std::chrono::seconds(60));
        expect(look() == std::string(4096, 'x') && look() == std::string(4096, 'x'));
    };

    "a folder's hash is its names' and texts', whichever way it is reached: from disk, waiting to be written, or of a version"_test = [] {
        const auto directory = fresh("folder-hash");
        documents::Writes writes;
        documents::Folder folder{.directory = directory, .holds = [](std::string_view name) { return name.ends_with(".txt"); }, .writes = &writes};
        const std::uint64_t empty = folder.hash();
        write(directory / "a.txt", "one");
        const std::uint64_t one = folder.hash();
        expect(one != empty);
        expect(folder.put("b.txt", "two").has_value());
        const std::uint64_t waiting = folder.hash();
        writes.flush();
        expect(eq(folder.hash(), waiting)) << "on disk as it was while it waited";
        documents::Folder version{.directory = {}, .holds = folder.holds, .fixed = std::map<std::string, std::string>{{"a.txt", "one"}, {"b.txt", "two"}}};
        expect(eq(version.hash(), waiting) && waiting != one);
    };
}};
