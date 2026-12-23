// mlibs.xdef.tool — declared data's tool kernel (D-209, D-205 stage 0): the kinds' registry each owner keeps in
// its manifest, a data module's canonical snapshot, the checker, and the migration from the earlier suffix.
//
//     auto registry = mlibs::xdef::Registry::read(workspace);            // each owner's kinds, from its manifest
//     auto text = mlibs::xdef::snapshot(file, *registry);                // a data module's canonical snapshot
//     auto problems = mlibs::xdef::check(workspace, *registry);          // the container's rules over a tree
export module mlibs.xdef.tool;

import std;
export import mlibs.xdef;
// Re-exported: snapshots fail as mlibs.ts's (TsFailure), whose codes describe themselves there (Clang looks
// `describe(TsError)` up only where mlibs.ts is imported).
export import mlibs.ts;

export namespace mlibs::xdef {

// ── the registry ───────────────────────────────────────────────────────────

// A kind as its owner registers it, in its manifest:
//
//     [package.metadata.openmui.xdef]
//     kinds   = { config = 1, ops = 1, report = 1 }     # each kind and its major version
//     modules = { "omui/define" = ["config", "ops"] }  # where a data module imports define<Kind> from
struct Kind {
    std::string name;
    int major = 1;
    std::string owner;   // the owning package ("omui.lang.ts")
    std::string module;  // its define module ("omui/define"), empty when only tools write it
};

struct Registry {
    std::vector<Kind> kinds;
    // The modules owners offer by name (D-426), each its JavaScript: `[package.metadata.typescript.contributes]
    // module = { name = "hanim", file = "typescript/hanim.js" }`.
    std::vector<mlibs::ts::NamedModule> offered;
    std::vector<std::string> problems;  // a kind or a module with two owners, a registration that is not one

    // The registries of a workspace's members (the root manifest's `[workspace] members`, the root when it is a
    // package) and of every package they reach outside it: by `path`, or by git where its checkout is beside the
    // workspace (a repository's lower repositories, `beside`).
    [[nodiscard]] static std::expected<Registry, std::string> read(const std::filesystem::path& workspace);
    [[nodiscard]] const Kind* find(std::string_view kind) const;
    // What a module imports by name: those offered, and a define module for each registered one (`define<Kind>`
    // giving `{ kind, value }`).
    [[nodiscard]] std::vector<mlibs::ts::NamedModule> modules() const;
};

// The workspace a path is in: the nearest directory above it whose mcpp.toml has `[workspace]`.
[[nodiscard]] std::optional<std::filesystem::path> workspace_of(const std::filesystem::path& path);

// The directory beside a workspace where the repository at `address` is checked out: its address's last segment in
// lower case; the specification's (openlifa/openmui) `spec`, the name every tree of the system gives it.
[[nodiscard]] std::string beside_directory(std::string_view address);

// A package a workspace takes by git (`{ git = ADDRESS, rev = … }`), where its checkout beside the workspace holds it
// (design 2026-12-17 §4.4): `beside_directory` next to the workspace's own, and in it the member whose manifest declares `package` — as mcpp finds it in its clone. Nothing
// when the checkout is not there (`<repo>-devtools lower` makes it) or holds no such package.
[[nodiscard]] std::optional<std::filesystem::path> beside(const std::filesystem::path& workspace, std::string_view address, std::string_view package);

// ── snapshots ──────────────────────────────────────────────────────────────

// A data module evaluated (its define modules the registry's) to its snapshot in the canonical form: one
// object `{"<kind>": value}`, the module's key order, UTF-8, compact, a line break at its end. The same
// declaration gives the same bytes.
[[nodiscard]] std::expected<std::string, mlibs::ts::TsFailure> snapshot(const std::filesystem::path& file, const Registry& registry);

// ── content (D-421) ────────────────────────────────────────────────────────

// What a file holds, and the directory the paths in it start from.
struct Content {
    mlibs::ts::Data data;        // a module's export: its kind, its value; any other file: its text as `json`, no kind
    std::filesystem::path base;  // a module's: its project's directory; any other file's: `base_of` it
    // What its reader takes: `{"$format":"animation@1","animation":…}`, or the file as it is.
    [[nodiscard]] std::string text() const { return data.kind.empty() ? data.json : data.snapshot(); }
};
// The content at an address: a module's export (`src/film.ts`, `src/film.ts#teaser`) or a data module evaluated, any
// other file as it is. What a module imports by name is `built_in` first (a program's own), then what the workspace
// the file is in offers, else the one the program runs in; its other imports are its project's files.
[[nodiscard]] std::expected<Content, std::string> content(std::string_view address, std::span<const mlibs::ts::NamedModule> built_in = {});
// The project a file is in: the nearest directory above it with a mcpp.toml; else its own directory.
[[nodiscard]] std::filesystem::path project_of(const std::filesystem::path& file);
// The directory a document's own paths start from: the one it is in, or the project's of one in its `data/` (D-422).
[[nodiscard]] std::filesystem::path base_of(const std::filesystem::path& file);

// The content of a project made in code (D-425): every content export of the files its packages start from
// (`[package.metadata.openmui.entries]`) and of every file they reach, in one run, with the modules `content` gives
// them. Opened once — its entries and the modules owners offer read — and then read as often as its files change.
struct Made {
    std::filesystem::path root;                   // absolute
    std::vector<std::filesystem::path> entries;   // none: the project has no content made in code
    std::vector<mlibs::ts::NamedModule> modules;  // what its modules import by name

