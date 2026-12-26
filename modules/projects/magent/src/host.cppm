// meng.agent:host — the tool kernel's entries (T0, RC3.8, D-203): one session, reached the same way from a
// command line, from an MCP client and over the agent protocol itself.
//
// Every entry makes the same request and sends it to the same session, so an operation decides, runs, records
// and answers the same whichever way it was asked: the command line `world.observe --budget 400` is the request
// {"op":"world.observe","budget":400}; MCP's tools/call of `world_observe` with {"budget":400} is that request too.
// What an entry adds is only its framing — records printed a line each and the result's exit code; or JSON-RPC
// 2.0, one message a line, each tool's schema the catalog's own (`<product>.ops.json`'s `tools`).
//
//   tool subjects                          who is here (as the protocol's `subjects`)
//   tool describe world                    a subject briefly; `describe world.act` one operation whole
//   tool find "set something on fire"      what answers an intent
//   tool world.act --at '[3,4]' --name fire
//   tool --request '{"op":"world.act","at":[3,4]}'
// Declared here for every consumer; implemented in src/host/, which the feature `host` compiles (with mcpplibs.cmdline).
export module meng.agent:host;

import std;
import :endpoint;
import :envelope;

export namespace meng::agent {

// The request a command line's arguments make: an operation's name and its arguments as `--name value` (a value
// that reads as JSON is that value — a number, true, an array; else it is text; `--name` alone is true; a name given
// again gathers its values into an array: `--at 0 --at 1` is "at":[0,1]; the words after a bare `--` are `rest`, a
// list passed on as it is), or one
// request whole after `--request`. The session's own: `subjects`, `describe <subject or operation>`, `find <words>`,
// `log`. Why the arguments make none, else.
[[nodiscard]] std::expected<std::string, std::string> request_from(std::span<const std::string_view> arguments);

// A request's answer, whole: its records as sent, and the result's exit code.
struct Answered {
    std::vector<std::string> records;
    int                      exit_code = 0;
    bool                     finished = false;  // a result came (else the session did not answer in time)
};
// A request sent and its answer taken: the session pumped until the result comes, for at most `wait`.
[[nodiscard]] Answered answer_to(Session& session, std::string_view request, std::chrono::milliseconds wait = std::chrono::seconds(30));

// The command line's entry: the request the arguments make — an operation's words without names are its
// parameters in its catalog's order, the ones it needs first (`document.check rise.json` is --file rise.json) — sent; its records printed one a line on `out`; the
// result's exit code returned (2: the arguments make no request, said on `errors` with the way to write one).
// A command a program has beside its catalogs' operations (`omui agent`, `meng hanim`): its name, a line for the
// help, and what it runs with the words after its name.
struct Mount {
    std::string name, summary;
    std::function<int(std::span<const std::string_view>, std::ostream&, std::ostream&)> run;
};
// How a program's command line names its operations: `product` ("omui") lets a name without a dot be the
// product's own (`omui new app` is omui.new), as a person types it; the whole name works as well, and so do its
// parts as words (`omui tools install` is omui.tools.install). `mounts` are its commands beside the catalogs';
// `version`, what --version says; `about`, the help's first line (empty: the first subject's guide); `program`, how the
// command is typed, in every line a reader may copy (empty: the product).
//
// The command tree is mcpplibs.cmdline's, made from the catalogs (D-324): each operation a command at its dotted
// name's path, the session's own words and the mounts beside them. `--help` alone is the tree's help; `--version`;
// `--agent-skill-doc` after a command (or alone) is an agent's sheet of it — at the root what the program is, its
// tasks with their command lines and its commands, an index that says where each is told whole; at an operation its
// parameters, examples and what follows — all from the catalogs. An operation's `--help` is it described whole, as records. A carried subject's operations
// (SessionOptions::carried) are not in the tree: the sheet gives its tasks and names under the command that reaches
// them. `--agent-skill-check` alone checks the tree and the sheets against each other by cmdline's own check
// (`agent_skills::check`: every command has a sheet, every command line in a sheet parses by the tree), a line a
// problem, exit 1 when there are any — what a program's test runs.
struct CommandLine {
    std::string product;
    std::string version;
    std::string about;
    std::string program;
    std::vector<Mount> mounts;
};
int command_line(Session& session, std::span<const std::string_view> arguments, std::ostream& out, std::ostream& errors, const CommandLine& how = {});

// A request read as a command's arguments: what a command written once for a command line reads to run behind
// these entries — its named values, every value a name was given, a switch, and the values it took in a row
// (`row`: the parameter a command line gives without names, as effect.check's `files`).
class Arguments {
public:
    explicit Arguments(const Request& request, std::string_view row = {});
    [[nodiscard]] std::optional<std::string> value(std::string_view name) const;  // as text (a number as written)
    [[nodiscard]] std::vector<std::string> values(std::string_view name) const;   // an array's, or the one
    [[nodiscard]] bool flag(std::string_view name) const;                         // given true
    [[nodiscard]] std::span<const std::string> positionals() const noexcept { return positionals_; }
    [[nodiscard]] std::string positional(std::size_t at) const { return at < positionals_.size() ? positionals_[at] : std::string(); }

private:
    const Request&           request_;
    std::vector<std::string> positionals_;
};

// What an MCP client is told the server is.
struct McpServer {
    std::string name = "meng-agent", version = "0.1.0";
    std::string instructions;  // empty: how to begin (subjects, describe, find), the session's own
};
// An operation's name as an MCP tool's (letters, digits, `_` and `-`: `world.act` → `world_act`).
[[nodiscard]] std::string tool_name(std::string_view operation);
// One JSON-RPC message (a line) answered: initialize, ping, tools/list (each operation of the session's subjects
// a tool, with its catalog's schema, and the session's own four: subjects, describe, find, log), tools/call (its
// request sent to the session; its data the result's content, an error or a failed result `isError`). Empty for a
// notification.
[[nodiscard]] std::string mcp_reply(Session& session, std::string_view message, const McpServer& server = {});
// The MCP entry over a stream (stdio): every line answered until the input ends; 0.
int serve_mcp(Session& session, std::istream& in, std::ostream& out, const McpServer& server = {});

}  // namespace meng::agent
