// mstudio:host — the plugin host (the design 2026-12-20 §9.3, §10, the plan's S3): plugins found, enabled and
// activated by events — a kind of data opened, an operation asked, a domain declared — and deactivated; built-in
// plugins made by their code, script plugins evaluated in a context of their own (mstudio:script) and served as a
// subject whose operations are their catalog's, service plugins a program each (mstudio:service), served the same. Plugins never call each other: they work together through
// operations and what they observe; their requirements are declared and ordered here, a cycle refused.
//
// A script plugin serves only what its catalog declares and its code defines, each operation's effect within the
// effects its manifest declares: a plugin cannot do more than it says — nor more than its author may (an operation
// beyond its author's level is refused, saying so). What it asks of the workbench goes through the host's
// `request`, decided like any other request. What its operations change they say (`undo`, `changed`: the session's
// book of changes and its `undo`); its state (`state(save, restore)`) is its sources and is kept across a reload;
// a domain's design (`design({children, properties})`) is read as any designed subject's (meng.agent.design@1).
export module mstudio:host;

import std;
import mlibs.json;
import openas;
import meng.agent;
import :plugin;
import :script;
import :service;

export namespace mstudio {

// A built-in plugin as code: the subjects it serves while it is active.
class Plugin {
public:
    virtual ~Plugin() = default;
    [[nodiscard]] virtual std::vector<meng::agent::Subject*> subjects() { return {}; }
    // Whether an answer one of its subjects gave `later` is still owed (another program's work): the window then pumps
    // every frame, as it does for a service.
    [[nodiscard]] virtual bool owes() const { return false; }
};
using Builtin = std::function<std::unique_ptr<Plugin>(const Manifest&)>;

enum class PluginState : std::uint8_t {
    found,     // read, not enabled
    enabled,   // enabled, waiting for what activates it
    active,    // serving
    refused,   // cannot be enabled here: `why` says, with the way out
    failed,    // its activation failed: `why` says
};
[[nodiscard]] std::string_view state_name(PluginState state) noexcept;

// What a plugin used while active (the design 2026-12-20 §13.7): the requests its subjects answered, those that
// ended with an error, the time their code ran (in all, and the longest; an answer given at a later safe point counts
// the time to its return), and the memory its script's runtime holds (counted when the usage is read; a built-in's is
// the program's: 0).
struct PluginUsage {
    std::uint64_t calls = 0, failures = 0;
    double seconds = 0, longest = 0;
    std::size_t memory = 0;
};

// A service plugin's program now: its state, its process (0: none), how often it ended since it was started by hand and
// why the last time, and how this system holds its bounds.
struct ServiceNow {
    ServiceState state = ServiceState::stopped;
    bool met = false;  // it said which subject it serves
    std::uint64_t process = 0;
    std::size_t ends = 0;
    std::string last;
    ServiceBounds bounds;
};

struct PluginEntry {
    Manifest manifest;
    std::filesystem::path directory;  // where it was found (empty: built in)
    PluginState state = PluginState::found;
    std::string why;            // refused or failed: why, and the way out
    std::uint64_t code = 0;     // a hash of what it is: its manifest, its entry and its catalogs as found
    bool builtin = false;
    PluginUsage usage;
    std::optional<ServiceNow> service;  // a service plugin's, while it is active
    // Who last changed it through its design (a dev session's attributed actor, as openas writes one): its author
    // from then on, whatever its manifest's file says (the design 2026-12-20 §13.8). Empty: its manifest's `author`.
    std::string edited_by;
    [[nodiscard]] const std::string& author() const noexcept { return edited_by.empty() ? manifest.author : edited_by; }
};

struct HostOptions {
    int workbench_major = mstudio::workbench_major;
    // How a request a script plugin makes unasked is answered (`answer_plugin`): the manifest it is given declares the
    // most it may do then. None: every such request is answered refused.
    std::function<std::string(const Manifest& plugin, std::string_view request)> request;
    ScriptLimits limits;
    // A service plugin's bounds, within which its own budget lies, and the directory it runs in (the project's; empty:
    // this program's).
    ServiceLimits service_limits;
    std::filesystem::path project;
    // What this user agreed to run (D-455): the file it is kept in, in their own directory (`user_agreements`); empty:
    // kept for this run alone. With a file, a service whose code is another than agreed to does not start.
    std::filesystem::path agreements;
    // Where the plugins the tool ships are laid: those need no agreement, as built-in ones need none.
    std::filesystem::path shipped;
    // What happened to a plugin — "enabled", "activated", "deactivated", "disabled", "refused", "failed", "reloaded" —
    // for the book of facts. The host logs each under `studio.plugin.<name>` itself, and what it found under
    // `studio.host`; each call of a plugin's operation is a trace span in the category `studio.plugin`.
    std::function<void(std::string_view what, const PluginEntry& plugin)> told;
    // The most a plugin's author (its manifest's `author`) may do without asking: an operation of the plugin whose
    // effect is beyond it is refused, with the reason and the ways out. None: the effects its manifest declares alone
    // bound it. The workbench gives its agents' levels here (Workbench::govern).
    std::function<openas::Cap(const openas::Actor& author)> author_cap;
};

// What a request a plugin makes unasked is answered with (`HostOptions::request`; its start, a facet of its design —
// what it asks while it answers somebody's request is that somebody's, `meng::agent::Request::delegate`): asked of these
// subjects as `program:<plugin>`, within its declared effects, nothing a person must answer for, never as a person or as
// its manifest's `author`; its answer waited for a moment where it comes later: `{"data":…}`, or
// `{"error":{"code","text"}}`. `books`: the workbench's — its access, levels, claims, changes and record (none: every
// declared operation runs).
[[nodiscard]] std::string answer_plugin(const Manifest& plugin, std::string_view request, std::vector<meng::agent::Subject*> subjects,
                                        meng::agent::SessionOptions books = {});

// The file this user's agreements to run plugins are kept in, in their configuration directory (empty: they have none).
[[nodiscard]] std::filesystem::path user_agreements();
// Kept in `file` from now on (empty: the configuration directory again): a program that keeps them elsewhere, a test.
void user_agreements_at(std::filesystem::path file);

class PluginHost {
public:
    explicit PluginHost(HostOptions options = {});
    ~PluginHost();
    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;

