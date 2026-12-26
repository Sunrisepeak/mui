// meng.agent:work (D-438, D-439): a session's requests recorded as they end, with the hashes of the files they changed —
// the start's kept before its first change, another program's writes with them —, read as the hand-written list is,
// and played again on a copy: the same hashes, or the step and the file that differ.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.documents;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;
namespace documents = meng::agent::documents;
using mlibs::json::Document;
using mlibs::json::Node;

namespace {

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "agent-work" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}
void write(const std::filesystem::path& path, std::string_view text) { std::ofstream(path, std::ios::binary) << text; }
std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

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

documents::Files trees(const std::filesystem::path& directory) {
    return {.name = "tree", .suffix = ".tree.xdef.json", .directory = directory, .locate = locate,
            .refused = [](std::string_view text, std::string_view file) -> std::optional<std::string> {
                const auto document = Document::parse(text, std::string(file));
                return document ? std::nullopt : std::optional(document.error().text());
            }};
}

constexpr std::array<control::Parameter, 6> any{{{"file", "string", "", true}, {"pointer", "string", "", true}, {"node", "string", "", true},
                                                  {"property", "string", "", true}, {"value", "any", "", true}, {"index", "integer", "", true}}};
constexpr control::CatalogEntry op(std::string_view name, openas::Effect effect = openas::Effect::reversible) {
    return {{name, effect, false}, name, any, "json", control::Cost::instant, "", false, false, false};
}
constexpr std::array<control::CatalogEntry, 7> tree_operations{{op("tree.set"), op("tree.insert"), op("tree.remove"), op("tree.move"), op("tree.show"),
                                                                 op("tree.read", openas::Effect::read), op("tree.wipe", openas::Effect::irreversible)}};

class Trees final : public documents::Designed {
public:
    explicit Trees(const std::filesystem::path& directory)
        : documents::Designed({.name = "tree", .interface_name = "example.tree@1", .capabilities = {.observation = true, .control = true}, .operations = tree_operations}, trees(directory)) {}
    [[nodiscard]] agent::Facets facets() const noexcept override { return {.sources = true}; }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "tree.read") return answer.result();
        if (operation == "tree.wipe") return files_.change("tree.remove", request, answer);
        if (operation != "tree.show") return files_.change(operation, request, answer);
        // How the tree is shown to whoever looks: nothing of the work.
        answer.changed("settings/shown", {}, "set", request["value"].dump());
        answer.undo(R"({"op":"tree.show","value":"full"})");
        answer.result();
    }
};

std::string ask(agent::Session& session, std::string_view line) {
    std::string out;
    session.request(line, [&](std::string_view record) { out += record, out += '\n'; });
    return out;
}
openas::Actor named(openas::Kind kind, std::string name) { return {kind, std::move(name), {}}; }

constexpr std::string_view tree = R"json({"items":[{"name":"a","size":1},{"name":"b","size":2}]})json";

// A copy's subject and a session each actor, as a record is played on.
struct Copy {
    std::filesystem::path directory;
    Trees subject;
    std::map<std::string, std::unique_ptr<agent::SubjectSession>> sessions;
    explicit Copy(const std::filesystem::path& from, std::string_view name) : directory(fresh(name)), subject(directory) {
        for (const auto& entry : std::filesystem::directory_iterator(from))
            if (entry.is_regular_file()) std::filesystem::copy_file(entry.path(), directory / entry.path().filename());
    }
    agent::Replayer replayer() {
        return {.put = [this](const agent::FilesPut& files) -> std::expected<void, std::string> {
                    for (const auto& [name, text] : files) {
                        if (text) write(directory / name, *text);
                        else std::filesystem::remove(directory / name);
                    }
                    return {};
                },
                .texts = [this] { return subject.sources()->texts(); },
                .ask = [this](const agent::Requested& step) -> std::expected<void, std::string> {
                    auto& session = sessions[openas::short_form(step.by)];
                    if (!session) session = std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&subject}, agent::SessionOptions{.actor = step.by});
                    const std::string said = ask(*session, step.request);
                    if (said.contains("\"exitCode\":0")) return {};
                    return std::unexpected(said);
                }};
    }
};

}  // namespace

