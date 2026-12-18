// openmui.mcp — an MCP server for any running openmui application.
//
// The Model Context Protocol (2025-06-18) over a transport of JSON-RPC 2.0
// messages, one a line (stdio). The server offers tools an agent calls:
//
//   ui_apps      the applications running (their agent endpoints)
//   ui_snapshot  an application's semantic tree, as an outline
//   ui_find      nodes by role, name, state, place
//   ui_act       an action of a node (activate, toggle, set_value …)
//   ui_invoke    an application verb (notes.new …)
//   ui_wait      until nodes appear, go, or the interface settles
//   ui_capture   pixels of the window or a node (an image)
//
// Each speaks openmui.tree@0.1 to the application's endpoint (openmui.agent).
// An action the application marks irreversible or external needs an answer
// (S-1): the server asks the person — by an elicitation when the client can
// show one — and acts again only with their yes, the actor recorded as
// `agent:<client>;via=person:user`; a client without elicitation is told to
// ask the user. The agent never answers for the person.
//
// `--way` offers the same running application as other ways of operating one
// do (D-142, W4's control arms): only the interface differs, the outcome is
// checked on the application's state the same way (mstudio-devtools eval tasks).
export module omui.mcp;

import std;
import omui.core;
import omui.agent;

export namespace omui::mcp {

// The protocol versions served, newest first (a client asking for one of
// them gets it; otherwise the newest).
inline constexpr std::array<std::string_view, 3> protocol_versions{"2025-06-18", "2025-03-26", "2024-11-05"};

// How the application is offered.
//   semantic            the ui_* tools: the semantic tree, actions, verbs, previews, undo
//   accessibility_tree  what a browser agent's accessibility tree gives (Playwright MCP's
//                       snapshot): each node's ref, role, name, value, states and bounds,
//                       and a person's devices by ref or at coordinates, and the picture;
//                       no operations of the application
//   screenshot          what computer use gives: a picture, and a person's devices at
//                       coordinates
// Pictures are the protocol's `capture`, devices its `input` (decided as an agent's input
// is, openas §2.7), the tree its `snapshot` with what a platform tree lacks taken out.
enum class Way : std::uint8_t { semantic, accessibility_tree, screenshot };
// semantic, a11y-tree or screenshot.
[[nodiscard]] std::optional<Way> way_named(std::string_view name);

struct ServerOptions {
    Way                   way = Way::semantic;
    std::string           app;        // the application a call names none of ("": the one running)
    std::filesystem::path directory;  // where endpoints are (empty: agent::default_directory())
    // The actor's kind:name; the client's own name (initialize's clientInfo)
    // when empty: `agent:claude-code`.
    std::string           actor;
    std::chrono::milliseconds timeout{30'000};  // a request to an application
    // Every tool call and its outcome, as the server sees them (a log a
    // cockpit shows, or a test reads); called on the serving thread.
    std::function<void(const Value& entry)> journal;
    // Operation listings (`<product>.ops.json`, made by ops-gen from a
    // catalog, convergence plan §10.3) whose operations are applications'
    // verbs: each becomes a tool (cellular.paint → cellular_paint) with the
    // listing's schema and hints, invoking that verb.
    std::vector<Value> listings;
    // The command line's own commands (the omui-cli listing, cli.ops.xdef.ts)
    // as omui_* tools, run in this process by `run_command` (a command and its
    // arguments → {exit, out, err}); an irreversible one — it writes
    // something to keep — is put to the person first. Empty: none.
    Value commands;
    std::function<Value(std::string_view command, const Value& args)> run_command;
    // The listings of verbs a tool above omui carries (Meng Studio's design.*,
    // `mstudio mcp`; D-294) as tools too, under the same rules as generate.*:
    // they answer in an application that has them, and refuse elsewhere as any
    // verb an application lacks. omui itself carries only the protocol's.
    std::vector<Value> verbs;
    // Runtime generation's verbs (generate.*, omui.agent's generate catalog):
    // they answer where an application lets generated interface in (W5).
    bool generate = true;
    // Every tool on every turn. Not set (C7): the few most tasks use, and
    // find for the rest — found by a few words of intent (`q`), run by name —
    // since a long list costs each turn and a client defers it behind a
    // search step. Either way every tool answers when called by name.
    bool every_tool = false;
};

// A listing read and checked: an omui.ops listing of an application's verbs
// (not the protocol's own ui.* operations, which are the ui_* tools).
[[nodiscard]] std::expected<Value, std::string> read_listing(const std::filesystem::path& file);

// What carries the messages: one JSON-RPC message a line, either way.
class Transport {
public:
    virtual ~Transport() = default;
    // The next line; nothing at the end.
    [[nodiscard]] virtual std::optional<std::string> read() = 0;
    virtual void write(std::string_view line) = 0;
};

// This program's standard input and output (bytes: no line-end translation).
class StdioTransport final : public Transport {
public:
    [[nodiscard]] std::optional<std::string> read() override;
    void write(std::string_view line) override;

private:
    std::string buffer_;
    bool        ended_ = false;
};

class Server {
public:
    explicit Server(ServerOptions options = {});
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // Serves until the transport ends.
    void serve(Transport& transport);
    // One message: a request is answered, a notification taken, a response
    // matched to the request the server made.
    void handle(std::string_view line, Transport& transport);

    // tools/list's tools: name, title, description, input schema, hints —
    // the ui_* tools, then the listed operations'.
    [[nodiscard]] Value::List tools() const;
    // What tools/list answers: tools() without the listings' tools no running
    // application offers (a designer's in an application without its designer:
    // each tool listed is carried by every turn) — all of them while none runs.
    [[nodiscard]] Value::List offered_tools() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// The text an agent reads of semantic nodes (snapshot or find's): one line a
// node, indented under its parent — `id role "name" = value [states]
// {action, action (irreversible)}`.
[[nodiscard]] std::string outline(const Value::List& nodes);

}  // namespace omui::mcp
