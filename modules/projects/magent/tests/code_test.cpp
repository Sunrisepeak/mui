// A project's code as a subject (meng.agent.documents.code, D-425, D-449): a passage of a module replaced is evaluated
// before anything is written, told as the nodes of the domains that read the exports it changed, and taken back to the
// byte; what does not read, and what another holds or changed since, refused with the files as they were.
import std;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.documents.code;
import mlibs.json;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
namespace control = meng::agent::control;

namespace {

std::string read(const std::filesystem::path& path) {
    std::ifstream in(mcpplibs::os::fs::extended(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(mcpplibs::os::fs::extended(path.parent_path()));
    std::ofstream(mcpplibs::os::fs::extended(path), std::ios::binary) << text;
}

constexpr std::string_view manifest = "[package]\nname = \"p\"\nversion = \"0.1.0\"\n\n[package.metadata.openmui.entries]\nthings = \"src/things.ts\"\n";
constexpr std::string_view things = R"(import { sizes } from "./sizes.ts";

// Two boxes and a note.
export default { kind: "thing", value: { boxes: [{ name: "a", width: sizes.a }, { name: "b", width: 4 }] } };

export const note = { kind: "note", value: { text: "as it is" } };
)";
constexpr std::string_view sizes = "export const sizes = { a: 2 };\n";

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "agent-code" / name;
    std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
    write(directory / "mcpp.toml", manifest);
    write(directory / "src" / "things.ts", things);
    write(directory / "src" / "sizes.ts", sizes);
    return std::filesystem::canonical(directory);  // (macOS' temporary directory is reached by a link)
}

// The `thing` domain: a box of the value is a node `<export>/boxes/<i>`, its member a property.
code::Reader thing() {
    return {.kind = "thing",
            .subject = "thing",
            .node =
                [](const mlibs::ts::Export& one, std::string_view pointer) -> agent::Design::Place {
                    const std::size_t cut = pointer.find('/', std::string_view("/boxes/").size());
                    if (!pointer.starts_with("/boxes/")) return {.address = one.address, .property = std::string(pointer), .reach = {}};
                    return {.address = one.address + std::string(pointer.substr(0, cut)), .property = cut == std::string_view::npos ? std::string() : std::string(pointer.substr(cut + 1)), .reach = {}};
                },
            .refused = [](const mlibs::ts::Export& one) -> std::optional<std::string> {
                return one.data.json.contains(R"("width":0)") ? std::optional<std::string>("a box without a width") : std::nullopt;
            }};
}

std::shared_ptr<code::Project> project_of(const std::filesystem::path& directory) {
    auto project = std::make_shared<code::Project>(directory, std::vector<mlibs::ts::NamedModule>{});
    project->reads(thing());
    return project;
}

struct Said {
    bool done = false;
    std::string data, code, text;
};
Said ask(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && out.data.empty()) out.data = root["data"].dump();
        if (root["kind"].text() == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

std::string writing(std::string_view file, std::string_view was, std::string_view now) {
    return std::format(R"({{"op":"code.write","subject":"code","file":{},"was":{},"now":{}}})", agent::json_text(file), agent::json_text(was), agent::json_text(now));
}

openas::Actor agent_named(std::string name) { return {openas::Kind::agent, std::move(name), {}}; }

}  // namespace

static UTest cases{"meng.agent.documents.code", [] {
    "a project given by a relative path, as from inside it, is the one its full path names: its modules by their paths from its root"_test = [] {
        const auto directory = fresh("relative");
        // Asked from the temporary directory: Windows has no relative path from one drive to another. By its own name: Windows
        // may give a short one (`RUNNER~1`), and names are compared as they are written.
        const struct From {
            std::filesystem::path before = std::filesystem::current_path();
            From() { std::filesystem::current_path(std::filesystem::canonical(std::filesystem::temp_directory_path())); }
            ~From() { std::filesystem::current_path(before); }
        } from;
        const auto relative = directory.lexically_relative(std::filesystem::canonical(std::filesystem::current_path()));
        expect(fatal(relative.is_relative() && !relative.empty())) << directory.string();
        const auto project = project_of(relative / ".");
        expect(eq(project->directory(), directory.lexically_normal()));
        const auto modules = project->modules();
        expect(modules.size() == 2u && modules.contains("src/things.ts") && modules.contains("src/sizes.ts")) << modules.size();
        code::Projects open;
        const auto one = open.of(directory, {}), same = open.of(relative, {});
        expect(one == same) << "one project a directory, however it is written";
    };

    "the tree is the modules and their exports; a module is read, whole or some lines of it"_test = [] {
        code::Code subject(project_of(fresh("tree")));
        agent::SubjectSession session({&subject});
        const Said tree = ask(session, R"({"op":"tree","subject":"code","depth":2})");
        expect(tree.data.contains(R"("address":"src/things.ts")") && tree.data.contains(R"("address":"src/things.ts#default")") && tree.data.contains(R"("address":"src/things.ts#note")"))
            << tree.data;
        const Said lines = ask(session, R"({"op":"code.read","subject":"code","file":"src/things.ts","from":3,"lines":1})");
        expect(lines.done && lines.data.contains("// Two boxes and a note.") && !lines.data.contains("export default")) << lines.data;
        const Said absent = ask(session, R"({"op":"code.read","subject":"code","file":"../things.ts"})");
        expect(!absent.done && absent.code == "not-found") << absent.text;
    };

    "a passage replaced: the export whose data changed, the node in it, recorded under its subject by who wrote it, and taken back to the byte"_test = [] {
        const auto directory = fresh("write");
        code::Code subject(project_of(directory));
        auto changes = std::make_shared<agent::Changes>();
        agent::SubjectSession session({&subject}, {.actor = agent_named("ada"), .changes = changes});
        const Said said = ask(session, writing("src/sizes.ts", "a: 2", "a: 5"));
        expect(fatal(said.done)) << said.text;
        expect(said.data.contains(R"("address":"src/things.ts")") && said.data.contains(R"("/boxes/0/width")")) << said.data;
        expect(said.data.contains("thing src/things.ts/boxes/0 /boxes/0/width")) << said.data;
        expect(read(directory / "src" / "sizes.ts") == "export const sizes = { a: 5 };\n");
        const auto told = changes->read({.since = 0, .subject = "thing", .at = {}, .limit = 16});
        expect(fatal(eq(told.size(), std::size_t{1}))) << "the node changed, under its own subject";
        expect(told.front().address == "src/things.ts/boxes/0" && told.front().property == "width" && openas::short_form(told.front().actor) == "agent:ada");
        const auto own = changes->read({.since = 0, .subject = "code", .at = {}, .limit = 16});
        expect(fatal(eq(own.size(), std::size_t{1})));
        expect(own.front().address == "src/sizes.ts" && own.front().batch == told.front().batch) << "one change";
        const Said back = ask(session, R"({"op":"undo"})");
        expect(back.done) << back.text;
        expect(read(directory / "src" / "sizes.ts") == sizes);
    };

    "what does not read is refused with its place, and nothing is written"_test = [] {
        const auto directory = fresh("refused");
        code::Code subject(project_of(directory));
        agent::SubjectSession session({&subject});
        const Said broken = ask(session, writing("src/sizes.ts", "a: 2 }", "a: 2"));
        expect(!broken.done && broken.text.contains("sizes.ts")) << broken.text;
        const Said unfit = ask(session, writing("src/sizes.ts", "a: 2", "a: () => 2"));
        expect(!unfit.done && unfit.text.contains("src/things.ts")) << "not data any more: " << unfit.text;
        const Said refused = ask(session, writing("src/sizes.ts", "a: 2", "a: 0"));
        expect(!refused.done && refused.text.contains("a box without a width")) << refused.text;
        const Said twice = ask(session, writing("src/things.ts", "name: ", "id: "));
        expect(!twice.done && twice.text.contains("2 times")) << twice.text;
        const Said absent = ask(session, writing("src/things.ts", "nothing like this", "x"));
        expect(!absent.done && absent.code == "stale" && absent.text.contains("0 times")) << absent.text;
        expect(read(directory / "src" / "sizes.ts") == sizes && read(directory / "src" / "things.ts") == things);
    };

    "several passages are one change; a new file is written and taken back away; a file still imported is not emptied"_test = [] {
        const auto directory = fresh("edit");
        code::Code subject(project_of(directory));
        auto changes = std::make_shared<agent::Changes>();
        agent::SubjectSession session({&subject}, {.changes = changes});
        const Said emptied = ask(session, writing("src/sizes.ts", sizes, ""));
        expect(!emptied.done && emptied.text.contains("src/sizes.ts")) << emptied.text;
        const Said made = ask(session, std::format(R"({{"op":"code.edit","subject":"code","edits":[{{"file":"src/more/wide.ts","was":"","now":"export const wide = 9;\n"}},)"
                                                   R"({{"file":"src/things.ts","was":"import {{ sizes }} from \"./sizes.ts\";","now":"import {{ sizes }} from \"./sizes.ts\";\nimport {{ wide }} from \"./more/wide.ts\";"}},)"
                                                   R"({{"file":"src/things.ts","was":"width: 4","now":"width: wide"}}]}})"));
        expect(fatal(made.done)) << made.text;
        expect(made.data.contains(R"("/boxes/1/width")")) << made.data;
        expect(read(directory / "src" / "more" / "wide.ts") == "export const wide = 9;\n");
        const Said back = ask(session, R"({"op":"undo"})");
        expect(back.done) << back.text;
        expect(!std::filesystem::exists(mcpplibs::os::fs::extended(directory / "src" / "more" / "wide.ts")));
        expect(read(directory / "src" / "things.ts") == things);
    };

    "what another changed since is not taken back over"_test = [] {
        const auto directory = fresh("since");
        code::Code subject(project_of(directory));
        auto changes = std::make_shared<agent::Changes>();
        agent::SubjectSession ada({&subject}, {.actor = agent_named("ada"), .changes = changes});
        const Said first = ask(ada, writing("src/things.ts", "width: 4", "width: 6"));
        expect(fatal(first.done)) << first.text;
        const std::string after = read(directory / "src" / "things.ts");
        write(directory / "src" / "things.ts", std::string(after).replace(after.find("width: 6"), 8, "width: 7"));
        const Said back = ask(ada, R"({"op":"undo"})");
        expect(!back.done) << back.text;
        expect(read(directory / "src" / "things.ts").contains("width: 7"));
    };

    "without `was` the whole module is written, and taken back to the byte"_test = [] {
        const auto directory = fresh("whole");
        code::Code subject(project_of(directory));
        agent::SubjectSession session({&subject});
        const Said said = ask(session, std::format(R"({{"op":"code.write","subject":"code","file":"src/sizes.ts","now":{}}})", agent::json_text("export const sizes = { a: 7 };\n")));
        expect(fatal(said.done)) << said.text;
        expect(read(directory / "src" / "sizes.ts") == "export const sizes = { a: 7 };\n");
        const Said back = ask(session, R"({"op":"undo"})");
        expect(back.done) << back.text;
        expect(read(directory / "src" / "sizes.ts") == sizes);
    };

    "a node another holds, in any subject the passage changes, refuses it"_test = [] {
        const auto directory = fresh("claims");
        code::Code subject(project_of(directory));
        auto claims = std::make_shared<agent::Claims>();
        auto access = std::make_shared<control::Access>(control::Policy{});
        agent::SubjectSession bo({&subject}, {.access = access, .actor = agent_named("bo"), .claims = claims, .clock = [] { return 1.0; }});
        agent::SubjectSession ada({&subject}, {.access = access, .actor = agent_named("ada"), .claims = claims, .clock = [] { return 1.0; }});
        expect(fatal(claims->claim({.part = "thing/src/things.ts/boxes/1", .property = {}, .subtree = true, .intent = "widening", .seconds = 60}, "agent:bo", 0).has_value()));
        const Said held = ask(ada, writing("src/things.ts", "width: 4", "width: 6"));
        expect(!held.done && held.code == "refused" && held.text.contains("agent:bo")) << held.text;
        const Said beside = ask(ada, writing("src/sizes.ts", "a: 2", "a: 3"));
        expect(beside.done) << "another node: " << beside.text;
        expect(fatal(claims->claim({.part = "code/src/sizes.ts", .property = {}, .subtree = true, .intent = "sizing", .seconds = 60}, "agent:bo", 0).has_value()));
        const Said module = ask(ada, writing("src/sizes.ts", "a: 3", "a: 4"));
        expect(!module.done && module.text.contains("src/sizes.ts")) << module.text;
        expect(read(directory / "src" / "things.ts") == things);
    };

    "a path that leaves the project is none of its modules; the permissions are their person's"_test = [] {
        const auto directory = fresh("paths");
        write(directory / "omui.config.ts", "export default { agents: \"observe\" };\n");
        code::Code subject(project_of(directory));
        agent::SubjectSession session({&subject});
        for (const std::string_view file : {"D:x.ts", "C:/x.ts", "../x.ts", "src/../x.ts", "src\\x.ts"}) {
            const Said said = ask(session, writing(file, "", "export const x = 1;\n"));
            expect(!said.done && said.text.contains("no module of this project")) << file << ": " << said.text;
        }
        expect(!std::filesystem::exists(mcpplibs::os::fs::extended(directory / "D:x.ts")));
        const Said config = ask(session, writing("omui.config.ts", "observe", "full"));
        expect(!config.done && config.code == "refused" && config.text.contains("its person")) << config.code << " " << config.text;
        expect(read(directory / "omui.config.ts").contains("observe"));
    };

    "a project that does not evaluate is evaluated again only when something it could read changes; a manifest that did not open, when it changes"_test = [] {
        const auto directory = fresh("broken");
        write(directory / "src" / "sizes.ts", "export const sizes = { a: };\n");
        const auto project = project_of(directory);
        expect(fatal(project->now() != nullptr));
        expect(!project->now()->problem.empty());
        const auto tried = project->evaluations();
        (void)project->now();
        (void)project->now();
        expect(eq(project->evaluations(), tried));
        write(directory / "src" / "sizes.ts", sizes);
        expect(project->now()->problem.empty()) << project->now()->problem;
        expect(eq(project->evaluations(), tried + 1));

        const auto late = fresh("manifest");
        write(late / "mcpp.toml", "[package\n");
        const auto shut = project_of(late);
        expect(fatal(shut->now() != nullptr));
        expect(!shut->now()->problem.empty());
        write(late / "mcpp.toml", manifest);
        expect(shut->now() != nullptr && shut->now()->problem.empty() && !shut->now()->contents.exports.empty());
    };
}};