static UTest cases{"meng.agent.work", [] {
    "a session in which nothing was done leaves no record, and one cut short at its header reads as one of no steps"_test = [] {
        const auto directory = fresh("nothing");
        write(directory / "one.tree.xdef.json", tree);
        const auto records = fresh("nothing-records");
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        const auto start = [&](std::string name) {
            return agent::Recorder::start(book, {.directory = records, .texts = [&] { return subject.sources()->texts(); }, .name = std::move(name), .began = "2026-12-23T06:05:00Z"});
        };
        std::filesystem::path file;
        {
            auto recorder = start("idle");
            expect(fatal(recorder.has_value()));
            file = (*recorder)->file();
            // What a process that fell over now would leave.
            const auto cut = agent::read_requests(read(file), "idle");
            expect(fatal(cut.has_value())) << (cut ? "" : cut.error());
            expect(cut->recorded && cut->requests.empty() && cut->began == "2026-12-23T06:05:00Z");
        }
        expect(!std::filesystem::exists(file));
        expect(std::filesystem::is_empty(records / "objects"));

        // One step, and it stays.
        {
            auto recorder = start("busy");
            expect(fatal(recorder.has_value()));
            file = (*recorder)->file();
            agent::SubjectSession ada({&subject}, {.actor = named(openas::Kind::agent, "ada"), .acts = book});
            ask(ada, R"({"op":"tree.set","node":"one/a","property":"size","value":7})");
        }
        expect(std::filesystem::exists(file));
    };

    "what only looks at the record is told and not asked, and what it wrote is put in once something reaches for it"_test = [] {
        const auto directory = fresh("looking");
        write(directory / "one.tree.xdef.json", tree);
        write(directory / "two.tree.xdef.json", tree);
        const auto records = fresh("looking-records");
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        // (Here an insert is what only looks: it writes, as a first cut of a record does.)
        auto recorder = agent::Recorder::start(book, {.directory = records, .texts = [&] { return subject.sources()->texts(); }, .name = "session", .began = "2026-12-23T06:05:00Z",
                                                      .looking = [](const agent::Act& act) { return act.operation == "tree.insert"; }});
        expect(fatal(recorder.has_value()));
        auto changes = std::make_shared<agent::Changes>();
        double now = 0;
        agent::SubjectSession ada({&subject}, {.actor = named(openas::Kind::agent, "ada"), .changes = changes, .clock = [&] { return now; }, .acts = book});
        now = 1, ask(ada, R"({"op":"tree.insert","node":"one/a","value":{"name":"a1"}})");
        now = 2, ask(ada, R"({"op":"tree.set","node":"two/b","property":"size","value":5})");  // reaches for nothing of it
        now = 3, ask(ada, R"({"op":"tree.set","node":"one/b","property":"size","value":9})");  // changes the file it wrote
        now = 4, ask(ada, R"({"op":"tree.insert","node":"two/a","value":{"name":"a2"}})");
        now = 5, ask(ada, R"({"op":"point","subject":"tree","at":"two/a"})");  // names it
        expect((*recorder)->failed().empty()) << (*recorder)->failed();

        const auto record = agent::read_requests(read((*recorder)->file()), "session");
        expect(fatal(record.has_value())) << (record ? "" : record.error());
        std::vector<std::string> ops;
        for (const agent::Requested& step : record->requests) ops.push_back(step.op);
        expect(fatal(ops == std::vector<std::string>{"tree.insert", "tree.set", "", "tree.set", "tree.insert", "", "point"})) << std::format("{}", ops);
        expect(record->requests[0].act && record->requests[0].request.empty() && record->requests[0].files.empty());
        expect(record->requests[2].by_others() && record->requests[2].files.contains("one.tree.xdef.json") && record->requests[5].files.contains("two.tree.xdef.json"));

        Copy copy(fresh("looking-begun"), "looking-replayed");
        write(copy.directory / "one.tree.xdef.json", tree);
        write(copy.directory / "two.tree.xdef.json", tree);
        const auto played = agent::replayed(*record, records / "objects", copy.replayer());
        expect(played.has_value()) << (played ? "" : std::format("step {} `{}`: {}", played.error().step, played.error().file, played.error().why));
        expect(copy.subject.sources()->texts() == subject.sources()->texts());
    };

    "when a window showed a step is a line after its own: the record is only added to, a step reads the first and the last of them, and plays as before"_test = [] {
        const auto directory = fresh("shown");
        write(directory / "one.tree.xdef.json", tree);
        const auto records = fresh("shown-records");
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        auto recorder = agent::Recorder::start(book, {.directory = records, .texts = [&] { return subject.sources()->texts(); }, .name = "session", .began = "2026-12-23T06:05:00Z"});
        expect(fatal(recorder.has_value()));
        auto changes = std::make_shared<agent::Changes>();
        double now = 0;
        const auto ada = std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&subject},
            agent::SessionOptions{.actor = named(openas::Kind::agent, "ada"), .changes = changes, .clock = [&] { return now; }, .acts = book});
        now = 1, ask(*ada, R"({"op":"tree.set","node":"one/a","property":"size","value":7})");
        now = 2, ask(*ada, R"({"op":"tree.set","node":"one/b","property":"size","value":8})");
        const std::string before = read((*recorder)->file());
        const auto unshown = agent::read_requests(before, "session");
        expect(fatal(unshown && unshown->requests.size() == 2u && unshown->requests[0].fact > 0u && !unshown->requests[0].shown));
        const std::uint64_t first = unshown->requests[0].fact;

        (*recorder)->shown(first, 2.5, 2.75, "one/a");
        (*recorder)->shown(first, 2.25, 2.5);
        (*recorder)->shown(first + 1000, 3, 4);  // no step of the record: nothing to say it of
        (*recorder)->shown(first, 3, 2);         // ended before it began
        const std::string after = read((*recorder)->file());
        expect(after.starts_with(before) && std::ranges::count(after, '\n') == std::ranges::count(before, '\n') + 2) << after;
        const auto record = agent::read_requests(after, "session");
        expect(fatal(record.has_value())) << (record ? "" : record.error());
        expect(fatal(eq(record->requests.size(), 2u)));
        const auto& shown = record->requests[0].shown;
        expect(shown && shown->began == 2.25 && shown->ended == 2.75) << after;
        expect(!record->requests[1].shown);
        Copy copy(directory, "shown-replayed");
        const auto played = agent::replayed(*record, records / "objects", copy.replayer());
        expect(played.has_value() && copy.subject.sources()->texts() == subject.sources()->texts());

        const auto unknown = agent::read_requests(before + "{\"at\":3,\"shown\":{\"fact\":999999,\"began\":2,\"ended\":3}}\n", "session");
        expect(!unknown && unknown.error().contains("999999")) << (unknown ? "" : unknown.error());
        const auto backwards = agent::read_requests(before + std::format("{{\"at\":3,\"shown\":{{\"fact\":{},\"began\":3,\"ended\":2}}}}\n", first), "session");
        expect(!backwards && backwards.error().contains("line 4")) << (backwards ? "" : backwards.error());
    };

    "a session is recorded as it goes and plays again to the same files"_test = [] {
        const auto directory = fresh("project");
        write(directory / "one.tree.xdef.json", tree);
        write(directory / "two.tree.xdef.json", tree);
        const auto records = fresh("records");
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        auto recorder = agent::Recorder::start(book, {.directory = records, .texts = [&] { return subject.sources()->texts(); }, .name = "session", .began = "2026-12-23T06:05:00Z"});
        expect(fatal(recorder.has_value()));
        auto changes = std::make_shared<agent::Changes>();
        double now = 0;
        const auto session = [&](openas::Actor actor) {
            return std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&subject},
                agent::SessionOptions{.actor = std::move(actor), .changes = changes, .clock = [&] { return now; }, .acts = book});
        };
        const auto ada = session(named(openas::Kind::agent, "ada"));
        const auto ana = session(named(openas::Kind::person, "ana"));
        now = 1, ask(*ada, R"({"op":"point","subject":"tree","at":"one/a"})");
        now = 2, ask(*ana, R"({"op":"point","subject":"tree","at":"one/b"})");  // a person's own pointer: theirs
        now = 3, ask(*ada, R"({"op":"tree.set","node":"one/a","property":"size","value":7})");
        now = 4, ask(*ada, R"({"op":"tree.set","node":"one/nowhere","property":"size","value":7})");  // refused: nothing changed
        write(directory / "one.tree.xdef.json", R"({"items":[{"name":"a","size":7},{"name":"b","size":3}]})");  // another program
        now = 5, ask(*ana, R"({"op":"tree.set","node":"one/b","property":"size","value":9})");
        now = 6, ask(*ada, R"({"op":"begin"})");
        ask(*ada, R"({"op":"tree.insert","node":"one/a","value":{"name":"a1"}})");
        ask(*ada, R"({"op":"tree.set","node":"one/b","property":"size","value":10})");
        now = 7, ask(*ada, R"({"op":"commit"})");
        now = 8, ask(*ada, R"({"op":"undo"})");
        expect((*recorder)->failed().empty()) << (*recorder)->failed();

        const auto record = agent::read_requests(read((*recorder)->file()), "session");
        expect(fatal(record.has_value())) << (record ? "" : record.error());
        expect(record->began == "2026-12-23T06:05:00Z" && record->files.size() == 2u);
        std::vector<std::string> ops;
        for (const agent::Requested& step : record->requests) ops.push_back(step.op);
        expect(ops == std::vector<std::string>{"point", "tree.set", "tree.set", "", "tree.set", "begin", "tree.insert", "tree.set", "commit", "undo"}) << std::format("{}", ops);
        expect(record->requests[2].act && record->requests[2].act->kind == agent::ActKind::refuse && record->requests[2].request.empty() && record->requests[3].by_others());
        expect(record->requests[1].files.contains("one.tree.xdef.json") && record->requests[1].fact > 0u && record->requests[1].by.kind == openas::Kind::agent);
        // A request that set one value says what it was before, the other program's writing included.
        expect(record->requests[1].was == "1" && record->requests[4].was == "3" && record->requests[0].was.empty()) << record->requests[1].was << " " << record->requests[4].was;
        expect(record->requests[0].kind == agent::ActKind::point && record->requests[1].kind == agent::ActKind::set && record->requests[6].kind == agent::ActKind::insert);
        // Only what changed takes room: `one` as it began, and what the other program wrote.
        expect(eq(std::ranges::distance(std::filesystem::directory_iterator(records / "objects"), std::filesystem::directory_iterator{}), std::ptrdiff_t{2}));

        Copy copy(directory, "replayed");
        const auto played = agent::replayed(*record, records / "objects", copy.replayer());
        expect(played.has_value()) << (played ? "" : std::format("step {} `{}`: {}", played.error().step, played.error().file, played.error().why));
        expect(copy.subject.sources()->texts() == subject.sources()->texts());

        // A request that no longer does what it did is named, with its file.
        agent::Requests other = *record;
        other.requests[1].request = R"({"op":"tree.set","node":"one/a","property":"size","value":8})";
        Copy another(directory, "differs");
        const auto at = agent::replayed(other, records / "objects", another.replayer());
        expect(fatal(!at.has_value()));
        expect(at.error().step == 1u && at.error().file == "one.tree.xdef.json") << at.error().why;
    };

    "what changed nothing is on record as the act it was — a look, a question, its answer, a refusal —, and is not asked again"_test = [] {
        const auto directory = fresh("acts");
        write(directory / "one.tree.xdef.json", tree);
        const auto records = fresh("acts-records");
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        auto recorder = agent::Recorder::start(book, {.directory = records, .texts = [&] { return subject.sources()->texts(); }, .name = "session", .began = "x"});
        expect(fatal(recorder.has_value()));
        const auto access = std::make_shared<control::Access>(control::Policy{});
        const auto approvals = std::make_shared<agent::Approvals>();
        const auto changes = std::make_shared<agent::Changes>();
        double now = 0;
        const auto session = [&](openas::Actor actor) {
            return std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&subject},
                agent::SessionOptions{.access = access, .actor = std::move(actor), .changes = changes, .clock = [&] { return now; }, .acts = book, .approvals = approvals});
        };
        const auto ada = session(named(openas::Kind::agent, "ada"));
        const auto ana = session(named(openas::Kind::person, "ana"));
        now = 1, ask(*ada, R"({"op":"tree.read","node":"one/a"})");
        now = 2, ask(*ana, R"({"op":"tree.read","node":"one/a"})");  // a person's: their window's, no act
        now = 3, ask(*ada, R"({"op":"tree.wipe","node":"one/a","intent":"take the old one out"})");
        now = 4, ask(*ana, R"({"op":"approve","approval":1,"answer":"no"})");
        now = 5, ask(*ada, R"({"op":"tree.wipe","node":"one/b"})");
        now = 6, ask(*ana, R"({"op":"approve","approval":2,"answer":"yes"})");
        now = 7;
        const std::string wiped = ask(*ada, R"({"op":"tree.wipe","node":"one/b","approval":2})");
        expect(wiped.contains("\"exitCode\":0")) << wiped;

        const std::string kept = read((*recorder)->file());
        const auto record = agent::read_requests(kept, "session");
        expect(fatal(record.has_value())) << (record ? "" : record.error()) << kept;
        std::vector<std::string> steps;
        for (const agent::Requested& step : record->requests)
            steps.push_back(std::format("{:.0f} {} {} {} {}", step.at, openas::short_form(step.by), step.op, step.act ? agent::act_kind_name(step.act->kind) : "asked",
                                        step.act && !step.act->targets.empty() ? step.act->targets.front().at : ""));
        expect(steps == std::vector<std::string>{"1 agent:ada tree.read look one/a", "3 agent:ada tree.wipe ask one/a", "4 person:ana approve refuse one/a", "5 agent:ada tree.wipe ask one/b",
                                                 "6 person:ana approve say one/b", "7 agent:ada tree.wipe asked "}) << kept;
        expect(record->requests[1].act->intent == "take the old one out" && record->requests[1].act->code == openas::error_code::needs_answer);
        expect(record->requests[2].act->text == "no" && record->requests[4].act->text == "yes" && record->requests[4].act->actor == "person:ana");
        Copy copy(directory, "acts-replayed");
        const auto played = agent::replayed(*record, records / "objects", copy.replayer());
        expect(played.has_value()) << (played ? "" : std::format("step {} `{}`: {}", played.error().step, played.error().file, played.error().why));
        expect(copy.subject.sources()->texts() == subject.sources()->texts());
        expect(!agent::read_requests(R"({"$format":"requests@1","requests":[{"at":0,"as":"agent:ada","act":{"kind":"dance"}}]})", "list").has_value());
    };

    "a person's view is no work: the same work, shown or not, gives the same record"_test = [] {
        const auto worked = [](std::string_view shown) {
            const auto directory = fresh(std::format("shown-{}", shown));
            write(directory / "one.tree.xdef.json", tree);
            Trees subject(directory);
            auto book = std::make_shared<agent::Acts>();
            auto recorder = agent::Recorder::start(book, {.directory = fresh(std::format("shown-{}-records", shown)), .texts = [&] { return subject.sources()->texts(); },
                                                          .name = "session", .began = "x", .view = [](const agent::Act& act) { return act.operation == "tree.show"; }});
            expect(fatal(recorder.has_value()));
            double now = 0;
            agent::SubjectSession ada({&subject}, {.actor = named(openas::Kind::agent, "ada"), .clock = [&] { return now; }, .acts = book});
            now = 1, ask(ada, R"({"op":"tree.set","node":"one/a","property":"size","value":3})");
            now = 2;
            const std::string set = ask(ada, std::format(R"({{"op":"tree.show","value":"{}"}})", shown));
            expect(set.contains("\"exitCode\":0")) << set;
            now = 3;
            const std::string back = ask(ada, R"({"op":"undo"})");  // of how it is shown
            expect(back.contains("\"exitCode\":0")) << back;
            now = 4, ask(ada, R"({"op":"tree.set","node":"one/b","property":"size","value":4})");
            return read((*recorder)->file());
        };
        const std::string full = worked("full"), off = worked("off");
        expect(full == off) << full << off;
        const auto record = agent::read_requests(full, "session");
        expect(fatal(record.has_value()));
        expect(record->requests.size() == 2u && record->requests[0].op == "tree.set" && record->requests[1].op == "tree.set") << full;
    };

    "a step taken alone: the start put back, what others wrote, the file that differs"_test = [] {
        const auto directory = fresh("steps");
        write(directory / "one.tree.xdef.json", tree);
        const auto records = fresh("steps-records");
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        // (Watched: the host says when another program wrote.)
        auto recorder = agent::Recorder::start(book, {.directory = records, .texts = [&] { return subject.sources()->texts(); }, .name = "session", .began = "x", .watched = true});
        expect(fatal(recorder.has_value()));
        agent::SubjectSession ada({&subject}, {.actor = named(openas::Kind::agent, "ada"), .acts = book});
        ask(ada, R"({"op":"tree.set","node":"one/a","property":"size","value":3})");
        write(directory / "one.tree.xdef.json", R"({"items":[]})");
        (*recorder)->look(1e12);
        const auto record = agent::read_requests(read((*recorder)->file()), "session");
        expect(fatal(record.has_value() && record->requests.size() == 2u));
        const auto now = subject.sources()->texts();
        const auto back = agent::as_begun(*record, records / "objects", now);
        expect(fatal(back.has_value() && back->size() == 1u));
        expect(back->at("one.tree.xdef.json") == std::string(tree));
        const auto written = agent::written_by_others(record->requests[1], records / "objects");
        expect(written.has_value() && written->at("one.tree.xdef.json") == std::string(R"({"items":[]})"));
        expect(!agent::differs(*record, 1, now).has_value());
        const auto other = agent::differs(*record, 0, now);
        expect(other.has_value() && other->file == "one.tree.xdef.json" && other->step == 0u);
    };

    "a record's hashes and paths are checked as it is read, and what is kept against its hash"_test = [] {
        const std::string hash = "sha256:" + std::string(64, 'a');
        const auto head = [](std::string_view files) { return std::format("{{\"$format\":\"requests@1\",\"work\":{{\"began\":\"x\",\"files\":{}}}}}\n", files); };
        const auto step = [](std::string_view files) { return std::format("{{\"at\":1,\"files\":{}}}\n", files); };
        const auto of = [](std::string_view path, std::string_view value) { return std::format("{{\"{}\":\"{}\"}}", path, value); };
        expect(agent::read_requests(head(of("src/a.ts", hash)) + step(of("src/a.ts", "")), "record").has_value()) << "as a recorder writes it";
        for (const std::string& wrong : {std::string("sha256:../../../../etc/passwd"), std::string("../x"), std::string(64, 'a'), "sha256:" + std::string(63, 'a'),
                                         "sha256:" + std::string(64, 'A'), "md5:" + std::string(64, 'a')}) {
            const auto begun = agent::read_requests(head(of("src/a.ts", wrong)), "record");
            expect(!begun.has_value() && begun.error().contains("line 1")) << wrong << (begun ? "" : begun.error());
            const auto later = agent::read_requests(head("{}") + step(of("src/a.ts", wrong)), "record");
            expect(!later.has_value() && later.error().contains("line 2")) << wrong << (later ? "" : later.error());
        }
        for (const std::string_view path : {"../a.ts", "src/../../a.ts", "/etc/passwd", "C:/a.ts", "c:a.ts", "src\\\\..\\\\a.ts", "src/.. /a.ts", "", "a\\u0000b"}) {
            const auto read_one = agent::read_requests(head("{}") + step(of(path, hash)), "record");
            expect(!read_one.has_value() && read_one.error().contains("line 2")) << path << (read_one ? "" : read_one.error());
        }

        // An object that is not the text its name says is not put into a copy.
        const auto objects = fresh("objects");
        write(objects / std::string(64, 'a'), "not that text");
        const auto record = agent::read_requests(head("{}") + step(of("src/a.ts", hash)), "record");
        expect(fatal(record.has_value()));
        const auto written = agent::written_by_others(record->requests[0], objects);
        expect(!written.has_value() && written.error().contains("src/a.ts")) << (written ? "" : written.error());
    };

    "a list written by hand is read by the same reader"_test = [] {
        const auto list = agent::read_requests(
            R"({"$format":"requests@1","requests":[{"at":0,"as":"person:ana","request":{"op":"point","subject":"d","at":"x"}},{"at":2,"as":"agent:ada","request":{"op":"d.set"}}]})", "list");
        expect(fatal(list.has_value())) << (list ? "" : list.error());
        expect(list->requests.size() == 2u && list->requests[1].op == "d.set" && list->requests[0].by.kind == openas::Kind::person && list->began.empty());
        const auto late = agent::read_requests(
            R"({"$format":"requests@1","requests":[{"at":2,"as":"agent:ada","request":{"op":"a"}},{"at":1,"as":"agent:ada","request":{"op":"b"}}]})", "list");
        expect(!late.has_value() && late.error().contains("/requests/1")) << (late ? "" : late.error());
        expect(!agent::read_requests(R"({"$format":"requests@1","requests":[{"at":0,"as":"ada","request":{"op":"a"}}]})", "list").has_value());
        // A record cut off as it was written keeps what is whole.
        const auto cut = agent::read_requests("{\"$format\":\"requests@1\",\"work\":{\"began\":\"x\",\"files\":{}}}\n{\"at\":1,\"as\":\"agent:ada\",\"request\":{\"op\":\"a\"}}\n{\"at\":2,\"as", "record");
        expect(cut.has_value() && cut->requests.size() == 1u);
    };
}};