    // A built-in plugin: its manifest, and how it is made when it is activated.
    void add_builtin(Manifest manifest, Builtin make);
    // The plugins of a directory: each a directory of its own holding `<name>.plugin.xdef.ts` (or its snapshot, `.json`).
    // What could not be read is said, each problem where it is; a name found twice is said.
    std::vector<mlibs::json::Problem> discover(const std::filesystem::path& directory);
    // The plugin in this directory (its manifest inside it): its name, or what could not be read.
    std::expected<std::string, std::vector<mlibs::json::Problem>> discover_plugin(const std::filesystem::path& directory);

    // Enabled: checked against this host (its workbench interface) and its requirements; activated at once when nothing
    // in particular activates it. Error: why it is refused, and the way out.
    std::expected<void, std::string> enable(std::string_view name);
    // Disabled, and those that require it with it.
    std::expected<void, std::string> disable(std::string_view name);
    // Activated now (its requirements first).
    std::expected<void, std::string> activate(std::string_view name);
    void deactivate(std::string_view name);
    // Read again from where it was found and activated again if it was active: a script's change is served at once,
    // its state (`state(save, restore)`) kept. Error: why it could not be — read, activated, or its state taken back.
    std::expected<void, std::string> reload(std::string_view name);
    // Whether what it was found as (its manifest, its entry and its catalogs; its own files beside them) changed since.
    [[nodiscard]] bool changed(std::string_view name) const;
    // Whether this user agreed to run it (D-455): built in, shipped, or its code as it is now (a sha-256 of its manifest
    // and every file of its directory) recorded under its name. What a project lists is no agreement.
    [[nodiscard]] bool agreed(std::string_view name) const;
    // Records its code as it is now: enabling or installing it here is the agreement. Error: it cannot be written.
    std::expected<void, std::string> agree(std::string_view name);
    // No agreement is made through this host from now on (`agree` errors): a program that plays what others did.
    void agrees_to_nothing() noexcept;
    // The project's directory (HostOptions::project).
    [[nodiscard]] const std::filesystem::path& project() const noexcept;
    // Its authors' bound, given after the host was made (the workbench's, once it governs).
    void bound_authors(std::function<openas::Cap(const openas::Actor& author)> cap);
    // Who changed a plugin through its design (its design subject's edits): its author from now on.
    void edited(std::string_view name, const openas::Actor& by);
    // Told, beside HostOptions::told, what happened to a plugin ("activated", "reloaded" …): what shows a plugin's
    // view reads it again. Kept for the host's life.
    void on_change(std::function<void(std::string_view what, const PluginEntry& plugin)> told);

    // Events: the enabled plugins each activates, by name.
    std::vector<std::string> opened(std::string_view kind);
    std::vector<std::string> asked(std::string_view operation);
    std::vector<std::string> declared(std::string_view domain);
    // The project at `root` opened (WB3): each domain it declares — `[package.metadata.openmui] domains` in its manifest
    // and its members', mlibs.project's `domains_of` — activates the enabled plugins that serve it (`declared`). The
    // plugins activated, each once; error: its manifest does not read.
    std::expected<std::vector<std::string>, std::string> open_project(const std::filesystem::path& root);

    [[nodiscard]] std::vector<const PluginEntry*> plugins() const;
    [[nodiscard]] const PluginEntry* find(std::string_view name) const;
    // The enabled plugins in the order their requirements put them.
    [[nodiscard]] std::vector<std::string> order() const;
    // What a service plugin's program is started with. Error: it is none, or its program is not there.
    [[nodiscard]] std::expected<ServiceLaunch, std::string> launch_of(std::string_view name) const;
    // At the owner's safe point: built-in subjects polled; the services' answers read, those whose program ended started
    // again or given up; a script's state that has come to rest kept with the project (`<project>/.mstudio/state/<plugin>.json`: what a
    // plugin was asked to remember is there when the project is opened again). Whether an answer is awaited, of a
    // service or of a built-in plugin that owes one: poll again soon.
    bool poll();
    // Every script's state kept now; how many are not (one that could not be written, one that changed a moment ago).
    void save();
    [[nodiscard]] std::size_t unsaved() const;
    // The subjects of the active plugins.
    [[nodiscard]] std::vector<meng::agent::Subject*> subjects();
    // One plugin's, while it is active (none otherwise). A built-in plugin's are made again each time it activates
    // and gone once it stops: what keeps them keeps the plugin's name and asks again after a change.
    [[nodiscard]] std::vector<meng::agent::Subject*> subjects(std::string_view plugin);
    // The editor types the enabled plugins contribute (`<id>`), in their order.
    [[nodiscard]] std::vector<std::string> editors() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
