// mstudio connect (cli.cppm; the plan 2026-12-21's PL2): an agent client given Meng Studio's MCP server, `mstudio mcp`,
// in the configuration it reads its servers from, beside the servers it has — Claude Code a project's `.mcp.json`,
// Cursor a project's `.cursor/mcp.json` or the user's, Codex its own configuration (`$CODEX_HOME/config.toml`). The
// client then reaches the designer's verbs and omui's tools with no skill installed: what it needs to begin is in the
// catalogs those tools describe.
module mstudio.cli;

import std;
import mcpplibs.os;
import omui.core;
import meng.agent;

namespace mstudio::cli {

namespace {

using omui::Value;
namespace os = mcpplibs::os;

// Where a client keeps its servers.
struct Client {
    std::string_view name;
    std::string_view project;  // in the project ("" none)
    std::string_view user;     // in the user's home ("" none)
    bool toml = false;         // Codex's TOML; the others' JSON under `mcpServers`
};
constexpr std::array clients{Client{"claude-code", ".mcp.json", "", false}, Client{"cursor", ".cursor/mcp.json", ".cursor/mcp.json", false},
                             Client{"codex", "", ".codex/config.toml", true}};

// A TOML basic string.
std::string toml_text(std::string_view text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') out += '\\';
        out += letter;
    }
    return out + "\"";
}

// A TOML file without the table `[mcp_servers.<name>]` and its subtables; and with it again when `entry` says so.
std::string toml_with(std::string_view text, std::string_view name, const std::vector<std::string>& command, bool put, bool& had) {
    const std::string header = std::format("[mcp_servers.{}]", name), nested = std::format("[mcp_servers.{}.", name);
    std::string out;
    bool inside = false;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find('\n', start);
        const std::string_view line = text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start + 1);
        start = end == std::string_view::npos ? text.size() : end + 1;
        std::string_view bare = line;
        while (!bare.empty() && (bare.front() == ' ' || bare.front() == '\t')) bare.remove_prefix(1);
        while (!bare.empty() && (bare.back() == '\n' || bare.back() == '\r' || bare.back() == ' ')) bare.remove_suffix(1);
        if (bare.starts_with('[')) inside = bare == header || bare.starts_with(nested);
        if (bare == header) had = true;
        if (!inside) out += line;
    }
    if (!put) return out;
    if (!out.empty() && !out.ends_with('\n')) out += '\n';
    if (!out.empty() && !out.ends_with("\n\n")) out += '\n';
    std::string args;
    for (std::size_t index = 1; index < command.size(); ++index) args += std::format("{}{}", index > 1 ? ", " : "", toml_text(command[index]));
    return out + std::format("{}\ncommand = {}\nargs = [{}]\n", header, toml_text(command.front()), args);
}

}  // namespace

