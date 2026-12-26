// The tool kernel's entries (RC3.8): the same operation asked over the protocol, from a command line and by an MCP
// client is one request to one session — decided, run, recorded and answered alike.
import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;

namespace {

class Counter final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "counter"; }
    std::string_view interface_name() const noexcept override { return "example.counter@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> add_parameters{{{"by", "integer", "how much (1 when none is given)", true}, {"dry_run", "bool", "only say what it would be", true}}};
        static constexpr std::array<control::CatalogEntry, 3> all{{
            {{"counter.read", openas::Effect::read, false}, "The count", {}, "json", control::Cost::instant, "", false, false, false},
            {{"counter.add", openas::Effect::reversible, false}, "Adds to the count", add_parameters, "json", control::Cost::instant, "counter.add with the opposite", false, false, false},
            // Holds the terminal while it runs: a person's command line's.
            {{"counter.watch", openas::Effect::read, false}, "Shows the count as it changes, until stopped", {}, "json", control::Cost::heavy, "", false, false, false, {}, "", {}, true},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A count.", {}}; }
    std::string_view listing() const noexcept override {
        return R"({"kind":"omui.ops","tools":[{"name":"counter.add","inputSchema":{"type":"object","properties":{"by":{"type":"integer"}}}}]})";
    }
    std::uint64_t state_hash() const override { return static_cast<std::uint64_t>(count) + 1; }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "counter.add") {
            if (!request["by"].is_integer() && request["by"]) return answer.fail(openas::error_code::invalid_argument, "`by` is a whole number");
            if (request["dry_run"].boolean().value_or(false)) return answer.data(std::format("{{\"count\":{}}}", count + request["by"].integer().value_or(1)));
            count += request["by"].integer().value_or(1);
            actor = request["actor"].text().value_or("");
        }
        answer.data(std::format("{{\"count\":{}}}", count));
    }
    std::int64_t count = 0;
    std::string  actor;  // who the last addition said asked
};

std::vector<std::string_view> words(std::initializer_list<std::string_view> all) { return all; }

std::string request(std::initializer_list<std::string_view> arguments) {
    const auto made = agent::request_from(words(arguments));
    return made ? *made : "error: " + made.error();
}

mlibs::json::Document parsed(std::string_view text) {
    auto document = mlibs::json::Document::parse(text, "reply");
    expect(fatal(document.has_value())) << text;
    return std::move(*document);
}

}  // namespace

