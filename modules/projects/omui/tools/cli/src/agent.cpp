module omui.cli;

import std;
import mcpplibs.os;
import omui.core;
import omui.agent;
import omui.mcp;

namespace omui::cli {

Value run_for_agent(std::string_view command, const Value& args) {
    // The operation asked of the subject `omui` as any entry asks it: one request, its records (what it wrote) and
    // its exit code; what it said went wrong, from its error record.
    Project project;
    meng::agent::SubjectSession session({&project});
    Value request = args.map() ? args : Value(Value::Map{});
    request.set("op", std::string(command));
    const meng::agent::Answered answered = meng::agent::answer_to(session, request.json());
    std::string written, said;
    for (const std::string& record : answered.records) {
        const auto parsed = parse_json(record);
        if (!parsed) continue;
        const std::string kind(parsed->get("kind") ? parsed->get("kind")->as_string() : std::string_view{});
        if (kind == "data" && parsed->get("data")) written += parsed->get("data")->json() + "\n";
        if (kind == "error" && parsed->get("text")) said += std::string(parsed->get("text")->as_string()) + "\n";
    }
    return Value{}.set("exit", static_cast<double>(answered.exit_code)).set("out", written).set("err", said);
}

// omui agent <operation> <app> …: an application by its endpoint's name. `ls` lists them, `sweep` presses every
// control, `call` sends a request of the protocol's as it is; every other word names an operation of its catalogs
// (the protocol's, and those `more` carries).
int agent(std::vector<std::string> words, const std::optional<std::string>& dir_option, std::ostream& out, std::ostream& err, std::span<const Verbs> more) {
    const std::filesystem::path dir = dir_option ? mcpplibs::os::fs::from_utf8(*dir_option) : agent::default_directory();
    // The program that carries this command says its own name (omui, mstudio, meng): what a person or an agent types.
    const std::string self = std::format("{} agent", mcpplibs::os::env::image().transform([](const std::filesystem::path& image) {
        return mcpplibs::os::fs::utf8(image.stem());
    }).value_or("omui"));
    if (words.empty() || words.front() == "--help" || words.front() == "-h") {
        std::string names;
        for (const auto& entry : agent::catalog) names += std::format(" {}", entry.operation.name.substr(3));
        std::string carried;
        for (const Verbs& verbs : more) carried += std::format(", {}.*", verbs.name);
        (words.empty() ? err : out) << "usage: " << self << " <operation> <app> [its parameters, in order or --name value] [--actor A] [--out FILE]\n"
                                       "  the protocol's operations:"
                                    << names << std::format("\n  the verbs of generation and tasks{}: generate.*, task.*{}\n", more.empty() ? "" : ", and those carried here", carried)
                                    << std::format("  {0} ls | sweep <app> [--root ID] | call <app> '<request>'; {0} <operation> --help describes one\n", self);
        return words.empty() ? 2 : 0;
    }
    if (words.front() == "ls") {
        for (const agent::EndpointInfo& e : agent::list(dir)) out << std::format("{}\t{}\t{}\n", e.name, e.app.empty() ? "-" : e.app, e.interface_name);
        return 0;
    }
    const std::string op = words.front();
    if (words.size() > 1 && (words[1] == "--help" || words[1] == "-h"))  // described by the catalog: no application needed
        return operate_running(std::move(words), [](const Value&, std::chrono::milliseconds) { return std::vector<Value>{}; }, out, err, more);
    if (words.size() < 2 || words[1].starts_with("--")) {
        err << std::format("{0} {1}: which application? ({0} ls lists them)\n", self, op);
        return 2;
    }
    const std::string app_name = words[1];
    words.erase(words.begin() + 1);
    auto client = agent::Client::connect(app_name, dir);
    if (!client) {
        err << client.error().text() << std::format("\n({} ls lists the applications that listen)\n", self);
        return 1;
    }
    if (op == "sweep") return sweep([&](const Value& request) { return client->call(request, std::chrono::seconds(30)); }, sweeping(words), out, err);
    if (op == "call") {
        auto request = raw_request(std::span(words).subspan(1));
        if (!request) {
            err << self << " call: " << request.error() << '\n';
            return 2;
        }
        return print_records(client->call(*request, std::chrono::seconds(30)), out);
    }
    return operate_running(std::move(words), [&](const Value& request, std::chrono::milliseconds limit) { return client->call(request, limit); }, out, err, more);
}

Reached::Reached(std::string_view program, std::span<const Verbs> more) : through_(std::format("{} agent <operation> <app>", program)) {
    const auto add = [&](std::string_view name, std::span<const meng::agent::control::CatalogEntry> operations, meng::agent::control::Guide guide, std::string_view listing) {
        subjects_.push_back(std::make_unique<meng::agent::CatalogSubject>(name, "openmui.tree@0.1", operations, guide, listing));
    };
    add("ui", agent::catalog, agent::guide, agent::listing);
    add("generate", agent::generate::catalog, agent::generate::guide, agent::generate::listing);
    add("job", agent::jobs::catalog, agent::jobs::guide, agent::jobs::listing);
    for (const Verbs& verbs : more) add(verbs.name, verbs.operations, verbs.guide, verbs.listing);
}

std::vector<meng::agent::Carried> Reached::carried() const {
    std::vector<meng::agent::Carried> out;
    for (const auto& subject : subjects_) out.push_back({subject.get(), through_});
    return out;
}

int serve_mcp(const meng::agent::Arguments& a, std::ostream& err, std::span<const Verbs> more) {
    // The protocol is this process's standard streams, whatever `out` is.
    mcp::ServerOptions o;
    if (auto v = a.value("app")) o.app = *v;
    if (auto v = a.value("actor")) o.actor = *v;
    if (auto v = a.value("way")) {
        const auto way = mcp::way_named(*v);
        if (!way) {
            err << "omui mcp: --way is semantic, a11y-tree or screenshot\n";
            return 1;
        }
        o.way = *way;
    }
    if (auto v = a.value("tools")) {
        if (*v != "lean" && *v != "all") {
            err << "omui mcp: --tools is lean (the few most tasks use, and find for the rest) or all\n";
            return 1;
        }
        o.every_tool = *v == "all";
    }
    if (auto directory = a.value("dir")) o.directory = mcpplibs::os::fs::from_utf8(*directory);
    for (const std::string& file : a.values("ops")) {
        auto listing = mcp::read_listing(mcpplibs::os::fs::from_utf8(file));
        if (!listing) {
            err << "omui mcp: " << listing.error() << "\n";
            return 1;
        }
        o.listings.push_back(std::move(*listing));
    }
    // The verbs a tool above omui carries (Meng Studio's design.*), under the rules generate.*'s keep.
    for (const Verbs& verbs : more)
        if (auto listing = parse_json(verbs.listing)) o.verbs.push_back(std::move(*listing));
    // The command line's own commands, for the agent to run here (W15: what writes something to keep asks first).
    o.commands = parse_json(ops::listing).value_or(Value{});
    o.run_command = run_for_agent;
    mcp::Server server(std::move(o));
    mcp::StdioTransport stdio;
    server.serve(stdio);
    return 0;
}

std::optional<std::string> take_option(std::vector<std::string>& words, std::string_view option) {
    const auto at = std::ranges::find(words, option);
    if (at == words.end() || at + 1 == words.end()) return std::nullopt;
    std::string value = *(at + 1);
    words.erase(at, at + 2);
    return value;
}

void answer_written(meng::agent::Answer& answer, std::string_view op, int code, const std::string& out, const std::string& err, int exit_code) {
    std::istringstream lines(out);
    std::string text;
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with('{')) answer.data(line);
        else if (!line.empty()) text += line + "\n";
    }
    if (!text.empty()) answer.data(Value{}.set("text", text).json());
    if (code != 0) {
        std::string said = err;
        while (!said.empty() && said.back() == '\n') said.pop_back();
        answer.fail(code == 2 ? std::string_view(openas::error_code::invalid_argument) : std::string_view("failed"), said.empty() ? std::format("{} ended with {}", op, code) : said, exit_code);
    }
}

