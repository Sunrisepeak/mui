// hanim's animation documents as a designed subject (meng.agent.design@1; the plan's H1, H2): the design service's
// suite on a directory holding a copy of an example; edits spliced at a pointer, the rest of the text byte for byte
// and an edit's inverse giving it back; the same write by a node and by a file and pointer; a write the document
// would not read refused with nothing written; without a directory, the `hanim` command's subject is not designed.
import std;
import hanim.studio;
import openas;
import meng.agent.cts;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.hash;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace contract = meng::agent::cts;
namespace studio = hanim::studio;
namespace edit = hanim::studio::edit;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

// A directory of its own holding a copy of an example, made anew each time.
std::filesystem::path fresh(std::string_view example) {
    static int made = 0;
    const auto directory = temp_dir() / std::format("design-{}", ++made);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / std::format("{}.animation.xdef.json", example), directory / std::format("{}.animation.xdef.json", example));
    return directory;
}

std::string read_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

std::vector<std::string> asked(agent::Session& session, std::string_view line) {
    std::vector<std::string> out;
    session.request(line, [&](std::string_view record) { out.emplace_back(record); });
    return out;
}

constexpr std::string_view document = R"({
  "objects": [
    { "id": "a", "at": [1, 2] },
    { "id": "b", "at": [3, 4], "fill": "#ffffff" }
  ],
  "program": { "do": "sequence", "items": [] }
}
)";

}  // namespace

