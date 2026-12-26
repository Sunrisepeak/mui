// openmui.cli — the commands of `omui`, as functions over parsed arguments,
// so tests run them without a process. Each writes its output (envelope
// records as JSON lines, or tables) to `out` and answers the exit code,
// which for agent operations is the envelope's (0 done, 1 failed,
// 2 needs an answer, 3 not ready) — the openas convention.
export module omui.cli;

// The commands an agent may run through MCP (cli.ops.xdef.ts).
export import :catalog;

import std;
import mlibs.project;
export import :omui_profile;  // omui's profiles as data (omui.profile.xdef.ts)
export import meng.agent;
import omui.core;
import omui.viewdoc;

export namespace omui::cli {

// This release's version (omui.cli's package version): the player the tool ships beside it is the same release's
// (`omui-player --version`), and a project whose player is this version runs through it (E2).
inline constexpr std::string_view release_version = "0.1.0";
// Whether a project's mcpp.toml names this release's player (`omui.entry.player = "0.1.0"`): it runs through the
// player the tool ships, with nothing built. A path (a checkout), another version, or none: no.
[[nodiscard]] bool names_shipped_player(std::string_view manifest);
// Whether a project's mcpp.toml declares the runtime it runs on as data ([package.metadata.openmui.runtime], E3b):
// with this release's player named too, `omui run` starts it as a user's machine does, through omui-launch.
[[nodiscard]] bool declares_runtime(std::string_view manifest);
// The snapshot of a manifest that omui-launch reads an application's declaration from (`mcpp.toml.json`, the form a
// page carries too): the mcpp.toml as JSON, or why it cannot be read.
[[nodiscard]] std::expected<std::string, std::string> manifest_snapshot(std::string_view manifest);
// That snapshot written beside `directory`'s mcpp.toml (left as it is when it says the same), or why not. `omui run`
// writes it before the launcher reads it, `omui package` with what it packs.
[[nodiscard]] std::expected<void, std::string> write_snapshot(const std::filesystem::path& directory);

// What an operation run by a command line wrote, as its answer: each record a data record, anything else its text;
// refused where it did not end with 0 (2: the request's; another: the operation's), with `exit_code`.
void answer_written(meng::agent::Answer& answer, std::string_view op, int code, const std::string& out, const std::string& err, int exit_code);
// The value of `option` among `words`, both taken out of them; none where it is not there.
[[nodiscard]] std::optional<std::string> take_option(std::vector<std::string>& words, std::string_view option);

// Runs a command line (argv[0] included); writes to `out` and `err`.
int run(std::span<const std::string> argv, std::ostream& out, std::ostream& err);

// A running application reached — omui agent: its endpoint; omui page: the bridge to the paired page — a request
// sent and its records taken, waiting at most `limit`.
using Transport = std::function<std::vector<Value>(const Value& request, std::chrono::milliseconds limit)>;
// A catalog of an application's verbs that a tool above omui carries (Meng Studio's design.*, D-294): the command line
// types its operations by it (`mstudio agent`), and the MCP server lists them as tools (`mstudio mcp`). omui itself
// carries only the protocol's catalogs.
struct Verbs {
    std::string_view                              name;  // the subject's: "design"
    std::span<const meng::agent::control::CatalogEntry> operations;
    meng::agent::control::Guide                         guide;
    std::string_view                              listing;  // its <product>.ops.json
};
// `omui agent <op> <app> …` (the app taken out) and `omui page <op> …` (running.cpp): the operation's words through the
// tool kernel's command line over the protocol's catalogs (ui.*, generate.*, task.*) and those `more` carries; `--out
// FILE` keeps a picture, its vectors or a trace the answer carries in that file. An operation of none of these catalogs
// with a dot in its name (`site.describe`, `world.observe` — a subject the application holds beside its interface) and
// `subjects` go to the application as the request the words make, and its own session answers; refused as no operation
// of its while the application says it has a verb of that name (a designer's `design.*`), it goes again as that verb's
// `invoke`, its arguments by name. The exit code is the
// answer's.
int operate_running(std::vector<std::string> words, const Transport& send, std::ostream& out, std::ostream& err, std::span<const Verbs> more = {});
// `omui agent …` (agent.cpp): an application by its endpoint's name (in `dir`, else the per-user directory), with the
// catalogs `more` carries beside the protocol's — what `mstudio agent` runs with its designer's.
int agent(std::vector<std::string> words, const std::optional<std::string>& dir, std::ostream& out, std::ostream& err, std::span<const Verbs> more = {});
// What a program with that command carries of a running application (G3): the protocol's catalogs and those `more`
// carries, each a subject its session describes and finds (SessionOptions::carried), sent through
// `<program> agent <operation> <app>`.
class Reached {
public:
    explicit Reached(std::string_view program, std::span<const Verbs> more = {});
    [[nodiscard]] std::vector<meng::agent::Carried> carried() const;

private:
    std::vector<std::unique_ptr<meng::agent::CatalogSubject>> subjects_;
    std::string                                                through_;
};
// `omui mcp` (agent.cpp): the MCP server on this process's standard streams, until they end, with the verbs `more`
// carries listed as tools beside the protocol's — what `mstudio mcp` runs with its designer's.
int serve_mcp(const meng::agent::Arguments& a, std::ostream& err, std::span<const Verbs> more = {});
// `call`: one request of the protocol's as it is (the first word, a JSON object), or why the words make none.
int call(std::vector<std::string> words, std::string_view self, const Transport& send, std::ostream& out, std::ostream& err);
// The records an application answered, a line each as it sent them (without `re`); the result's exit code.
int print_records(std::vector<Value> records, std::ostream& out);

// A bridge (omui connect, agent connect §4) run until `stop`: the pairing
// code, who the agent is, the origin it serves (empty: any), the port
// (0: the first free of 47110–47113; any_port: one the system chooses) and
// where its bridge.json goes (the per-user directory unless given). `ready`
// hears the port once it listens; answers it when stopped. `paired` hears the
// page (its address, its application) each time one pairs with the code.
struct BridgeStart {
    std::string                          code, name, origin;
    std::uint16_t                        port = 0;
    bool                                 any_port = false;
    std::optional<std::filesystem::path> dir;
    std::function<void(std::string_view page, std::string_view app)> paired;
};
std::expected<std::uint16_t, std::string> run_bridge(const BridgeStart& start, std::stop_token stop, const std::function<void(std::uint16_t)>& ready);


// A command of the command line, run for an agent (MCP's omui_* tools, the
// omui-cli listing): its exit code and what it wrote, its tools' output
// caught (standard output is the protocol's).
[[nodiscard]] Value run_for_agent(std::string_view command, const Value& args);
}  // namespace omui::cli