int run(std::span<const std::string> argv, std::ostream& out, std::ostream& err) {
    std::vector<std::string> words(argv.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(argv.size(), 1)), argv.end());
    // `--dir DIR` before the command is the command's own (where endpoints and the bridge say where they are).
    if (words.size() > 2 && words.front() == "--dir") std::rotate(words.begin(), words.begin() + 2, words.begin() + 3);
    // A running application's operations (omui agent, omui page): the protocol's catalogs through the tool kernel.
    const auto running = [](bool paired_page) {
        return [paired_page](std::span<const std::string_view> rest, std::ostream& out, std::ostream& err) {
            std::vector<std::string> words(rest.begin(), rest.end());
            const std::optional<std::string> dir = take_option(words, "--dir");
            if (paired_page) return page(std::move(words), dir ? std::optional(mcpplibs::os::fs::from_utf8(*dir)) : std::nullopt, out, err);
            return agent(std::move(words), dir, out, err);
        };
    };
    // The project's operations (omui build, omui tools install …): the subject `omui` through the tool kernel's command
    // line, a person's — what holds the terminal runs here too; its help, version and sheets are the kernel's tree.
    Project project;
    project.live_out = &out;
    project.live_errors = &err;
    // A running application's catalogs carried: `omui find` and `omui describe` cover them, each operation's
    // command `omui agent <operation> <app>`.
    const Reached reached("omui");
    meng::agent::SubjectSession session({&project}, {.carried = reached.carried(), .command_line = true});
    const std::vector<std::string_view> viewed(words.begin(), words.end());
    return meng::agent::command_line(
        session, viewed, out, err,
        {.product = "omui",
         .version = "0.1.0",
         .about = "The openmui command line: a project's commands (over mcpp and mtest), its documents, and running applications.",
         .mounts = {{.name = "agent", .summary = "A running application's operations: the protocol's and its verbs (omui agent --help lists them)", .run = running(false)},
                    {.name = "page", .summary = "A page in a browser, paired with `omui connect`, operated the same way", .run = running(true)}}});
}

}  // namespace omui::cli
