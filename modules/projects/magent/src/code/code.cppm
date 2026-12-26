// meng.agent.documents.code — a project's content made in code (D-421, D-425), with one owner for every subject on its
// directory: its modules evaluated, and read again when a file they reach changes; a change of its modules evaluated
// before anything is written, then written whole; and what else a change changed, told by the nodes of the domains that
// read its exports. And `code`, the subject for one who writes it: the modules and their exports, a passage of a module
// replaced by another (code.ops.xdef.ts).
//
//     auto project = std::make_shared<code::Project>(directory, modules);
//     project->reads({.kind = "film", .subject = "film", .node = film_node});  // a domain says what its pointers are
//     code::Code subject(project);
export module meng.agent.documents.code;

export import :catalog;

import std;
export import meng.agent;
export import meng.agent.documents;
export import mlibs.xdef.tool;
import mlibs.json;

export namespace meng::agent::documents::code {

// A domain whose documents are a project's exports of one kind: the subject they are under, and the node (and property)
// of its tree a pointer of an export's data is (none given: the export's address, the pointer its property). One table
// of the domain's says both this and where a node's value is written.
struct Reader {
    std::string kind;     // the exports' kind: "animation", "film", "sound"
    std::string subject;  // "document", "film", "sound"
    std::function<Design::Place(const mlibs::ts::Export& one, std::string_view pointer)> node = {};
    // Why an export of the kind that changed does not read (none: it does).
    std::function<std::optional<std::string>(const mlibs::ts::Export& one)> refused = {};
};

// What a change of the modules changed in one export: a pointer of its data, how, and the node that is.
struct Changed {
    std::string subject;  // the domain's, or `code` for a kind no domain reads
    std::string export_address, pointer;
    std::string kind;  // set, insert, remove
    Design::Place place;
};

// What differs between two JSON values: each pointer and how (set, insert, remove). A list is matched by its items that
// are the same before what differs is paired, so one taken out of its middle is one change.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> differing(std::string_view before, std::string_view after);

// A project's content, shared by the subjects on its directory. Every call at the owner's safe point.
class Project {
public:
    // Of `directory` (empty: none), its modules' imports by name given by `modules`: nothing read until asked.
    Project(std::filesystem::path directory, std::vector<mlibs::ts::NamedModule> modules);

    // What it holds: read again when a file it reaches changed.
    struct Now {
        mlibs::xdef::Made made;
        mlibs::ts::Contents contents;
        std::string problem;  // why it does not evaluate now (the contents are the last that did)
    };
    // None: the directory is no project with content made in code.
    [[nodiscard]] const Now* now();  // (in one `Look`, compared with the files once)
    // Counts each evaluation held: what was worked out on one is stale when it moved.
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
    // Counts each evaluation tried, held or not: one that failed is tried again only when something it could read changed.
    [[nodiscard]] std::uint64_t evaluations() const noexcept { return evaluations_; }

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }
    // The module at a path from the root ("src/film.ts"), written yet or not; none: no name of a module.
    [[nodiscard]] std::optional<std::filesystem::path> module_file(std::string_view path) const;
    // A file's path from the root.
    [[nodiscard]] std::string module_path(const std::filesystem::path& file) const;
    // The modules the content reaches, by their paths from the root, as they are.
    [[nodiscard]] std::map<std::string, std::string> modules();
    // The manifest and those modules as a number: another once one of their texts is (each is read once).
    [[nodiscard]] std::uint64_t state();
    // A module's text as the latest write gives it, or as it is on disk (none: there is none).
    [[nodiscard]] std::optional<std::string> text(const std::filesystem::path& file) const;
    // Edits of modules not on disk yet.
    [[nodiscard]] std::map<std::filesystem::path, std::string> unwritten() const;

    // The project with these texts in place of its files' (none: that file taken away): evaluated, every export that
    // was data still data, and each domain that was given one satisfied. Error: why, at its place.
    [[nodiscard]] std::expected<mlibs::ts::Contents, std::string> with(const std::map<std::filesystem::path, std::optional<std::string>>& texts);
    // The same texts written whole, and `contents` (what `with` gave) held from now on.
    [[nodiscard]] std::expected<void, std::string> keep(const std::map<std::filesystem::path, std::optional<std::string>>& texts, mlibs::ts::Contents contents);

