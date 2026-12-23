// mlibs.project — a project as the tools see it, and its health (D-205's project model and doctor, D-207).
//
//     auto project = mlibs::project::read(".");                                  // its packages, from the manifests
//     auto findings = mlibs::project::check(*project, {mlibs::project::general(), mlibs::project::workspace()});
//
// A profile is a set of rules over the model; the general rules hold for every project, a domain's owner adds
// its own (omui: an application, an extension; hanim: a film; meng: a game). A package says its profile in
// `[package.metadata.openmui] profile = "app"`; a rule of a profile looks only at packages that say it.
export module mlibs.project;

import std;
import tomlplusplus;

export namespace mlibs::project {

// A TOML file read (a manifest), or why not in `problem`: `path: cannot be read`, `path:line:
// reason`.
[[nodiscard]] std::optional<toml::table> read_toml(const std::filesystem::path& file,
                                                   std::string& problem);

// ── Contributions (D-313): what a package offers a front end that sits below it ──
//
// A front end (omui, meng) never depends on what sits above it; a package above offers itself in its manifest, and
// the front end finds it at run time in the dependency graph of the project it was started in:
//
//     [package.metadata.omui.contributes]
//     dev-player = "mstudio-player"                                      # a role and the program that fills it
//     [package.metadata.meng.contributes]
//     toolkit = { name = "studio", program = "mstudio" }                  # … named as the front end calls it
//     [package.metadata.mstudio.contributes]
//     plugin = [{ name = "vector", file = "ui/vector.plugin.xdef.json" }] # several of a role, each naming a file
//
// Absent, the front end does without it and says how to add it.
struct Contribution {
    std::string           frontend;  // "omui"
    std::string           role;      // "dev-player", "toolkit", "designer"
    std::string           name;      // what the front end calls it ("studio"; the program's name when none is said)
    std::string           program;   // the program that fills the role ("mstudio-player"; empty for a library's role)
    std::string           file;      // a file it names, from its package's directory (`file = "…"`: a plugin's manifest)
    std::string           package;   // "mstudio.player"
    std::filesystem::path dir;       // its manifest's directory, absolute
};

// ── The layout: where things are in any project (D-420, D-422) ──
//
//     src/      code        assets/  material, each with where it is from      tests/  cases and what they are held to
//     data/     definitions, configuration, tables, texts      plugins/  its own plugins, each a project like this one
//     out/      what is made from the rest, kept nowhere      .mstudio/  the workbench's own
//
// Every source file is one of two: code, which runs, or data, which is itself what it says. A project says what it
// starts from and what its other directories hold in its manifest:
//
//     [package.metadata.openmui.entries]
//     film = "src/film.ts"                 # a name, and the file; `#teaser` names one of what it exports
//     [package.metadata.openmui.directories]
//     shots = { holds = "code", doc = "one module a shot" }
//
// A directory nobody said stays what it is: tools list it as another's and do not read it.
enum class Holds : std::uint8_t {
    code,  // it runs: TypeScript, C++, a shader
    data,  // it is what it says: a definition, a record, a text, material
    made,  // made from the others, and made again at any time
    own,   // a workbench's: its layout, its history
};
[[nodiscard]] constexpr std::string_view to_string(Holds holds) noexcept {
    constexpr std::array<std::string_view, 4> names{"code", "data", "made", "own"};
    return names[static_cast<std::size_t>(holds)];
}
struct Directory {
    std::string          name;   // from the package's directory: "src", "shots"
    std::optional<Holds> holds;  // none: a manifest's that does not say, or says another word
    std::string          doc;
};
// The directories every project may have, and what each holds.
[[nodiscard]] std::span<const Directory> layout();
// What a file is by its name: code when it is a program's or a shader's text, and not a definition (`.xdef.`); data
// otherwise.
[[nodiscard]] Holds kind_of(std::string_view file) noexcept;
// What a project starts from, by name (`mstudio render film`).
struct Entry {
    std::string name;   // "film"
    std::string file;   // "src/film.ts", from the package's directory
    std::string value;  // which of what it exports ("teaser"); empty: its default
};

struct Package {
    std::filesystem::path dir;           // absolute
    std::string relative;                // from the project's root, `/`-separated ("" for the root package)
    bool other_repository = false;       // a submodule: another repository's, kept by its own rules
    std::string name;                    // "omui.example.hello-ts": namespace and name
    std::string profile;                 // [package.metadata.openmui] profile, or `app` for `kind = "app"`, or ""
    bool library = false;                // it builds a library (a `lib` target, or no target named): others import it
    std::vector<std::string> programs;   // its programs (`bin` targets), by name
    std::vector<std::string> dependencies;  // every dependency's key, of every kind (dotted names as written)
    std::vector<std::string> path_dependencies;  // relative to the root, `/`-separated
    std::vector<std::string> files;      // the package's own files, from its directory, `/`-separated (not nested packages')
    std::vector<std::string> packed;     // what `mcpp pack` carries beside its programs ([pack] include), as written
    std::map<std::string, std::string> metadata;  // [package.metadata.openmui]'s plain values; a table's as "table.key" (the table: "")
    // The domains it holds (`[package.metadata.openmui] domains = ["hanim", "ui"]`): what a workbench opening the
    // project activates its plugins for (a plugin's `activation.domains`).
    std::vector<std::string> domains;
    // What it offers each front end (`[package.metadata.<frontend>.contributes]`), as `contributions` finds it.
    std::vector<Contribution> contributes;
    std::vector<Entry>        entries;      // what it starts from, by name
    std::vector<Directory>    directories;  // its own directories beside the layout's
};

// The directory of the layout, or of the package's own, that `file` (from the package's directory) is in; none: one
// nobody said, or the package's root.
[[nodiscard]] const Directory* directory_of(const Package& package, std::string_view file);
// An entry by its name, or the file itself (`src/film.ts`, `src/film.ts#teaser`); refused with the names there are.
[[nodiscard]] std::expected<Entry, std::string> entry_of(const Package& package, std::string_view wanted);

struct Project {
    std::filesystem::path root;
    bool workspace = false;            // the root manifest has [workspace]
    std::vector<std::string> members;  // as it lists them ("dir/*" expanded)
    std::vector<Package> packages;     // the root's package (if any) and every member's
    std::vector<std::string> problems; // a manifest that is not TOML, a member without one
};

// The project at `root`: its manifest, and its members' when it is a workspace.
[[nodiscard]] std::expected<Project, std::string> read(const std::filesystem::path& root);

// The domains a project declares: its root package's and every member's, each once, in the order said.
[[nodiscard]] std::vector<std::string> domains_of(const Project& project);

struct Finding {
    std::string rule;   // "general.manifest", "app.identity" …
    std::string where;  // a path from the root
    std::string text;   // what is wrong
    std::string fix;    // what to do
};

struct Rule {
    std::string id;
    std::string doc;
    std::function<void(const Project&, const Package&, std::vector<Finding>&)> check;
};

struct Profile {
    std::string name;  // "general", "workspace", "app" …; a package's `profile` selects one (general: every package)
    std::string doc;
    std::vector<Rule> rules;
};

// The rules every project keeps (D-207): one project file (mcpp.toml), a package's directory is its name, its module
// is its name, tests in tests/ with mtest, data files named <name>.<kind>.xdef.<ts|json|jsonl>, domains named as
// names (lower case, dotted), each contribution filled by a program or a file that is there, and the layout: what
// its entries and its own directories say is so, code is not kept among data nor material among code.
[[nodiscard]] Profile general();
// A workspace's: every member listed has a manifest, and every manifest under the root is listed.
[[nodiscard]] Profile workspace();

// Profiles as their owners declare them (D-207): a `*.profile.xdef.json` snapshot, `{"$format":"profile@1",
// "profile": {<name>: {doc, rules: [{id, doc, fix, <condition>}]}}}`. A condition is `metadata: [keys]` (all said in
// [package.metadata.openmui]), `file: "glob"` (a file of the package matches; `*` within a directory, `**` across),
// `dependsOn: "package"`, or `anyOf: [conditions]`; a rule holds when its condition does.
[[nodiscard]] std::expected<std::vector<Profile>, std::string> profiles_from(std::string_view json, std::string_view file);
// The profiles a tree declares: every `*.profile.xdef.json` under `root` (build trees and submodules aside).
[[nodiscard]] std::expected<std::vector<Profile>, std::string> profiles_in(const std::filesystem::path& root);

// Every rule of every profile over the project: the general ones and workspace's over all packages, another
// profile's over the packages that say it.
[[nodiscard]] std::vector<Finding> check(const Project& project, std::span<const Profile> profiles);

// Every contribution to `frontend` (of `role`; every role when empty) in the dependency graph of the project at
// `root`: its package or its workspace's members, the workspace `root` is a member of, and every package their
// path dependencies reach (of every kind: dev, build, a feature's, a platform's) — each package once, the nearest
// first. A manifest that cannot be read is skipped; no manifest at `root`, why.
[[nodiscard]] std::expected<std::vector<Contribution>, std::string> contributions(const std::filesystem::path& root, std::string_view frontend,
                                                                                  std::string_view role = {});

// How a contribution's program is started from a front end: the program on PATH (an installed toolkit), else
// `mcpp run -q <program> --` in its package's directory (`cwd`), which builds it first.
struct Launch {
    std::filesystem::path    program;  // what to run
    std::vector<std::string> args;     // its words before the caller's
    std::filesystem::path    cwd;      // where (empty: here)
    bool                     built = false;  // the program as installed (no build first)
};
[[nodiscard]] std::optional<Launch> launch_of(const Contribution& contribution);

}  // namespace mlibs::project

namespace mlibs::project {

// Each file below `root` that is the projects' own: hidden and build directories, fixtures and
// other repositories are not entered.
void each_file(const std::filesystem::path& root,
               const std::function<void(const std::filesystem::path&)>& visit);

}  // namespace mlibs::project