int connect(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::string asked = arguments.value("client").value_or("");
    const auto client = std::ranges::find(clients, asked, &Client::name);
    if (client == clients.end()) {
        err << std::format("mstudio connect: `{}` is no client this connects: claude-code, codex or cursor\n", asked);
        return 2;
    }
    const std::string scope = arguments.value("scope").value_or(client->project.empty() ? "user" : "project");
    if (scope != "project" && scope != "user") {
        err << "mstudio connect: `--scope` is project or user\n";
        return 2;
    }
    if (scope == "project" && client->project.empty()) {
        err << std::format("mstudio connect: {} reads its servers from its own configuration, not a project's: `mstudio connect {} --scope user`\n", client->name,
                           client->name);
        return 2;
    }
    if (scope == "user" && client->user.empty()) {
        err << std::format("mstudio connect: {} keeps a user's servers itself: `claude mcp add --scope user mstudio -- mstudio mcp`, or connect a project here\n",
                           client->name);
        return 2;
    }
    const std::string name = arguments.value("name").value_or("mstudio");
    if (name.empty() || !std::ranges::all_of(name, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_'; })) {
        err << std::format("mstudio connect: `{}` is no server name: letters, digits, `-` and `_`\n", name);
        return 2;
    }
    const std::filesystem::path project = std::filesystem::absolute(os::fs::from_utf8(arguments.value("dir").value_or(".")));
    std::filesystem::path file = os::fs::from_utf8(arguments.value("file").value_or(""));
    if (!file.empty()) {
        file = std::filesystem::absolute(file);
    } else if (scope == "project") {
        file = project / os::fs::from_utf8(client->project);
    } else {
        // Codex's home is `$CODEX_HOME` when it is set.
        const auto codex_home = client->toml ? os::env::get("CODEX_HOME") : std::nullopt;
        const auto home = os::dirs::home();
        if (!codex_home && !home) {
            err << "mstudio connect: this user has no home directory to keep a client's configuration in\n";
            return 1;
        }
        file = codex_home ? os::fs::from_utf8(*codex_home) / "config.toml" : *home / os::fs::from_utf8(client->user);
    }
    // The command that starts this program again, `mcp` after it: the bare name where PATH finds this very program.
    std::vector<std::string> command = os::env::self_command();
    if (command.empty()) command.push_back("mstudio");
    if (command.size() == 1)
        if (const auto found = os::env::find_executable("mstudio")) {
            std::error_code ignored;
            if (std::filesystem::equivalent(*found, os::fs::from_utf8(command.front()), ignored)) command.front() = "mstudio";
        }
    command.push_back("mcp");
    const bool remove = arguments.flag("remove");

    const std::string before = std::filesystem::exists(file) ? os::fs::read(file).value_or("") : std::string();
    bool had = false;
    std::string after;
    if (client->toml) {
        after = toml_with(before, name, command, !remove, had);
    } else {
        Value root = Value::Map{};
        if (!before.empty()) {
            auto parsed = omui::parse_json(before);
            if (!parsed || !parsed->map()) {
                err << std::format("mstudio connect: {} is not a JSON object ({}): mend it or name another directory\n", os::fs::utf8(file),
                                   parsed ? std::string("another kind of value") : parsed.error().text());
                return 1;
            }
            root = std::move(*parsed);
        }
        Value servers = root.get("mcpServers") ? *root.get("mcpServers") : Value(Value::Map{});
        if (!servers.map()) {
            err << std::format("mstudio connect: {}'s `mcpServers` is not an object\n", os::fs::utf8(file));
            return 1;
        }
        had = servers.get(name) != nullptr;
        std::erase_if(*servers.map(), [&](const auto& member) { return member.first == name; });
        if (!remove) {
            Value::List args;
            for (std::size_t index = 1; index < command.size(); ++index) args.emplace_back(command[index]);
            servers.set(name, Value{}.set("command", command.front()).set("args", std::move(args)));
        }
        root.set("mcpServers", std::move(servers));
        after = omui::indented_json(root) + "\n";
    }
    if (after != before) {
        std::error_code ignored;
        std::filesystem::create_directories(file.parent_path(), ignored);
        if (const auto written = os::fs::write(file, after); !written) {
            err << std::format("mstudio connect: cannot write {}: {}\n", os::fs::utf8(file), written.error().message());
            return 1;
        }
    }
    Value::List words;
    for (const std::string& word : command) words.emplace_back(word);
    Value undo = Value{}.set("op", "mstudio.connect").set("client", std::string(client->name)).set("scope", scope).set("name", name);
    if (arguments.value("file")) undo.set("file", os::fs::utf8(file));
    else if (scope == "project") undo.set("dir", os::fs::utf8(project));
    if (!remove) undo.set("remove", true);
    // What the client does next: Claude Code asks its person to approve a project's server once.
    const std::string next = remove ? std::string()
                             : client->name == "claude-code" ? std::string("Claude Code asks its person once to approve the project's server (`claude` here; `claude mcp list` shows it)")
                                                             : std::format("{} starts it when it next starts", client->name);
    out << Value{}
               .set("client", std::string(client->name))
               .set("scope", scope)
               .set("file", os::fs::utf8(file))
               .set("server", name)
               .set("command", Value(std::move(words)))
               .set(remove ? "removed" : "replaced", had)
               .set("next", next)
               .set("undo", remove && !had ? Value() : std::move(undo))
               .json()
        << '\n';
    return 0;
}

}  // namespace mstudio::cli
