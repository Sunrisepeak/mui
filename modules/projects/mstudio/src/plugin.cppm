// mstudio:plugin — a plugin's manifest, the kind `plugin@1` (the design 2026-12-20 §9, D-331, D-332): what a plugin
// is, in which role and tier, what it contributes to the workbench and when it is activated, what it requires and
// the effects it may have. Declared in TypeScript and evaluated to its snapshot, which is what is read:
//
//     // timeline.plugin.xdef.ts
//     import { definePlugin } from "mstudio/define";
//     export default definePlugin({
//       name: "animation.timeline", version: "0.1.0", role: "view", tier: "script", base: "workbench@1",
//       contributes: { editors: [{ id: "timeline", opens: ["timeline"], view: "ui/timeline.ts" }] },
//       activation: { kinds: ["timeline"] }, requires: ["hanim.design@^0.1"], effects: ["read", "reversible"],
//     });
//
// A manifest is read whole and every problem said where it is (a JSON pointer, a line and column) with what is
// expected; a field the kind lacks is a problem naming the nearest one.
export module mstudio:plugin;

import std;
export import mlibs.json;  // the problems a reader answers with

export namespace mstudio {

// The base interface this host gives, and the protocol domains implement.
inline constexpr std::string_view workbench_interface = "workbench@1";
inline constexpr int workbench_major = 1;

// What is wrong, and where: a JSON pointer, its line and column in the file, the fix when there is one.
[[nodiscard]] // The problems as lines, each at its pointer (line, column).
std::string to_text(const std::vector<mlibs::json::Problem>& problems);

enum class Role : std::uint8_t { domain, view, service };   // a design service; an editor; a tool without a face
enum class Tier : std::uint8_t { builtin, script, service };  // C++ built in; TypeScript in a context of its own; a process
[[nodiscard]] std::string_view role_name(Role role) noexcept;
[[nodiscard]] std::string_view tier_name(Tier tier) noexcept;

struct Version {
    int major = 0, minor = 0, patch = 0;
    // Written out: GCC 16.1 crashes on a defaulted comparison here once an importer uses it.
    friend constexpr bool operator==(const Version& one, const Version& other) noexcept {
        return one.major == other.major && one.minor == other.minor && one.patch == other.patch;
    }
    friend constexpr bool operator<(const Version& one, const Version& other) noexcept {
        if (one.major != other.major) return one.major < other.major;
        if (one.minor != other.minor) return one.minor < other.minor;
        return one.patch < other.patch;
    }
    friend constexpr bool operator>=(const Version& one, const Version& other) noexcept { return !(one < other); }
};
[[nodiscard]] std::optional<Version> parse_version(std::string_view text);
[[nodiscard]] std::string version_text(const Version& version);
// Whether it is a plugin's name as a manifest writes one: words of lowercase letters, digits, '-' and '_', a '.'
// between — and so a directory's name, never a path (D-455).
[[nodiscard]] bool dotted_name(std::string_view name);

// Another plugin a plugin needs, and which of its versions: `name@^0.1` (the same major, at least this), `name@0.1.2`
// (that one), `name@*` (any).
struct Requirement {
    std::string name;
    std::string range;  // as written after '@'
    [[nodiscard]] bool admits(const Version& version) const;
};

struct EditorContribution {
    std::string id;
    std::vector<std::string> opens;  // the kinds of data it opens (`timeline`, `animation`, a facet's `design`)
    std::string view;                // its view: a module of the plugin (script) or a registered one (built in)
    // A designer's own interface (D-491): the window's areas while somebody is in it, a node of a layout (`split`, `area`)
    // whose `of: "@"` is what was entered. Empty: a tool of the canvas, entered by nobody.
    std::string layout;
};
struct PanelContribution {
    std::string id, view, place;  // place: left, right, bottom, or floating
};
struct CardContribution {
    std::string id, view;
};
struct WidgetContribution {
    std::string type, view;  // a property type of meng.agent.design@1 it shows instead of the generic one
};
// A bar for the window in place of the program's own (`contributes.bar`, a view document; the person's setting `window.bar`
// names the plugin whose bar it is). It is all the plugin's but the program's mark at its start, which stands over it, and
// on whose card is what no bar takes away: who may do what here, how it is stopped, what waits for the person, the usual
// bar again. These are the program's own items, a slot each, for a document that would rather place them than draw its own:
inline constexpr std::array<std::string_view, 5> bar_places{"people", "waiting", "level", "stop", "review"};
// What it is given to show, as `provided` signals: `room` {start, end} what is taken at its ends (the window's own buttons
// and corners, the mark); `status` all that `workbench.status` answers; `project` {title, kept, tone, shared}; `now` {who,
// name, number, words, mine, seconds}, `who` "" where nothing is news; `busy`; `steps` {back, again} what the person may
// take back and do again; `reviewing`; `keys` {find, save, undo, redo} as this system writes them. What its items do are
// verbs: `studio.find`, `studio.save`, `studio.undo`, `studio.redo`, `studio.open` {editor}.
inline constexpr std::array<std::string_view, 8> bar_given{"room", "status", "project", "now", "busy", "steps", "reviewing", "keys"};
// … and the lists of the status as models, a row each as it is there, for its loops.
inline constexpr std::array<std::string_view, 3> bar_models{"people", "plugins", "jobs"};

struct Setting {
    std::string name, type;  // a property type of meng.agent.design@1
    std::string value;       // its default, as JSON
};

struct Manifest {
    std::string name;
    std::string summary;  // what it is, a line a person reads
    Version version;
    Role role = Role::view;
    Tier tier = Tier::builtin;
    std::string base = std::string(workbench_interface);
    std::string design;                 // a domain: the protocol it implements; a view: the one whose facets it reads
    std::vector<std::string> catalogs;  // its operations' catalogs (<product>.ops.xdef.ts), from its directory
    std::string entry;                  // a script plugin's module (main.ts), a service's program ("bin/tables", or a name on PATH), from its directory
    std::vector<std::string> arguments; // a service's program's arguments
    std::vector<EditorContribution> editors;
    std::vector<PanelContribution> panels;
    std::vector<CardContribution> cards;
    std::vector<WidgetContribution> widgets;
    std::string bar;                                // the bar over the window: its view document (none: it has none)
    std::vector<std::string> importers, exporters;  // formats: "image/png", "font/otf"
    std::vector<Setting> settings;
    // How its own operations are shown while it is active (`contributes.acts`, D-436): a table of acts as JSON, its keys
    // operations of its catalogs or their families (`acts@1`'s entries); empty: none.
    std::string acts;
    // Its words in each language it speaks (`contributes.messages`, D-454): a language's tag, and each message by its key
    // below the plugin's name — `title` of `notes` is `tr('notes.title')` in its views, `editor.<id>` what the window
    // calls an editor of its. English has every key.
    std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>> messages;
    // When it is activated: a kind of data opened, an operation of these names asked (exact, `prefix.*`), a domain
    // a project declares. None of the three: when it is enabled.
    std::vector<std::string> kinds, operations, domains;
    std::vector<Requirement> requirements;  // its manifest's `requires`
    std::vector<std::string> effects;  // openas's: read, reversible, irreversible, external
    std::vector<std::string> services;
    // Who wrote it, as openas writes an actor (`agent:helper`, `person:ana`); empty: not said. An operation of the
    // plugin whose effect is beyond what its author may do is refused, saying so (the design 2026-12-20 §13.4, §20
    // item 15): a plugin an agent wrote does no more than that agent may.
    std::string author;
    // What one call of it may take (`budget: { time: "50ms", memory: "8MB" }`): its script's limits, and what
    // `mstudio plugin check` holds its calls to; a service's `memory` is its processes', its `processor` the processor
    // time one run of its program may use. Zero: the host's.
    std::chrono::milliseconds time_budget{0}, processor_budget{0};
    std::size_t memory_budget = 0;

    [[nodiscard]] bool has_face() const noexcept { return !editors.empty() || !panels.empty() || !cards.empty() || !widgets.empty() || !bar.empty(); }
};

// A manifest from its snapshot (`{"$format":"plugin@1","plugin":{…}}`); `file` names it in each problem.
[[nodiscard]] std::expected<Manifest, std::vector<mlibs::json::Problem>> read_manifest(std::string_view snapshot, std::string_view file);
// A manifest from its declaration (`<name>.plugin.xdef.ts`, or the snapshot `….plugin.xdef.json`).
[[nodiscard]] std::expected<Manifest, std::vector<mlibs::json::Problem>> load_manifest(const std::filesystem::path& file);

}  // namespace mstudio