static UTest cases{"agent.host", [] {
    "a command line's arguments are the request: values as JSON when they read so, else text"_test = [] {
        expect(eq(request({"counter.add", "--by", "2"}), std::string(R"({"op":"counter.add","by":2})")));
        expect(eq(request({"counter.add", "--by=2", "--note", "two more", "--quiet"}), std::string(R"({"op":"counter.add","by":2,"note":"two more","quiet":true})")));
        expect(eq(request({"world.act", "--at", "[3,4]"}), std::string(R"({"op":"world.act","at":[3,4]})")));
        expect(eq(request({"document.sample", "--at", "0", "--file", "a.json", "--at", "1.5"}), std::string(R"({"op":"document.sample","at":[0,1.5],"file":"a.json"})")));
        expect(eq(request({"describe", "counter"}), std::string(R"({"op":"describe","subject":"counter"})")));
        // The request's own word before what is described reads the same (what a cold agent types after an answer).
        expect(eq(request({"describe", "operation", "counter.add"}), std::string(R"({"op":"describe","operation":"counter.add"})")));
        expect(eq(request({"describe", "subject", "counter"}), std::string(R"({"op":"describe","subject":"counter"})")));
        expect(eq(request({"describe", "operation"}), std::string(R"({"op":"describe","subject":"operation"})")));
        expect(eq(request({"describe", "operation=counter.add"}), std::string(R"({"op":"describe","operation":"counter.add"})")));
        expect(eq(request({"describe", "counter.add"}), std::string(R"({"op":"describe","operation":"counter.add"})")));
        expect(eq(request({"find", "add", "to", "it"}), std::string(R"({"op":"find","q":"add to it"})")));
        expect(eq(request({"--request", R"({"op":"subjects"})"}), std::string(R"({"op":"subjects"})")));
        expect(eq(request({"omui.test", "--", "counter", "--fast"}), std::string(R"({"op":"omui.test","rest":["counter","--fast"]})")));
        expect(eq(request({"omui.run", "--release", "--", "--png"}), std::string(R"({"op":"omui.run","release":true,"rest":["--png"]})")));
        expect(request({}).starts_with("error: ") && request({"--by", "2"}).starts_with("error: ") && request({"counter.add", "by"}).starts_with("error: "));
    };

    "one operation through three entries: the same request, the same answer, each on the record"_test = [] {
        // docs: readme
        Counter counter;
        agent::SubjectSession session({&counter});
        // The protocol itself.
        const agent::Answered over_protocol = agent::answer_to(session, R"({"op":"counter.add","by":2})");
        expect(over_protocol.finished && eq(over_protocol.exit_code, 0) && over_protocol.records.front().contains(R"("count":2)"));
        // A command line.
        std::ostringstream out, errors;
        const std::array arguments{std::string_view("counter.add"), std::string_view("--by"), std::string_view("2")};
        expect(eq(agent::command_line(session, arguments, out, errors), 0)) << errors.str();
        expect(out.str().contains(R"("count":4)") && out.str().contains(R"("kind":"result")")) << out.str();
        // docs: end
        // An MCP client: the tool its listing names, called with the same arguments.
        const std::string listed = agent::mcp_reply(session, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
        const auto tools = parsed(listed);
        std::vector<std::string> names;
        for (const auto& tool : tools.root()["result"]["tools"].items()) names.push_back(tool["name"].text().value_or(""));
        expect(std::ranges::contains(names, "counter_add") && std::ranges::contains(names, "counter_read") && std::ranges::contains(names, "subjects") &&
               std::ranges::contains(names, "find"))
            << listed;
        expect(listed.contains(R"("by":{"type":"integer"})")) << "the catalog's own schema";
        expect(listed.contains(R"("name":"counter_read","title":"counter.read")") && listed.contains(R"("readOnlyHint":true)"));
        const auto called = parsed(agent::mcp_reply(session, R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"counter_add","arguments":{"by":2}}})"));
        expect(called.root()["result"]["isError"].boolean() == false && called.root()["result"]["structuredContent"]["count"].integer() == 6) << called.root().dump();
        expect(eq(counter.count, std::int64_t{6}));
        // Each was a request on the record, alike.
        const agent::Answered log = agent::answer_to(session, R"({"op":"log"})");
        const auto facts = parsed(log.records.front());
        std::size_t adds = 0;
        for (const auto& fact : facts.root()["data"]["facts"].items()) adds += fact.dump().contains("counter.add");
        expect(eq(adds, std::size_t{3})) << log.records.front();
    };

    "a failure is a failure through each: the exit code, and MCP's isError with the error's way out"_test = [] {
        Counter counter;
        agent::SubjectSession session({&counter});
        std::ostringstream out, errors;
        const std::array arguments{std::string_view("counter.add"), std::string_view("--by"), std::string_view("lots")};
        expect(agent::command_line(session, arguments, out, errors) != 0 && out.str().contains(R"("kind":"error")")) << out.str();
        const auto called = parsed(agent::mcp_reply(session, R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"counter_add","arguments":{"by":"lots"}}})"));
        expect(called.root()["result"]["isError"].boolean() == true && called.root()["result"]["content"][0]["text"].text().value_or("").contains("whole number"));
        expect(eq(counter.count, std::int64_t{0}));
        const auto unknown = parsed(agent::mcp_reply(session, R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"counter_take"}})"));
        expect(unknown.root()["error"]["code"].integer() == -32602);
        // An operation named by its last part alone: the way out is the operation meant.
        std::ostringstream short_out;
        const std::array short_name{std::string_view("add")};
        expect(eq(agent::command_line(session, short_name, short_out, errors), 1) && short_out.str().contains(R"("operation":"counter.add")")) << short_out.str();
        // Words without names: the operation's parameters in its catalog's order.
        std::ostringstream bare_out;
        const std::array bare{std::string_view("counter.add"), std::string_view("3")};
        expect(eq(agent::command_line(session, bare, bare_out, errors), 0) && bare_out.str().contains(R"("count":3)")) << bare_out.str();
        expect(eq(counter.count, std::int64_t{3}));
        // A product's own names without it: `add 4` is counter.add for the program `counter`.
        std::ostringstream own_out;
        const std::array own{std::string_view("add"), std::string_view("4")};
        expect(eq(agent::command_line(session, own, own_out, errors, {.product = "counter"}), 0) && own_out.str().contains(R"("count":7)")) << own_out.str();
        // An option the operation does not take is refused, not read as a switch with a word after it: the ones it
        // takes are said, the one meant first.
        std::ostringstream refused, switched;
        for (const std::string_view strange : {"--quiet", "--dry", "--bx", "--json"}) {
            const std::array mixed{std::string_view("counter.add"), strange, std::string_view("2")};
            expect(eq(agent::command_line(session, mixed, switched, refused), 2) && counter.count == 7) << switched.str();
        }
        expect(refused.str().contains("takes no --quiet: it takes --by, --dry_run") && refused.str().contains("--dry (--dry_run?)") && refused.str().contains("--bx (--by?)") && refused.str().contains("takes no --json: its answer is JSON already")) << refused.str();
        const std::array two{std::string_view("counter.add"), std::string_view("--intent"), std::string_view("two more"), std::string_view("2")};
        expect(eq(agent::command_line(session, two, switched, errors), 0) && switched.str().contains(R"("count":9)")) << switched.str();
        // As a person types it: `--dry-run` is the catalog's dry_run; who asks (`--actor`) takes its value, as any
        // request's own member does, and the word after it is still the operation's.
        std::ostringstream typed;
        const std::array as_typed{std::string_view("counter.add"), std::string_view("--dry-run"), std::string_view("--actor"), std::string_view("agent:planner"), std::string_view("5")};
        expect(eq(agent::command_line(session, as_typed, typed, errors), 0) && typed.str().contains(R"("count":14)") && counter.count == 9) << typed.str();
        const std::array acting{std::string_view("counter.add"), std::string_view("--actor"), std::string_view("agent:planner"), std::string_view("1")};
        expect(eq(agent::command_line(session, acting, typed, errors), 0) && counter.count == 10 && counter.actor == "agent:planner") << typed.str();
        // A switch takes the true or false written after it: a dry run said off is no dry run.
        const std::array said_off{std::string_view("counter.add"), std::string_view("--dry-run"), std::string_view("false"), std::string_view("2")};
        expect(eq(agent::command_line(session, said_off, typed, errors), 0) && counter.count == 12) << typed.str();
        // `name=value` names a parameter as `--name value` does; a word with `=` that names none is a word.
        const std::array by_equals{std::string_view("counter.add"), std::string_view("by=3")};
        const std::int64_t before_equals = counter.count;
        expect(eq(agent::command_line(session, by_equals, typed, errors), 0) && counter.count == before_equals + 3) << typed.str();
        // A request typed whole, without `--request`, is that request.
        const std::array whole{std::string_view(R"({"op":"counter.add","by":2})")};
        const std::int64_t before_whole = counter.count;
        expect(eq(agent::command_line(session, whole, typed, errors), 0) && counter.count == before_whole + 2) << typed.str();
        // An operation's --help: it described whole.
        std::ostringstream helped;
        const std::array asking{std::string_view("counter.add"), std::string_view("--help")};
        expect(eq(agent::command_line(session, asking, helped, errors), 0) && helped.str().contains(R"("name":"counter.add")") && helped.str().contains(R"("parameters")"))
            << helped.str();
        // The session's own word's --help: how to ask here, not "no operation `describe`".
        std::ostringstream how;
        const std::array asking_how{std::string_view("describe"), std::string_view("--help")};
        expect(eq(agent::command_line(session, asking_how, how, errors), 0) && !how.str().contains("not-found") && how.str().contains("subjects")) << how.str();
        // Nothing asked: the help, as `--help`.
        std::ostringstream none;
        expect(eq(agent::command_line(session, {}, none, errors), 0) && none.str().contains("A count.") && none.str().contains("    counter ")) << none.str();
    };

    "the command tree is the catalogs' (D-324): help, nested names, a program's own commands, version, an agent's sheets"_test = [] {
        Counter counter;
        agent::SubjectSession session({&counter}, {.command_line = true});
        int mounted = 0;
        const agent::CommandLine how{.product = "counter",
                                     .version = "1.2.3",
                                     .mounts = {{.name = "serve", .summary = "Serves the count to others", .run = [&](std::span<const std::string_view> rest, std::ostream&, std::ostream&) {
                                                     mounted = static_cast<int>(rest.size());
                                                     return 0;
                                                 }}}};
        const auto ran = [&](std::initializer_list<std::string_view> given, int& code) {
            std::ostringstream out, errors;
            code = agent::command_line(session, words(given), out, errors, how);
            return out.str() + errors.str();
        };
        int code = -1;
        // The help: what it is, its commands from the catalog (a product's own without the product), its own words and commands.
        const std::string help = ran({"--help"}, code);
        expect(eq(code, 0) && help.contains("A count.") && help.contains("add") && help.contains("Adds to the count") && help.contains("serve") &&
               help.contains("find") && help.contains("holds the terminal") && help.contains("--agent-skill-doc"))
            << help;
        expect(ran({"--version"}, code).contains("counter 1.2.3") && eq(code, 0));
        // A program's own command runs with the words after it.
        expect(eq(agent::command_line(session, words({"serve", "a", "b"}), std::cout, std::cerr, how), 0) && eq(mounted, 2));
        // An operation by its parts as words: `counter add 2` is counter.add.
        expect(ran({"counter", "add", "2"}, code).contains(R"("count":2)") && eq(code, 0)) << ran({"counter", "add", "2"}, code);
        // An agent's sheet: the program at the root, an operation below it.
        const std::string root_sheet = ran({"--agent-skill-doc"}, code);
        expect(eq(code, 0) && root_sheet.starts_with("# counter\n") && root_sheet.contains("`counter add` — Adds to the count") && root_sheet.contains("counter subjects")) << root_sheet;
        const std::string add_sheet = ran({"add", "--agent-skill-doc"}, code);
        expect(eq(code, 0) && add_sheet.starts_with("# counter add\n") && add_sheet.contains("`--by` (integer, optional)") && add_sheet.contains("undone by")) << add_sheet;
        expect(ran({"nothing", "--agent-skill-doc"}, code).contains("no command `nothing`") && eq(code, 2));
        // An operation's --help is still it described whole, as records.
        expect(ran({"add", "--help"}, code).contains(R"("name":"counter.add")") && eq(code, 0));
        // A group's help, asked for by its name alone and as a command's is.
        std::ostringstream group, group_asked, unsaid;
        expect(eq(agent::command_line(session, words({"counter"}), group, unsaid, {.program = "lab"}), 0) && group.str().contains("Adds to the count")) << group.str() << unsaid.str();
        expect(eq(agent::command_line(session, words({"counter", "--help"}), group_asked, unsaid, {.program = "lab"}), 0) && eq(group_asked.str(), group.str())) << group_asked.str() << unsaid.str();
        // The tree and the sheets agree, by cmdline's own check: each command a sheet, each command line in one parses.
        const std::string agreed = ran({"--agent-skill-check"}, code);
        expect(eq(code, 0) && agreed.empty()) << agreed;
    };

    "a carried catalog is the mount's: not in the tree, in the sheet through its command, no MCP tool (G3)"_test = [] {
        static constexpr std::array<control::Parameter, 1> read_parameters{{{"unit", "string", "", true, "bar psi"}}};
        static constexpr std::array<std::string_view, 1> read_examples{R"({"op":"gauge.read","unit":"bar"})"};
        static constexpr std::array<control::CatalogEntry, 1> gauge{{
            {{"gauge.read", openas::Effect::read, false}, "The pressure a running gauge shows", read_parameters, "json", control::Cost::instant, "", false, false, false, read_examples},
        }};
        static constexpr std::array<std::string_view, 2> steps{R"({"op":"gauge.read","unit":"psi"})", R"({"op":"describe","operation":"gauge.read"})"};
        static constexpr std::array<control::Task, 1> tasks{{{"read-pressure", "Read the pressure in psi", steps}}};
        Counter counter;
        agent::CatalogSubject carried("gauge", "example.gauge@1", gauge, {"A gauge.", tasks});
        agent::SubjectSession session({&counter}, {.carried = {{&carried, "counter gauges <operation> <gauge>"}}, .command_line = true});
        const agent::CommandLine how{.product = "counter", .mounts = {{.name = "gauges", .summary = "A running gauge's operations", .run = {}}}};
        const auto ran = [&](std::initializer_list<std::string_view> given, int& code) {
            std::ostringstream out, errors;
            code = agent::command_line(session, words(given), out, errors, how);
            return out.str() + errors.str();
        };
        int code = -1;
        const std::string help = ran({"--help"}, code);
        expect(eq(code, 0) && help.contains("gauges") && !help.contains("pressure")) << "the tree has the mount, not the carried operations: " << help;
        const std::string sheet = ran({"--agent-skill-doc"}, code);
        expect(sheet.contains("## Tasks of `gauge`, through `counter gauges <operation> <gauge>`") && sheet.contains("counter gauges gauge.read <gauge> --unit psi\n") &&
               sheet.contains("counter describe --operation gauge.read\n") && sheet.contains("- `counter gauges <operation> <gauge>` — gauge.read"))
            << sheet;
        expect(!sheet.contains("`counter gauge read`") && sheet.starts_with("# counter\n\nA count.")) << "the program's own about, not the carried one's";
        const std::string read_sheet = ran({"gauge.read", "--agent-skill-doc"}, code);
        expect(eq(code, 0) && read_sheet.starts_with("# counter gauges gauge.read <gauge>\n") && read_sheet.contains("counter gauges gauge.read <gauge> --unit bar")) << read_sheet;
        // Asked here, it says the command.
        const std::string asked = ran({"gauge", "read"}, code);
        expect(eq(code, 1) && asked.contains(R"("hint":"counter gauges gauge.read <gauge>")")) << asked;
        const std::string listed = agent::mcp_reply(session, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
        expect(!listed.contains("gauge_read") && listed.contains("counter_read")) << listed;
        const std::string agreed = ran({"--agent-skill-check"}, code);
        expect(eq(code, 0) && agreed.empty()) << "the carried commands parse under their mount: " << agreed;
    };

    "the root's sheet is an index in the words the command is typed with: the first task whole, the next a line, a command its first clause"_test = [] {
        static constexpr std::array<control::Parameter, 1> parameters{{{"unit", "string", "", true}}};
        static constexpr std::array<control::CatalogEntry, 1> meter{{
            {{"meter.read", openas::Effect::read, false}, "A reading of the meter: its value, its unit and when it was taken", parameters, "json", control::Cost::instant, "", false},
        }};
        static constexpr std::array<std::string_view, 1> steps{R"({"op":"meter.read","unit":"bar"})"};
        static constexpr std::array<control::Task, 2> tasks{{{"read", "Read it", steps, "All there is to know of reading."}, {"read-again", "Read it again", steps, "More of the same."}}};
        agent::CatalogSubject held("meter", "example.meter@1", meter, {"A meter.", tasks});
        agent::SubjectSession session({&held}, {.command_line = true});
        std::ostringstream out, errors;
        expect(eq(agent::command_line(session, words({"--agent-skill-doc"}), out, errors, {.program = "lab meter"}), 0)) << errors.str();
        const std::string sheet = out.str();
        expect(sheet.starts_with("# lab meter\n") && sheet.contains("`lab meter subjects`") && sheet.contains("lab meter meter read --unit bar\n") && sheet.contains("`lab meter describe --task <name>`")) << sheet;
        expect(sheet.contains("All there is to know") && sheet.contains("- `read-again` — Read it again") && !sheet.contains("More of the same")) << sheet;
        expect(sheet.contains("- `lab meter meter read` — A reading of the meter\n")) << sheet;
    };

    "a sheet whose command line the tree does not take is a problem the check names"_test = [] {
        static constexpr std::array<control::Parameter, 1> parameters{{{"unit", "string", "", true}}};
        static constexpr std::array<std::string_view, 1> wrong{R"({"op":"meter.read","units":"bar"})"};
        static constexpr std::array<control::CatalogEntry, 1> meter{{
            {{"meter.read", openas::Effect::read, false}, "A reading", parameters, "json", control::Cost::instant, "", false, false, false, wrong},
        }};
        agent::CatalogSubject held("meter", "example.meter@1", meter, {"A meter.", {}});
        agent::SubjectSession session({&held}, {.command_line = true});
        std::ostringstream out, errors;
        expect(eq(agent::command_line(session, words({"--agent-skill-check"}), out, errors, {.product = "tool"}), 1) && out.str().contains("--units")) << out.str();
    };

    "what holds the terminal is a person's command line's: run there, refused elsewhere with the way, no MCP tool"_test = [] {
        Counter counter;
        agent::SubjectSession over_protocol({&counter});
        const agent::Answered refused = agent::answer_to(over_protocol, R"({"op":"counter.watch"})");
        expect(eq(refused.exit_code, 1) && std::ranges::any_of(refused.records, [](const std::string& record) { return record.contains(R"("code":"refused")") && record.contains("command line"); }))
            << refused.records.size();
        const std::string listed = agent::mcp_reply(over_protocol, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
        expect(listed.contains("counter_add") && !listed.contains("counter_watch")) << listed;
        agent::SubjectSession typed({&counter}, {.command_line = true});
        std::ostringstream out, errors;
        const std::array watch{std::string_view("counter.watch")};
        expect(eq(agent::command_line(typed, watch, out, errors), 0) && out.str().contains(R"("count":0)")) << out.str() << errors.str();
    };

    "MCP over lines: initialize, a notification unanswered, ping, an unknown method"_test = [] {
        Counter counter;
        agent::SubjectSession session({&counter});
        std::istringstream in(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"ping"}
{"jsonrpc":"2.0","id":3,"method":"resources/list"}
)");
        std::ostringstream out;
        expect(eq(agent::serve_mcp(session, in, out, {.name = "counter-tool"}), 0));
        std::vector<std::string> lines;
        std::istringstream back(out.str());
        for (std::string line; std::getline(back, line);) lines.push_back(line);
        expect(fatal(eq(lines.size(), std::size_t{3}))) << out.str();
        expect(lines[0].contains(R"("protocolVersion":"2025-06-18")") && lines[0].contains(R"("name":"counter-tool")") && lines[0].contains("subjects"));
        expect(lines[1].contains(R"("id":2,"result":{})"));
        expect(lines[2].contains(R"("code":-32601)"));
    };
}};