    // The domains that read its exports (one a kind: a domain made again takes its place).
    void reads(Reader reader) {
        std::erase_if(readers_, [&](const Reader& one) { return one.kind == reader.kind; });
        readers_.push_back(std::move(reader));
    }
    // Why the data a change gives would not be read by the domains of its exports (none: it would).
    [[nodiscard]] std::optional<std::string> refusal(const mlibs::ts::Contents& contents) const;
    // Names its modules may import besides: a domain that shares it offers its own.
    void carry(std::span<const mlibs::ts::NamedModule> modules);
    [[nodiscard]] const Reader* reader(std::string_view kind) const {
        const auto found = std::ranges::find(readers_, kind, &Reader::kind);
        return found == readers_.end() ? nullptr : &*found;
    }
    // What a change from `before` to `after` changed, by the domains' nodes.
    [[nodiscard]] std::vector<Changed> changed(const mlibs::ts::Contents& before, const mlibs::ts::Contents& after) const;

    // Writes off the caller's thread (a window's), or at once.
    void write_behind(bool on);
    [[nodiscard]] Writes* writes() noexcept { return writes_.get(); }
    // What value changes replaced, so that one taken back is the bytes as they were.
    [[nodiscard]] Replaced& replaced() noexcept { return replaced_; }

private:
    [[nodiscard]] std::uint64_t key_of(const mlibs::ts::Contents& contents) const;
    // Of everything a failed evaluation could have read: the manifest, what the last one read, and every module below
    // `src/` (one newly imported among them).
    [[nodiscard]] std::uint64_t sources_key(const mlibs::ts::Contents& contents) const;

    std::filesystem::path directory_;
    std::vector<mlibs::ts::NamedModule> modules_;
    std::unique_ptr<Writes> writes_;
    std::optional<Now> now_;
    [[nodiscard]] const Now* read_now();
    std::uint64_t look_ = 0;      // the last `now` was compared with the files in
    std::uint64_t key_ = 0;       // of the files' texts as read; 0: to be read
    std::uint64_t failed_ = 0;    // of what the last evaluation that failed could read; 0: none
    std::uint64_t manifest_ = 0;  // of the manifest as opened; 0: not opened (or none)
    bool shut_ = false;           // the manifest as it is does not open: what was held before it stays
    std::uint64_t revision_ = 0, evaluations_ = 0;
    std::vector<Reader> readers_;
    Replaced replaced_;
};

// One project a directory, shared by the domains a program opens on it: they evaluate it once, and each reads what
// another wrote before it is on disk. Kept while one of them holds it.
// What a project's contents answer alike, whatever they are (a sound, a film). A value of one, as a document; the reason
// where its module does not read.
[[nodiscard]] std::expected<std::shared_ptr<const mlibs::json::Document>, std::string> value_of(const mlibs::ts::Export& one);
// The export of a kind that holds the node at `address`: itself, or the nearest above it.
[[nodiscard]] std::expected<const mlibs::ts::Export*, std::string> holder_of(Project& project, std::string_view address, const std::function<bool(std::string_view)>& of_kind);
// Where each value of the contents is written, as they are now (it reads: a `holder_of` succeeded).
[[nodiscard]] mlibs::xdef::Places places_of(Project& project);
// The properties of the project's own node (""): what is wrong with it, where something is.
[[nodiscard]] std::vector<DesignProperty> problem_of(Project& project);

class Projects {
public:
    [[nodiscard]] std::shared_ptr<Project> of(const std::filesystem::path& directory, std::span<const mlibs::ts::NamedModule> modules);

private:
    std::map<std::filesystem::path, std::weak_ptr<Project>> open_;
};

// What changed in the project told to who asked: the nodes of `own` as its changes, those of other domains under their
// subjects (the book of changes records each under its own). Answers the places as `also` has them: "subject address
// pointer", each once.
std::vector<std::string> tell(Answer& answer, std::string_view own, std::span<const Changed> changes);

// Values of a project's exports changed where code writes them (mlibs.xdef.tool's `change`): set, insert, remove and
// move, one after another, each on what the ones before it left, evaluated as they go, then written together; each
// with the request of `<prefix>` that takes it back to the byte.
class Changing {
public:
    explicit Changing(Project& project) : project_(project) {}