// The document commands (documents.cpp), for run().
namespace omui::cli {

// A diagnostic and the file it is about: what `omui check` prints, whichever check found it.
struct Found {
    std::string                   file;
    omui::viewdoc::Diagnostic     diagnostic;
};
// The view documents' diagnostics (component documents defined first); nothing when one cannot be read.
[[nodiscard]] std::optional<std::vector<Found>> check_documents(const std::vector<std::string>& files, std::ostream& err);
// Prints them (text, or a JSON record each), the count to `err`; 1 when one is an error.
int report(const std::vector<Found>& found, std::size_t files, bool json, std::ostream& out, std::ostream& err);
// `omui check` with no files: the project here (typecheck.cpp).
int check_project(bool json, bool portable, std::ostream& out, std::ostream& err);
// omui.api: the project's API (typecheck.cpp), also written as llms.txt to `llms` when given.
int api(const std::optional<std::string>& llms, std::ostream& out, std::ostream& err);
// omui.fmt and omui.schema: view documents in the canonical format; their JSON Schema.
int fmt(const meng::agent::Arguments& a, std::ostream& out, std::ostream& err);
int schema(const meng::agent::Arguments& a, std::ostream& out, std::ostream& err);
// The official components, registered once (documents and views use them).
void register_components();

// omui connect and omui page (page.cpp, agent connect §4): the bridge a page pairs with, and the paired page operated.
int connect(const meng::agent::Arguments& a, std::ostream& out, std::ostream& err);
int page(std::vector<std::string> words, std::optional<std::filesystem::path> dir, std::ostream& out, std::ostream& err);

// omui agent sweep and omui page sweep (sweep.cpp): every action of every
// operable node performed through `call` (one request, its records): under `root` (empty: all), as `actor`.
struct Sweeping {
    std::string root, actor = "agent:omui-sweep";
};
[[nodiscard]] Sweeping sweeping(std::span<const std::string> words);  // --root ID, --actor ACTOR
int sweep(const std::function<std::vector<Value>(const Value&)>& call, const Sweeping& how, std::ostream& out, std::ostream& err);



// The project's commands (project.cpp, D-150, RC3.9): a project over mcpp. Its catalog's operations (cli.ops.xdef.ts)
// are the subject `omui` — `omui build --release` is omui.build through the tool kernel's command line, and `omui mcp`
// serves them as tools; dev, run, connect and mcp hold a window or the terminal (`terminal`): a person's command line runs them.
// One of the catalog's operations (omui.build …), its records to `out` and what went wrong to `err`; the exit code.
int operation(std::string_view op, const meng::agent::Arguments& a, std::ostream& out, std::ostream& err);
// omui's profiles over the tool kernel's project model (profiles.cpp): general, workspace, app, extension.
std::vector<mlibs::project::Profile> profiles();
export class Project final : public meng::agent::Subject {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "omui"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "omui.cli@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return ops::catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override { return ops::listing; }
    [[nodiscard]] std::uint64_t state_hash() const override { return 0; }  // its state is the project's files
    void operate(std::string_view op, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    // The command line's own streams: what holds the terminal writes there as it goes (none: this process's).
    std::ostream* live_out = nullptr;
    std::ostream* live_errors = nullptr;
};

}  // namespace omui::cli

namespace omui::cli {

// While an agent runs a command (run_for_agent), the tools it starts write to
// what the command writes, not to this process's terminal.
bool& tools_caught();

}  // namespace omui::cli