static UTest cases{"studio.design", [] {
    contract::declare_design({.make = [] { return std::make_unique<studio::Documents>(fresh("bounce")); },
                              .address = "bounce/objects/ball",
                              .property = "fill",
                              .value = R"("#3366ff")",
                              .picture = "bounce",
                              .x = 120,
                              .y = 70,
                              .time = 0,
                              .drawn = "bounce/objects/ball"},
                             {.subject = "hanim.documents"});
    // A document with a world: its nodes placed in three dimensions (the facet `world`), a pixel of the crate.
    contract::declare_design({.make = [] { return std::make_unique<studio::Documents>(fresh("world-orbit")); },
                              .address = "world-orbit/world/crate",
                              .property = "color",
                              .value = R"("#3366ff")",
                              .picture = "world-orbit",
                              .x = 169,
                              .y = 157,
                              .time = 0,
                              .drawn = "world-orbit/world/crate",
                              .world = "world-orbit/world"},
                             {.subject = "hanim.documents.world"});
    // The same suite with the documents written off the caller's thread (a window's): every reading, the sources and
    // the history see each edit at once, written yet or not.
    contract::declare_design({.make =
                                  [] {
                                      auto made = std::make_unique<studio::Documents>(fresh("bounce"));
                                      made->write_behind(true);
                                      return made;
                                  },
                              .address = "bounce/objects/ball",
                              .property = "fill",
                              .value = R"("#3366ff")",
                              .picture = "bounce",
                              .x = 120,
                              .y = 70,
                              .time = 0,
                              .drawn = "bounce/objects/ball"},
                             {.subject = "hanim.documents.behind"});

    "a world's node placed (`place`): its `at` and `rotation` in one batch, a size as the scale times its change, undone whole"_test = [] {
        const auto directory = fresh("world-orbit");
        const auto file = directory / "world-orbit.animation.xdef.json";
        const std::string before = read_text(file);
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "ana", {}}});
        const auto placed = asked(session, R"({"op":"place","subject":"document","of":"world-orbit/world","at":"world-orbit/world/crate","position":[0.5,0.25,0],"rotation":[0,0.7071068,0,0.7071068]})");
        expect(placed.back().contains("\"exitCode\":0")) << placed.front();
        const std::string after = read_text(file);
        expect(after.contains("\"at\": [0.5, 0.25, 0]") && after.contains("\"rotation\": [0, 0.7071068, 0, 0.7071068]")) << after.substr(after.find("\"crate\""), 160);
        const auto changes = asked(session, R"({"op":"changes"})");
        expect(changes.front().contains("\"batch\":1") && !changes.front().contains("\"batch\":2")) << "one batch: " << changes.front();
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(read_text(file) == before) << "taken back whole, to the byte";
        // The ball is 0.7 across: made 1.4, its scale (none: 1) is 2.
        expect(asked(session, R"({"op":"place","of":"world-orbit/world","at":"world-orbit/world/ball","size":[1.4,1.4,1.4]})").back().contains("\"exitCode\":0"));
        expect(read_text(file).contains("\"scale\": 2")) << read_text(file).substr(read_text(file).find("\"ball\""), 160);
        const auto nowhere = asked(session, R"({"op":"place","of":"world-orbit/world","at":"world-orbit/world/moon","position":[0,0,0]})");
        expect(nowhere.front().contains("not-found") && nowhere.front().contains("\"next\"")) << nowhere.front();
        const auto flat = asked(session, R"({"op":"place","of":"bounce","at":"bounce/objects/ball","position":[0,0,0]})");
        expect(flat.front().contains("not-found")) << "no world there: " << flat.front();
    };

    "written behind: an edit read at once, on disk once flushed, its undo too — in order, the bytes it had"_test = [] {
        const auto directory = fresh("bounce");
        const auto file = directory / "bounce.animation.xdef.json";
        const std::string before = read_text(file);
        studio::Documents documents(directory);
        documents.write_behind(true);
        agent::SubjectSession session({&documents});
        for (const std::string_view fill : {R"("#000001")", R"("#000002")", R"("#3366ff")"}) {
            const auto said = asked(session, std::format(R"({{"op":"document.set","node":"bounce/objects/ball","property":"fill","value":{}}})", fill));
            expect(said.back().contains("\"exitCode\":0")) << said.back();
        }
        const auto props = asked(session, R"({"op":"props","subject":"document","at":"bounce/objects/ball"})");
        expect(props.front().contains(R"(#3366ff)")) << "read at once: the latest edit";
        expect(documents.sources()->texts().at("bounce.animation.xdef.json").contains("#3366ff")) << "the sources see it too";
        documents.flush();
        expect(read_text(file).contains(R"("fill": "#3366ff")")) << "on disk once flushed, the last of three";
        for (int step = 0; step < 3; ++step) expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        documents.flush();
        expect(read_text(file) == before) << "three edits undone: the very bytes it had";
    };

    "written behind into a directory named with a trailing separator: read at once, on disk once flushed"_test = [] {
        const auto directory = fresh("bounce");
        studio::Documents documents(std::filesystem::path(directory) += std::filesystem::path::preferred_separator);
        documents.write_behind(true);
        agent::SubjectSession session({&documents});
        const auto said = asked(session, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#000003"})");
        expect(said.back().contains("\"exitCode\":0")) << said.back();
        expect(documents.sources()->texts().at("bounce.animation.xdef.json").contains("#000003")) << "the sources see the edit before the disk";
        documents.flush();
        expect(read_text(directory / "bounce.animation.xdef.json").contains(R"("fill": "#000003")"));
    };

    "a write the disk would not keep stays what readers get, and is tried again: the next settle says why until it can"_test = [] {
        const auto directory = fresh("bounce");
        const auto file = directory / "held.animation.xdef.json";
        std::filesystem::create_directories(file / "inside");  // a directory where the file would be: no write replaces it
        studio::DocumentWrites writes;
        writes.write(file, std::string("{}"));
        writes.flush();
        expect(writes.read(file) == std::optional<std::string>("{}")) << "its readers have the text";
        const auto refused = writes.settle(directory);
        expect(!refused.has_value() && refused.error().contains("held.animation.xdef.json") && refused.error().contains("not on disk yet"))
            << (refused ? std::string("settled") : refused.error());
        std::filesystem::remove_all(file);
        expect(writes.settle(directory).has_value()) << "written once it can be";
        expect(read_text(file) == "{}");
    };

    "an edit is spliced where it is, and its inverse gives the text back byte for byte"_test = [] {
        const auto replaced = edit::set(document, "/objects/1/fill", R"("#3366ff")");
        expect(replaced.has_value() && replaced->contains(R"("fill": "#3366ff")")) << (replaced ? *replaced : replaced.error());
        expect(edit::set(*replaced, "/objects/1/fill", R"("#ffffff")") == std::string(document)) << "set back";
        const auto added = edit::set(document, "/objects/0/fill", R"("#000000")");
        expect(added.has_value() && added->contains(R"({ "id": "a", "at": [1, 2], "fill": "#000000" })")) << (added ? *added : added.error());
        expect(edit::set(*added, "/objects/0/fill", "null") == std::string(document)) << "a member added, then taken out";
        expect(edit::set(document, "/objects/0/ease", "null") == std::string(document)) << "absent, and to be absent";
        const auto inserted = edit::insert(document, "/objects", 1, R"({ "id": "c" })");
        expect(inserted.has_value() && inserted->find(R"("id": "c")") < inserted->find(R"("id": "b")")) << (inserted ? *inserted : inserted.error());
        expect(edit::remove(*inserted, "/objects/1") == std::string(document)) << "inserted, then removed";
        const auto first = edit::insert(document, "/program/items", 0, R"({ "do": "wait" })");
        expect(first.has_value() && first->contains(R"("items": [{ "do": "wait" }])")) << (first ? *first : first.error());
        const auto moved = edit::move(document, "/objects/1", "/objects", 0);
        expect(moved.has_value() && moved->find(R"("id": "b")") < moved->find(R"("id": "a")")) << (moved ? *moved : moved.error());
        expect(edit::move(*moved, "/objects/1", "/objects", 0) == std::string(document)) << "moved back";
        expect(!edit::set(document, "/objects/5/fill", "1").has_value() && !edit::remove(document, "/nowhere").has_value());
    };

    "the same write by a node and by a file and its pointer: the same text, the rest byte for byte"_test = [] {
        const auto one = fresh("bounce"), other = fresh("bounce");
        const auto before = read_text(one / "bounce.animation.xdef.json");
        studio::Documents by_node(one), by_file(other);
        agent::SubjectSession first({&by_node}), second({&by_file});
        const auto node = asked(first, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#3366ff"})");
        const auto file = asked(second, R"({"op":"document.set","file":"bounce.animation.xdef.json","pointer":"/objects/1/fill","value":"#3366ff"})");
        expect(node.back().contains("\"exitCode\":0") && file.back().contains("\"exitCode\":0")) << node.front() << file.front();
        const auto after = read_text(one / "bounce.animation.xdef.json");
        expect(after == read_text(other / "bounce.animation.xdef.json")) << "the same text either way";
        expect(after.size() == before.size() && after != before) << "one value changed, of the same length";
        expect(node.front().contains(R"("before":"#ff6a3d")")) << node.front();
    };

    "a write the document would not read is refused, and nothing is written"_test = [] {
        const auto directory = fresh("bounce");
        const auto before = read_text(directory / "bounce.animation.xdef.json");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto refused = asked(session, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"not a colour"})");
        expect(refused.front().contains("\"code\":\"invalid-argument\"") && refused.front().contains("/objects/1/fill")) << refused.front();
        expect(read_text(directory / "bounce.animation.xdef.json") == before);
        const auto outside = asked(session, R"({"op":"document.set","file":"../elsewhere.animation.xdef.json","pointer":"/size","value":[1,1]})");
        expect(outside.front().contains("no document of this directory")) << outside.front();
    };

    "structure by the kinds' requests: a step inserted into the program, moved, and taken out"_test = [] {
        const auto directory = fresh("bounce");
        const auto before = read_text(directory / "bounce.animation.xdef.json");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto inserted = asked(session, R"({"op":"document.insert","node":"bounce/program","index":0,"value":{"do":"wait","duration":0.25}})");
        expect(inserted.back().contains("\"exitCode\":0")) << inserted.front();
        const auto tree = asked(session, R"({"op":"tree","subject":"document","at":"bounce/program"})");
        expect(tree.front().contains(R"("address":"bounce/program/0","kind":"step","label":"wait · 0.25 s")")) << tree.front();
        expect(asked(session, R"({"op":"document.move","node":"bounce/program/0","into":"bounce/program","index":7})").back().contains("\"exitCode\":0"));
        expect(asked(session, R"({"op":"document.remove","node":"bounce/program/6"})").back().contains("\"exitCode\":0"));
        expect(read_text(directory / "bounce.animation.xdef.json") == before) << "in, to the end, and out: as it was";
    };

    "several edits as one change (`document.edit`): each on the text the ones before left, written once, undone whole; one refused, none written"_test = [] {
        const auto directory = fresh("bounce");
        const auto before = read_text(directory / "bounce.animation.xdef.json");
        studio::Documents documents(directory);
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        // A step inserted, then a fill set and the new step moved by the address the insert made.
        const auto done = asked(session, R"({"op":"document.edit","edits":[
            {"op":"document.insert","node":"bounce/program","index":0,"value":{"do":"wait","duration":0.25}},
            {"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#ff6600"},
            {"op":"document.move","node":"bounce/program/0","into":"bounce/program","index":2}]})");
        expect(fatal(done.back().contains("\"exitCode\":0"))) << done.front();
        const std::string after = read_text(directory / "bounce.animation.xdef.json");
        expect(after.contains("#ff6600") && after.contains("0.25") && after != before) << after;
        const auto tree = asked(session, R"({"op":"tree","subject":"document","at":"bounce/program"})");
        expect(tree.front().contains(R"("address":"bounce/program/1","kind":"step","label":"wait · 0.25 s")")) << tree.front();
        // One change in the book, three places; the person's undo takes all three back to the byte.
        const auto changes = asked(session, R"({"op":"changes","subject":"document"})");
        expect(changes.front().contains("bounce/objects/ball") && changes.front().contains("bounce/program")) << changes.front();
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(read_text(directory / "bounce.animation.xdef.json") == before) << "taken back whole";
        // A later edit the document would not read: nothing written, the refusal saying which edit.
        const auto refused = asked(session, R"({"op":"document.edit","edits":[
            {"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#00ff00"},
            {"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"not a colour"}]})");
        expect(refused.front().contains("\"code\":\"invalid-argument\"")) << refused.front();
        expect(read_text(directory / "bounce.animation.xdef.json") == before) << "none of them written";
        const auto unknown = asked(session, R"({"op":"document.edit","edits":[{"op":"document.render"}]})");
        expect(unknown.front().contains("edits/0") && unknown.front().contains("document.set, .insert, .remove or .move")) << unknown.front();
    };

    "diff: the documents' state before an insertion and a fill against now, by address"_test = [] {
        const auto directory = fresh("bounce");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const std::string before = std::format(R"({{"bounce.animation.xdef.json":{}}})", agent::json_text(read_text(directory / "bounce.animation.xdef.json")));
        expect(asked(session, R"({"op":"document.insert","node":"bounce/program","index":0,"value":{"do":"wait","duration":0.25}})").back().contains("\"exitCode\":0"));
        expect(asked(session, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#3366ff"})").back().contains("\"exitCode\":0"));
        const std::string answer = asked(session, std::format(R"({{"op":"diff","subject":"document","from":{}}})", before)).front();
        expect(answer.contains(R"("address":"bounce/objects/ball","change":"changed","property":"fill")") && answer.contains(R"("after":"#3366ff")")) << answer;
        expect(answer.contains(R"("change":"added")") && answer.contains(R"("whole":true)")) << "the step inserted, the steps after it by their places: " << answer;
        const std::string bad = asked(session, R"({"op":"diff","subject":"document","from":{"bounce.animation.xdef.json":"{"}})").front();
        expect(bad.contains("\"code\":\"invalid-argument\"")) << bad;
    };

    "assets: the files the documents name beside them, by name, content and the world nodes naming them"_test = [] {
        const auto directory = fresh("bounce");
        const std::string_view scene = R"({"version": 1, "size": [64, 64], "world": {"camera": {"at": [0, 1, 3], "look": [0, 0, 0], "fov": 45}, "light": [0, -1, 0],
  "nodes": [{"id": "model", "mesh": {"gltf": "model.glb"}}, {"id": "copy", "mesh": {"gltf": "model.glb"}, "at": [1, 0, 0]}, {"id": "box", "mesh": {"box": [1, 1, 1]}}]},
  "objects": [], "program": {"do": "sequence", "items": []}}
)";
        (void)mcpplibs::os::fs::write_atomic(directory / "scene.animation.xdef.json", scene);
        (void)mcpplibs::os::fs::write_atomic(directory / "model.glb", std::string_view("glTF bytes as a file holds them"));
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const std::string listed = asked(session, R"({"op":"assets","subject":"document"})").front();
        const std::string hash = "sha256:" + mlibs::hash::sha256_hex("glTF bytes as a file holds them");
        expect(listed.contains(std::format(R"({{"id":"model.glb","kind":"scene","label":"model.glb","hash":"{}")", hash))) << listed;
        expect(listed.contains(R"("used_by":["scene/world/model","scene/world/copy"])")) << "both nodes, the box not: " << listed;
        expect(asked(session, R"({"op":"assets","subject":"document","at":"bounce"})").front().contains(R"("assets":[])")) << "the bounce names none";
    };

    "the time of a document is its steps' spans; a pixel names its object and the steps moving it"_test = [] {
        studio::Documents documents(fresh("bounce"));
        agent::SubjectSession session({&documents});
        const auto time = asked(session, R"({"op":"time","subject":"document","at":"bounce"})");
        expect(time.front().contains(R"("markers":[{"name":"landed")") && time.front().contains(R"("address":"bounce/program/0")")) << time.front();
        const auto drawn = asked(session, R"({"op":"at","subject":"document","of":"bounce","x":120,"y":70,"time":0.1})");
        expect(drawn.front().contains(R"("address":"bounce/objects/ball")") && drawn.front().contains(R"("bounce/program/0")")) << drawn.front();
    };

    "without a directory the command's subject is not designed, and still edits a file it is given"_test = [] {
        studio::Documents documents;
        expect(documents.design() == nullptr);
        agent::SubjectSession session({&documents});
        expect(!asked(session, R"({"op":"subjects"})").front().contains("\"design\""));
        const auto directory = fresh("bounce");
        const auto file = (directory / "bounce.animation.xdef.json").generic_string();
        const auto set = asked(session, std::format(R"({{"op":"document.set","file":{},"pointer":"/background","value":"#000000"}})", agent::json_text(file)));
        expect(set.back().contains("\"exitCode\":0") && read_text(file).contains(R"("background": "#000000")")) << set.front();
    };
}};