    [[nodiscard]] static std::expected<Made, std::string> open(const std::filesystem::path& project, std::span<const mlibs::ts::NamedModule> built_in = {});
    // `texts` stand in place of files (writes in flight); `calls`: in which calls each object and list was made, too.
    [[nodiscard]] std::expected<mlibs::ts::Contents, std::string> contents(const std::map<std::filesystem::path, std::string>& texts = {}, bool calls = false) const;
};
// `Made::open` and its contents, once.
[[nodiscard]] std::expected<mlibs::ts::Contents, std::string> contents(const std::filesystem::path& project,
                                                                       std::span<const mlibs::ts::NamedModule> built_in = {});

// A value of a project's content changed where it is written: worked out and checked, not written.
struct Change {
    std::filesystem::path file;    // the module to write
    std::string before, after;     // its text, whole
    std::string address, pointer;  // the export whose value it is (a held one's own) and where in it; a knob: its file and `knob/<name>`
    std::string was;               // the value there as JSON (empty: it was not written)
    std::string written;           // the literal it replaced, as it was written (empty: none): `set` with it gives the bytes back
    std::vector<std::string> also;  // the other values it changes, "address pointer"
    mlibs::ts::Contents contents;   // the project with the change
};
// What a change asks: `value` (JSON; null: the member taken out) at `pointer` of what the export at `address` holds
// (`knob/<name>`: that knob of the file `address`). `written`: the source to put there, when it is to be written as it
// was before (a change taken back) — kept only if it is one value and gives `value`.
//
// Of a list: `insert` puts `value` into the one at `pointer` before its element `index` (their number: at its end),
// `remove` takes the element at `pointer` out, `move` puts that before element `index` of its list, as the list is before
// the move.
struct Asked {
    enum class What : std::uint8_t { set, insert, remove, move };
    std::string address, pointer, value, written;
    What what = What::set;
    std::size_t index = 0;
};
// A value held from another export is that one's to change. The project is evaluated again with the change, which is
// kept only if the value then comes out as asked; nothing outside the project is changed. A number an expression gives
// is changed by one number in it (`STEM.x + 1.5` made 0.2 more: `STEM.x + 1.7`), the one that changes least beside it.
//
// What a function makes for several (`const cue = (sound, after, more = {}) => ({ sound, at: START + after, ...more })`) is
// changed for one of them in the call that made it: its argument, or a member of an object given there. Only what is written
// there as itself is changed for all of them, and said in `also`; the rest is refused, with the place.
// `read`: the project as it is, when the caller has it (an evaluation saved). Error: what computes the value and where; it
// does not come out.
[[nodiscard]] std::expected<Change, std::string> change(const Made& project, const Asked& asked,
                                                        const std::map<std::filesystem::path, std::string>& texts = {},
                                                        const mlibs::ts::Contents* read = nullptr);

// Where the values of a project's content are written, its data and its modules read once for many questions. It looks at
// `project` and `read` as long as it lives.
class Places {
public:
    Places(const Made& project, const mlibs::ts::Contents& read, std::map<std::filesystem::path, std::string> texts = {});
    ~Places();
    Places(const Places&) = delete;
    Places& operator=(const Places&) = delete;
    // The value at `pointer` of what the export at `address` holds: in which module, and where in it.
    [[nodiscard]] std::expected<mlibs::ts::source::Written, std::string> written(std::string_view address, std::string_view pointer);
    // Where code makes that value, when it does (`src/stage.ts:41`) and `change` would refuse it there. None: it is written
    // as itself, is a number an expression gives by one written in it, or is not written (and may be added).
    [[nodiscard]] std::optional<std::string> computed(std::string_view address, std::string_view pointer);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// ── the checker ────────────────────────────────────────────────────────────

struct Problem {
    std::string file;  // relative to the root, `/`-separated
    std::string text;
};
// The container's rules over a tree's data files: the container's suffix (not the earlier one), a kind someone
// registers, and a committed snapshot that is what its module evaluates to now. Build trees, a test's fixtures
// and another repository (a submodule) are skipped.
[[nodiscard]] std::vector<Problem> check(const std::filesystem::path& root, const Registry& registry);

// ── migration ──────────────────────────────────────────────────────────────

// The earlier container's files moved to this one (D-208: a persisted name renamed comes with its migration):
// every `<name>.<kind>.omui.<ts|json|jsonl>` of a registered kind renamed `.xdef.`, and every text under the
// root that names such a file or suffix (`.xdef.ts`, `.xdef.json`, `.xdef.jsonl`) rewritten. Notes kept as
// written: a Markdown file under one of `notes` (relative prefixes) is not edited. Build trees and version
// control are skipped; with `write` false nothing changes.
struct Migration {
    std::vector<std::pair<std::string, std::string>> renamed;  // relative paths, from → to
    std::vector<std::string> edited;                           // relative paths of the texts rewritten
    std::size_t replacements = 0;
};
[[nodiscard]] Migration migrate(const std::filesystem::path& root, const Registry& registry, bool write, std::span<const std::string> notes = {});

// ── embedding: data files a program carries (D-73) ─────────────────────────

// Who wrote a generated unit, as its header says: the program that makes it again, a note, and the build plugin
// whose embed() found the files of an index.
struct Generator {
    std::string_view program = "xdef";
    std::string_view note;
    std::string_view plugin = "mlibs.build.embed";
};
// A file's text as the partition `<module>:<name>`: an exported `std::string_view <name>` in namespace `ns`, the
// text as a raw string, or, when it is not UTF-8 text (a picture, a sound), every byte escaped with its length.
// `source` is the file's name as the header gives it.
[[nodiscard]] std::string emit_embed(std::string_view text, std::string_view source, std::string_view module, std::string_view ns,
                                     std::string_view name, const Generator& by = {});
// The files embedded under one tag as one table, partition `<module>:<name>`: it re-exports each file's partition
// and an array `<name>` of (the file's name, its text), sorted by name; `files` pairs a name with its partition.
[[nodiscard]] std::string emit_embed_index(std::span<const std::pair<std::string, std::string>> files, std::string_view module,
                                           std::string_view ns, std::string_view name, const Generator& by = {});

}  // namespace mlibs::xdef