    struct Done {
        mlibs::xdef::Change change;
        std::string module;  // the file written, from the root
        std::string value;   // what was asked there (JSON; empty: none)
    };
    // One change. Error: what computes the value and where, or why it does not come out; nothing of it is taken.
    [[nodiscard]] std::expected<Done, std::string> change(mlibs::xdef::Asked asked, std::string_view prefix);
    // The project with every change so far (as it is before one), and the modules not on disk with them.
    [[nodiscard]] const mlibs::ts::Contents& contents() const;
    [[nodiscard]] std::map<std::filesystem::path, std::string> texts() const;
    // Everything written; what changed, by the domains' nodes.
    [[nodiscard]] std::expected<std::vector<Changed>, std::string> keep();
    // What takes all of it back: one request, or `<prefix>.edit` of them in turn.
    [[nodiscard]] std::string undo(std::string_view prefix) const;

private:
    Project& project_;
    std::map<std::filesystem::path, std::string> texts_;
    std::optional<mlibs::ts::Contents> contents_;
    std::vector<std::string> back_;  // each request's members after its "op"
    std::vector<std::string> ops_;   // and its "op"
};

// Where a domain's node is written: its export and the pointer in its value.
struct Written {
    std::string address, pointer;
};
using Locate = std::function<std::expected<Written, std::string>(std::string_view node)>;

// A domain's changes of its nodes' values where code writes them: `<prefix>.set`, `.insert` (into the `list` of a
// node), `.remove` and `.move` — where by `node` (and a `property`), or by an export (`file`) and a `pointer` — and
// `<prefix>.edit`, several as one. Worked out, kept, told as the nodes they changed (the domain's own, `own`, and
// others'), answered with what was done by pointer, the values changed besides those asked (`also`) and the request
// that takes it back.
void edit(Project& project, std::string_view prefix, std::string_view own, const Request& request, Answer& answer, const Locate& locate);
// The node and property such a request writes, for claims (an export and a pointer: as the domain reads them); and
// those of every change of a `<prefix>.edit`, for its `places_of`.
[[nodiscard]] std::optional<Design::Place> place_of(Project& project, std::string_view prefix, const Request& request);
[[nodiscard]] std::optional<std::vector<Design::Reached>> places_of(Project& project, std::string_view prefix, const Request& request);

// The project's modules as a design's sources: a state of them put in (a history's) — those that differ, the project
// evaluated with them first.
std::expected<std::string, std::string> apply_modules(Project& project, const std::map<std::string, std::string>& texts);

// The project's code as a subject, `code`: its tree the modules its content reaches, their exports under each; a
// module's text by `props` or `code.read`; `code.write` replaces a passage that stands in a module exactly once,
// `code.edit` several as one change. Each is evaluated before anything is written and taken back to the byte, and says
// what else it changed, whose nodes the book of changes records under their own subjects.
class Code final : public Carded<DesignSubject>, public Sources {
public:
    // `keeps`: its modules are its sources, for a history over them; not where another subject of the same history lists
    // them already (each module kept once).
    explicit Code(std::shared_ptr<Project> project, bool keeps = true);
    void operate(std::string_view operation, const Request& request, Answer& answer) override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    [[nodiscard]] Design* design() noexcept override { return this; }
    [[nodiscard]] Facets facets() const noexcept override { return {.sources = keeps_, .operations = true, .structure = true, .properties = true}; }
    [[nodiscard]] Sources* sources() noexcept override { return keeps_ ? this : nullptr; }
    [[nodiscard]] std::optional<Design::Place> place_of(const Request& request) const override;
    [[nodiscard]] std::optional<std::vector<Reached>> places_of(const Request& request) override;
    [[nodiscard]] std::expected<std::vector<DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    // A request's passages applied to the texts: what each file becomes, the project with them, what changed, and the
    // request that takes it back. Refused: an openas code and why.
    struct Worked {
        std::map<std::filesystem::path, std::optional<std::string>> texts;
        std::map<std::filesystem::path, bool> fresh;  // of each: a new file
        mlibs::ts::Contents contents;
        std::vector<Changed> changes;
        std::string undo;
    };
    struct Refused {
        std::string_view code;
        std::string text;
        std::string file = {};  // the module it is about ("": none)
    };
    [[nodiscard]] std::expected<Worked, Refused> work(const Request& request);
    // `work`, done once for a request asked twice (its places, then itself) on the same contents.
    [[nodiscard]] std::expected<Worked, Refused> worked(const Request& request);
    void write(const Request& request, Answer& answer);
    void read(const Request& request, Answer& answer);

    std::shared_ptr<Project> project_;
    bool keeps_;
    std::string asked_;  // what `held_` was worked out for
    std::uint64_t on_ = 0;
    std::optional<std::expected<Worked, Refused>> held_;
};

}  // namespace meng::agent::documents::code
