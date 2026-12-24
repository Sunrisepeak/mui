// mstudio: Live Design's commands — the design's history carried into git (its commits, branches and tags, the work
// tree untouched), a running application's design.* verbs typed by the designer's catalog, and an MCP server that
// lists them as design_* tools beside omui's (the commands that were `omui design` and omui's design catalog, D-294).
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import omui.core;
import omui.cli;
import omui.mcp;
import mstudio.cli;

using namespace mcpplibs::mtest;
using omui::Value;

namespace {

struct Ran {
    int code;
    std::string out, err;
};

Ran invoke(std::vector<std::string> args) {
    std::ostringstream out, err;
    const auto code = mstudio::cli::run(args, out, err);
    return {code, out.str(), err.str()};
}

// The data records of an operation's answer.
std::vector<Value> records(const std::string& text) {
    std::vector<Value> out;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        auto value = omui::parse_json(line);
        if (!value) continue;
        if (!value->get("kind")) out.push_back(std::move(*value));
        else if (value->get("kind")->as_string() == "data" && value->get("data")) out.push_back(*value->get("data"));
    }
    return out;
}

}  // namespace

static UTest cases{"mstudio", [] {
    "mstudio alone: Live Design's commands, and where the development player comes from"_test = [] {
        const Ran ran = invoke({"mstudio"});
        expect(eq(ran.code, 0));
        // The tool kernel's tree, made from the catalog (D-324): `design` holds sync and film.
        for (const auto* command : {"    design ", "    agent ", "    mcp ", "omui dev"})
            expect(ran.out.contains(command)) << command << ran.out;
        const Ran design = invoke({"mstudio", "design"});
        expect(eq(design.code, 0) && design.out.contains("sync") && design.out.contains("film")) << design.out;
        expect(invoke({"mstudio", "design", "sync", "--help"}).out.contains(R"("name":"mstudio.design.sync")"));
    };

    "what mstudio carries is found and described with the command that reaches it: a running application's ui.*, the designer's design.* (G3)"_test = [] {
        const Ran found = invoke({"mstudio", "find", "see", "what", "the", "app", "looks", "like"});
        expect(eq(found.code, 0)) << found.err;
        const auto data = records(found.out);
        expect(fatal(!data.empty() && data.front().get("found") && data.front().get("found")->list()));
        const auto& listed = *data.front().get("found")->list();
        bool capture = false;
        for (std::size_t index = 0; index < std::min<std::size_t>(listed.size(), 3); ++index) {
            const Value& each = listed[index];
            const std::string requests = each.get("requests") ? each.get("requests")->json() : std::string();
            if (each.get("subject") && each.get("subject")->as_string() == "ui" && requests.contains("ui.capture") && each.get("through") &&
                each.get("through")->as_string().starts_with("mstudio agent "))
                capture = true;
        }
        expect(capture) << "ui.capture in the first three, with its command: " << found.out;
        const Ran described = invoke({"mstudio", "describe", "design.commit"});
        expect(eq(described.code, 0) && described.out.contains(R"("through":"mstudio agent design.commit <app>")")) << described.out;
        // Asked of mstudio itself, it says the command; its own `design film` stays its own.
        const Ran asked = invoke({"mstudio", "ui.capture"});
        expect(eq(asked.code, 1) && asked.out.contains(R"("hint":"mstudio agent ui.capture <app>")")) << asked.out;
        expect(invoke({"mstudio", "design", "film", "--help"}).out.contains(R"("name":"mstudio.design.film")"));
        const Ran checked = invoke({"mstudio", "--agent-skill-check"});
        expect(eq(checked.code, 0) && checked.out.empty()) << "the tree and the sheets agree (cmdline's check): " << checked.out;
    };

    "design sync: Live Design's commits become git commits on design/<branch>, the work tree and HEAD untouched; again, nothing new"_test = [] {
        const auto repository = std::filesystem::temp_directory_path() / "mstudio-cli-design-sync";
        std::error_code error;
        std::filesystem::remove_all(repository, error);
        std::filesystem::create_directories(repository / "app", error);
        const auto git = [&](std::vector<std::string> args) {
            mcpplibs::os::process::spawn_options options;
            options.program = "git";
            options.args = std::move(args);
            options.cwd = repository;
            options.env = {{"GIT_AUTHOR_NAME", "omui"}, {"GIT_AUTHOR_EMAIL", "omui@example.org"}, {"GIT_COMMITTER_NAME", "omui"},
                           {"GIT_COMMITTER_EMAIL", "omui@example.org"}};
            auto ran = mcpplibs::os::process::run(std::move(options));
            std::string out = ran ? ran->out : std::string();
            while (!out.empty() && out.back() == '\n') out.pop_back();
            return std::pair{ran && ran->status.shell_code() == 0, out};
        };
        if (!mcpplibs::os::env::find_executable("git")) return;  // no git here: nothing to carry it into
        std::ofstream(repository / "app" / "app.ts", std::ios::binary) << "mount(\"main\", text({ text: \"one\" }));\n";
        expect(git({"init", "-q", "-b", "work"}).first && git({"add", "."}).first && git({"commit", "-q", "-m", "start"}).first);
        const std::string start = git({"rev-parse", "HEAD"}).second;
        meng::agent::History history(repository / "app" / ".omui" / "design");
        expect(history.commit({{"app.ts", "mount(\"main\", text({ text: \"two\" }));\n"}}, "says two", "agent:designer", "t2").has_value());
        expect(history.branch("loud").has_value() && history.switch_to("loud").has_value());
        expect(history.commit({{"app.ts", "mount(\"main\", text({ text: \"THREE\" }));\n"}}, "shouts three", "agent:designer", "t3").has_value());
        expect(history.tag("first-try", "main").has_value());

        const auto ran = invoke({"mstudio", "design", "sync", "--dir", mcpplibs::os::fs::utf8(repository / "app")});
        expect(eq(ran.code, 0)) << ran.err;
        expect(eq(records(ran.out).size(), std::size_t{2})) << ran.out;
        expect(eq(git({"show", "design/main:app/app.ts"}).second, std::string("mount(\"main\", text({ text: \"two\" }));")));
        expect(eq(git({"show", "design/loud:app/app.ts"}).second, std::string("mount(\"main\", text({ text: \"THREE\" }));")));
        expect(eq(git({"rev-parse", "design/loud~1"}).second, git({"rev-parse", "design/main"}).second)) << "a branch grows from its parent's commit";
        expect(eq(git({"log", "-1", "--format=%an", "design/main"}).second, std::string("agent:designer"))) << "a design commit is its actor's";
        expect(eq(git({"rev-parse", "design/main~1"}).second, start)) << "the design grows from where the repository was";
        expect(eq(git({"rev-parse", "design/first-try^{commit}"}).second, git({"rev-parse", "design/main"}).second)) << "tags too";
        expect(eq(git({"rev-parse", "HEAD"}).second, start) && eq(git({"status", "--porcelain", "--untracked-files=no"}).second, std::string()))
            << "HEAD and the work tree as they were";
        const std::string main_before = git({"rev-parse", "design/main"}).second, loud_before = git({"rev-parse", "design/loud"}).second;
        const auto again = invoke({"mstudio", "design", "sync", "--dir", mcpplibs::os::fs::utf8(repository / "app")});
        expect(eq(again.code, 0)) << again.out << again.err;
        expect(eq(git({"rev-parse", "design/main"}).second, main_before) && eq(git({"rev-parse", "design/loud"}).second, loud_before)) << "again: nothing new";
    };

    "the designer's verbs typed by its catalog: design.* is an `invoke`, its arguments in the catalog's order beside what the request carries"_test = [] {
        std::vector<Value> sent;
        const omui::cli::Transport recorded = [&](const Value& request, std::chrono::milliseconds) {
            sent.push_back(request);
            return std::vector<Value>{Value{}.set("kind", "result").set("exitCode", 0)};
        };
        const auto request = [&](std::vector<std::string> words) {
            sent.clear();
            std::ostringstream out, err;
            (void)omui::cli::operate_running(std::move(words), recorded, out, err, mstudio::cli::designer_verbs());
            return sent.empty() ? Value{} : sent.front();
        };
        const auto text = [](const Value& request, std::string_view key) { return request.get(key) ? request.get(key)->json() : std::string("(none)"); };
        const Value sources = request({"design.sources"});
        expect(eq(text(sources, "op"), std::string(R"("invoke")")) && eq(text(sources, "verb"), std::string(R"("design.sources")"))) << sources.json();
        const Value verb = request({"design.set", "main/title", R"({"text":"Hi"})", "--answer", "yes"});
        expect(eq(text(verb, "op"), std::string(R"("invoke")")) && eq(text(verb, "verb"), std::string(R"("design.set")")) && eq(text(verb, "answer"), std::string(R"("yes")")) &&
               verb.get("args") && eq(text(*verb.get("args"), "node"), std::string(R"("main/title")")) && eq(text(*verb.get("args"), "props"), std::string(R"({"text":"Hi"})")))
            << verb.json();
        // The protocol's own still answer as omui's do.
        expect(eq(text(request({"snapshot"}), "op"), std::string(R"("snapshot")")));
        // Described by the catalog with no application: `mstudio agent design.edit --help`.
        const Ran described = invoke({"mstudio", "agent", "design.edit", "--help"});
        expect(eq(described.code, 0) && described.out.contains(R"("name":"design.edit")")) << described.out << described.err;
    };

    "mstudio mcp: omui's server with Live Design's verbs as design_* tools — their schemas and hints the designer's catalog's"_test = [] {
        std::vector<Value> verbs;
        for (const omui::cli::Verbs& carried : mstudio::cli::designer_verbs()) verbs.push_back(omui::parse_json(carried.listing).value());
        omui::mcp::Server server({.directory = std::filesystem::temp_directory_path() / "mstudio-mcp-empty", .verbs = verbs, .every_tool = true});
        const Value::List tools = server.tools();
        expect(eq(tools.size(), std::size_t{78})) << "twenty ui_* tools, Live Design's thirty-nine (design.steps and design.changes' three among them), runtime generation's sixteen and the tasks' three";
        std::set<std::string> names;
        for (const Value& tool : tools) names.insert(std::string(tool.get("name")->as_string()));
        for (const auto* name : {"design_begin", "design_sources", "design_edit", "design_set", "design_history_commit", "design_show", "design_commit", "design_pace"})
            expect(names.contains(name)) << name;
        const auto hint = [&](std::string_view tool, std::string_view key) {
            for (const Value& t : tools)
                if (t.get("name")->as_string() == tool) return t.get("annotations")->get(key)->as_bool();
            return false;
        };
        // From the designer's catalog (design.ops.xdef.ts): an edit takes the script's path and text, and is undone.
        expect(hint("design_sources", "readOnlyHint") && !hint("design_edit", "readOnlyHint") && !hint("design_edit", "destructiveHint")) << "design: reads and edits";
        for (const Value& t : tools)
            if (t.get("name")->as_string() == "design_edit") {
                const Value* properties = t.get("inputSchema")->get("properties");
                expect(properties->get("path") && properties->get("text") && properties->get("app")) << t.json();
                expect(t.get("description")->as_string().contains("the application's verb design.edit")) << t.json();
            }
    };

    "mstudio connect (PL2): a client's configuration given `mstudio mcp` beside its servers; taken out by its undo"_test = [] {
        namespace fs = std::filesystem;
        const fs::path project = fs::temp_directory_path() / std::format("mstudio-connect-{}", std::random_device{}());
        fs::remove_all(project);
        fs::create_directories(project);
        const std::string dir = mcpplibs::os::fs::utf8(project);
        // Claude Code: the project's .mcp.json, a server it had kept.
        (void)mcpplibs::os::fs::write(project / ".mcp.json", R"({"mcpServers":{"other":{"command":"other-server","args":[]}}})");
        const Ran claude = invoke({"mstudio", "connect", "claude-code", "--dir", dir});
        expect(fatal(eq(claude.code, 0))) << claude.err;
        const auto config = omui::parse_json(*mcpplibs::os::fs::read(project / ".mcp.json"));
        expect(fatal(config.has_value() && config->get("mcpServers")));
        const Value& servers = *config->get("mcpServers");
        expect(servers.get("other") != nullptr) << "the servers it had stay";
        expect(fatal(servers.get("mstudio") != nullptr));
        const Value::List& args = *servers.get("mstudio")->get("args")->list();
        expect(!args.empty() && args.back().as_string() == "mcp" && !servers.get("mstudio")->get("command")->as_string().empty()) << servers.json();
        // Its answer's undo takes it out, the others as they were; connected twice, one entry.
        const auto answer = records(claude.out);
        expect(fatal(!answer.empty() && answer.front().get("undo")));
        const Value undo = *answer.front().get("undo");
        expect(eq(invoke({"mstudio", "--request", undo.json()}).code, 0));
        const auto after = omui::parse_json(*mcpplibs::os::fs::read(project / ".mcp.json"));
        expect(after && after->get("mcpServers")->get("mstudio") == nullptr && after->get("mcpServers")->get("other") != nullptr) << after->json();
        // Cursor: the project's .cursor/mcp.json, made where there was none.
        expect(eq(invoke({"mstudio", "connect", "cursor", "--dir", dir}).code, 0));
        expect(mcpplibs::os::fs::read(project / ".cursor" / "mcp.json").value_or("").contains(R"("mstudio")"));
        // Codex: its own configuration ($CODEX_HOME/config.toml; here a file named), a table of TOML among the ones it
        // has; a project's is refused.
        const fs::path codex = project / "codex-home";
        fs::create_directories(codex);
        (void)mcpplibs::os::fs::write(codex / "config.toml", "model = \"o4\"\n\n[mcp_servers.mstudio]\ncommand = \"old\"\n\n[mcp_servers.mstudio.env]\nA = \"1\"\n\n[mcp_servers.other]\ncommand = \"x\"\n");
        expect(invoke({"mstudio", "connect", "codex", "--scope", "project", "--dir", dir}).code != 0) << "Codex reads its own";
        const Ran codex_ran = invoke({"mstudio", "connect", "codex", "--file", mcpplibs::os::fs::utf8(codex / "config.toml")});
        expect(eq(codex_ran.code, 0)) << codex_ran.err;
        const std::string toml = mcpplibs::os::fs::read(codex / "config.toml").value_or("");
        expect(toml.starts_with("model = \"o4\"") && toml.contains("[mcp_servers.other]") && !toml.contains("command = \"old\"") && !toml.contains("A = \"1\"")) << toml;
        expect(toml.contains("[mcp_servers.mstudio]\ncommand = ") && toml.contains("args = [\"mcp\"]") ) << toml;
        // A client it does not know, a user's scope Claude Code keeps itself: refused, with what to do.
        expect(invoke({"mstudio", "connect", "vim"}).code != 0);
        const Ran user = invoke({"mstudio", "connect", "claude-code", "--scope", "user"});
        expect(user.code != 0 && (user.out + user.err).contains("claude mcp add --scope user")) << user.out << user.err;
        fs::remove_all(project);
    };
}};
