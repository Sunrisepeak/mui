// mstudio:host — the plugin host (the design 2026-12-20 §9.3, §10, the plan's S3): plugins found, enabled and
// activated by events — a kind of data opened, an operation asked, a domain declared — and deactivated; built-in
// plugins made by their code, script plugins evaluated in a context of their own (mstudio:script) and served as a
// subject whose operations are their catalog's. Plugins never call each other: they work together through
// operations and what they observe; their requirements are declared and ordered here, a cycle refused.
//
// A script plugin serves only what its catalog declares and its code defines, each operation's effect within the
// effects its manifest declares: a plugin cannot do more than it says. What it asks of the workbench goes through
// the host's `request`, decided like any other request.
export module mstudio:host;

import std;
import meng.agent;
import :plugin;
import :script;

export namespace mstudio {

// A built-in plugin as code: the subjects it serves while it is active.
class Plugin {
public:
    virtual ~Plugin() = default;
    [[nodiscard]] virtual std::vector<meng::agent::Subject*> subjects() { return {}; }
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

struct PluginEntry {
    Manifest manifest;
    std::filesystem::path directory;  // where it was found (empty: built in)
    PluginState state = PluginState::found;
    std::string why;            // refused or failed: why, and the way out
    std::uint64_t code = 0;     // a hash of what it is: its manifest, its entry and its catalogs as found
    bool builtin = false;
    PluginUsage usage;
};

struct HostOptions {
    int workbench_major = mstudio::workbench_major;
    // How a script plugin's request is answered: the workbench's session for that plugin (as its author). None: every
    // request is answered refused.
    std::function<std::string(const Manifest& plugin, std::string_view request)> request;
    ScriptLimits limits;
    // What happened to a plugin — "enabled", "activated", "deactivated", "disabled", "refused", "failed", "reloaded" —
    // for the book of facts. The host logs each under `studio.plugin.<name>` itself, and what it found under
    // `studio.host`; each call of a plugin's operation is a trace span in the category `studio.plugin`.
    std::function<void(std::string_view what, const PluginEntry& plugin)> told;
};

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
    std::vector<Problem> discover(const std::filesystem::path& directory);

    // Enabled: checked against this host (its workbench interface) and its requirements; activated at once when nothing
    // in particular activates it. Error: why it is refused, and the way out.
    std::expected<void, std::string> enable(std::string_view name);
    // Disabled, and those that require it with it.
    std::expected<void, std::string> disable(std::string_view name);
    // Activated now (its requirements first).
    std::expected<void, std::string> activate(std::string_view name);
    void deactivate(std::string_view name);
    // Read again from where it was found and activated again if it was active: a script's change is served at once.
    std::expected<void, std::string> reload(std::string_view name);

    // Events: the enabled plugins each activates, by name.
    std::vector<std::string> opened(std::string_view kind);
    std::vector<std::string> asked(std::string_view operation);
    std::vector<std::string> declared(std::string_view domain);

    [[nodiscard]] std::vector<const PluginEntry*> plugins() const;
    [[nodiscard]] const PluginEntry* find(std::string_view name) const;
    // The enabled plugins in the order their requirements put them.
    [[nodiscard]] std::vector<std::string> order() const;
    // The subjects of the active plugins.
    [[nodiscard]] std::vector<meng::agent::Subject*> subjects();
    // The editor types the enabled plugins contribute (`<id>`), in their order.
    [[nodiscard]] std::vector<std::string> editors() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
