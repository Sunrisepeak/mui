// mstudio.cli — Meng Studio's command line, `mstudio` (D-294): Live Design's commands over omui's. The design's
// history carried into git or made a film; a running application's design.* verbs typed by the designer's catalog
// (`mstudio agent`, omui's agent command with it); an MCP server that adds the designer's verbs as design_* tools to
// omui's (`mstudio mcp`). Its project operations are its catalog's (mstudio.ops.xdef.ts), the subject `mstudio`
// behind the tool kernel; `meng studio …` is the same command (it offers itself to meng, D-313).
export module mstudio.cli;

export import :catalog;  // its commands (mstudio.ops.xdef.ts)
import omui.cli;
import openas;
import std;
import mstudio.plugin.cts;
import mstudio.editors;  // a project another shares, followed (joining)
import mstudio.project;  // the domains a workbench opens
export import mstudio.project.works;  // what plays recorded work beside a window
import mlibs.rhi;
import meng.video.tool;
export import meng.agent;

export namespace mstudio::cli {

// Runs a command line (argv[0] included); writes to `out` and `err`; its exit code.
int run(std::span<const std::string> argv, std::ostream& out, std::ostream& err);

// The built-in plugins a project's workbench holds (open.cpp), each made over a project's directory: hanim's documents,
// timelines and machines (`hanim.documents`), its canvas behaviours (`omui.behaviors`), its worlds (`meng.world`), its
// material lab (`meng.matter.lab`), the assets (`mstudio.assets`), the vector operations. What `plugin check` holds beside a plugin that requires one, over
// the plugin's fixtures.
[[nodiscard]] std::vector<plugin::cts::Provided> project_plugins();

// What `mstudio render` and `mstudio check` draw a film's sources with: the engine's (meng.cli's `animation` and `view`) and
// Meng Studio's `work`, a stretch of recorded work (work/commands.cpp) — for a program of its own that makes films.
[[nodiscard]] meng::video::tool::Sources film_sources();

// The designer's catalog as omui's command line and MCP server carry a catalog of verbs from above (design.*).
[[nodiscard]] std::span<const omui::cli::Verbs> designer_verbs() noexcept;

// The project's Live Design commands (design sync, design film, mcp) as the subject `mstudio`.
class Studio final : public meng::agent::Subject {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "mstudio"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.cli@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return ops::catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return ops::guide; }
    [[nodiscard]] std::string_view listing() const noexcept override { return ops::listing; }
    void operate(std::string_view op, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    // The command line's own streams: what holds the terminal writes there as it goes (none: this process's).
    std::ostream* live_out = nullptr;
    std::ostream* live_errors = nullptr;
    // The program this is, as it is started again to play recorded work beside a window (`mstudio serve`).
    std::filesystem::path program;

private:
    std::shared_ptr<void> played_;  // of recorded work, what a moment asked next is gone on to from (work/commands.cpp)
};

}  // namespace mstudio::cli

namespace mstudio::cli {

// mstudio new | check | render (project.cpp): a project's first files in the standard layout; its rules and every entry
// read; an entry made into what it is (a film, an animation).
// Whether a project may be called so: lowercase words of letters and digits, `-` between.
bool project_name(std::string_view name);
// The files of a kind of project (templates/) written into a directory, what is there already left as it is: their paths
// in it. Error: which could not be.
std::expected<std::vector<std::string>, std::string> write_project(const std::filesystem::path& directory, std::string_view kind, std::string_view name);
int project_new(const meng::agent::Arguments& arguments, const openas::Actor& actor, std::ostream& out, std::ostream& err);
int project_check(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
// What the manifest of the project at `dir` lacks for its code to be read: the entry to write into it (empty: nothing).
[[nodiscard]] std::string missing_entry(const std::filesystem::path& dir);
int project_render(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
// mstudio design sync (design.cpp): Live Design's history (.omui/design) carried into git as design/<branch>.
int design_sync(const std::filesystem::path& app, bool json, std::ostream& out, std::ostream& err);
// mstudio open (open.cpp): the workbench's window on a project's directory, until it closes.
int open_workbench(const meng::agent::Arguments& arguments, const std::filesystem::path& program, std::ostream& out, std::ostream& err);
// The domains a workbench here opens (open.cpp).
// `draws_on`: `animation`'s. `played`: `works`' (none: its records are read, none is cut or filmed).
[[nodiscard]] std::vector<mstudio::Domain> domains(std::function<mlibs::rhi::Device*()> draws_on = {}, mstudio::work::Processes played = {});
// A film's source `work` (work/commands.cpp): a record, a list or a cut, drawn as `mstudio work film` draws it.
[[nodiscard]] meng::video::tool::Source work_source();
// mstudio work list | cut | still | film (work/commands.cpp): a session's record, or a list of requests, played again in
// the workbench on a copy of its project: its first cut, a moment of a cut, the whole as a film.
int work_list(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
int work_cut(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
int work_still(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err, std::shared_ptr<void>& kept);
int work_film(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
// The application in `app` run by its development player (cli.cpp), with the designer, `player_args` after the
// launch's own (`--design-film DIR --film-replay FILE`): its exit code, a record of it on `out`.
int run_player(const std::filesystem::path& app, std::vector<std::string> player_args, std::ostream& out, std::ostream& err);
// mstudio plugin new | check | dev (plugin.cpp): a plugin's first files; the suite on a plugin's directory, a record a
// case; the plugin served at an endpoint while it is written, reloaded on a change of its files, its state kept.
// An agent that runs `plugin new` is the plugin's author, whatever `--author` says (the design 2026-12-20 §13.8).
int plugin_new(const meng::agent::Arguments& arguments, const openas::Actor& actor, std::ostream& out, std::ostream& err);
int plugin_check(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
// mstudio plugin index | list (catalogue.cpp): a directory's bundles as a catalogue (plugins@1), and what one has. The
// text in it is its publishers': it is answered as content (openas §6.8). `find_in` is where `install --from` reads a
// plugin's bundle: beside the catalogue, the bytes and the publisher it says.
int plugin_index(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
int plugin_list(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
struct Listed {
    std::filesystem::path bundle;
    std::string publisher, hash;  // as hex; `hash`, the file's SHA-256
};
[[nodiscard]] std::expected<Listed, std::string> find_in(const std::filesystem::path& catalogue, std::string_view name);
int plugin_dev(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
// mstudio connect (connect.cpp): an agent client's configuration given `mstudio mcp` as a server, beside its others.
int connect(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
// mstudio pack | install (bundle.cpp): a plugin or a project's assets as a signed bundle; a bundle checked, a plugin held
// to the suite before it is placed and enabled. The plugins a project installed and enabled, which `open` enables.
int pack(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
int install(const meng::agent::Arguments& arguments, const openas::Actor& actor, std::ostream& out, std::ostream& err);
std::vector<std::string> installed_plugins(const std::filesystem::path& project);
// mstudio join | relay, open --share (remote.cpp; CO1): a participant without a window, a relay carrying ciphertext, and
// the window made the workspace's authority (listening at `listen`, reached at `address`).
int join(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
int relay(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);
[[nodiscard]] std::expected<meng::agent::remote::AuthorityOptions, std::string> sharing(std::string_view listen, std::string_view address, std::string_view tls, std::ostream& err);
// open --join: the invitation in a file, its code and who joins on it.
[[nodiscard]] std::expected<editors::Following::Options, std::string> joining(const meng::agent::Arguments& arguments, std::ostream& err);
}  // namespace mstudio::cli
