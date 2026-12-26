// meng.agent.documents — a subject whose documents are the files of one kind in a directory (`machine`, `rig`,
// `behavior`): the parts every such subject has alike. Its files' texts read, put back and hashed (meng.agent:history's
// Sources), and the changes `<name>.set`, `.insert`, `.remove` and `.move` — where by `file` and a JSON `pointer`, or
// by a designed node's address (with a `property` for `set`) — and `<name>.edit`, several as one. Each is spliced into
// the text where the value is written (mlibs.ts:source), the whole document read before it is written (what is kept
// always reads), and answered with what changed by address and the request that takes it back, to the bytes.
//
// A file is JSON, or a data module (TypeScript): then `value` gives the JSON it evaluates to, which pointers and
// addresses name, and the change is spliced into the module's own text.
//
//     const documents::Files rigs{.name = "rig", .suffix = ".rig.xdef.json", .directory = directory,
//                                 .locate = locate_in_rig, .refused = why_not_a_rig};
//     rigs.change("rig.set", request, answer);
export module meng.agent.documents;

export import :files;
import std;
import meng.agent;
import mlibs.json;

export namespace meng::agent::documents {

// A node's address: its document's stem, then the names below it ("arm/bones/upper").
struct Address {
    std::string              stem;
    std::vector<std::string> inside;
};
[[nodiscard]] Address split(std::string_view address);
// A list's item as an address names it by its place ("2"); none: not a whole number.
[[nodiscard]] std::optional<std::size_t> index_of(std::string_view word);

// A node's place in its document: its pointer, and the array what goes inside it goes into (none: nothing does).
struct Located {
    std::string                pointer;
    std::optional<std::string> inside;
};

// Whether two texts are JSON of the same value, whatever their spacing.
[[nodiscard]] bool same_value(std::string_view one, std::string_view other);

// The addresses of the nodes directly inside one, in order (none: it has none, or is not here).
[[nodiscard]] std::vector<std::string> addresses_in(Design& design, std::string_view address);

// `value` (JSON text) at `pointer` in a text that has no null values, spliced by mlibs.ts:source: `null` takes a
// member out (an absent one stays absent) and is refused for an element.
[[nodiscard]] std::expected<std::string, std::string> assign(std::string_view text, std::string_view pointer, std::string_view value);

// A value written on one line as a document has them: `{ "name": "idle", "at": [40, 80] }`; in a module its keys bare
// where they can be (`{ name: "idle", at: [40, 80] }`).
[[nodiscard]] std::string inline_text(const mlibs::json::Node& value, bool module = false);

// What a copy's answer says where its source as written does not give its value where it lands, and it went in as the
// values it gave: members of the answer's data, each after a comma — `copied_as_values`, a phrase, and `unknown`, the name
// not known there, where `why` (the evaluation's refusal) names one.
[[nodiscard]] std::string as_values(std::string_view why);

// What an export of a project's content is called, by its address: its own name, a default one's its module's
// (`src/shots/walk.ts#walk` → `walk`, `src/film.ts` → `film`); an address that names no module, as it is.
[[nodiscard]] std::string called(std::string_view address);

// What changes replaced or took out, as its text was — its line breaks, its spacing, a module's own way of writing it —,
// so that an undo gives the bytes back and a value put elsewhere in its file is still its writer's.
class Replaced {
public:
    // `text` was in `file`, and is `value` as JSON; and the text a value is to be written as there (none: none was kept).
    void keep(std::string_view file, std::string value, std::string text);
    [[nodiscard]] std::optional<std::string> text(std::string_view file, std::string_view value) const;

    // A whole text that a change made `after` of; and what `text` was before the change that made it (none: no change
    // kept here did). The last change taken back is that text, the comments beside what it took out with it.
    void step(std::string before, std::string_view after);
    [[nodiscard]] std::optional<std::string> before(std::string_view text) const;
    // `now`, what a change made of `text`; or, where it says the same as what `text` was made of (the last change taken
    // back), that text.
    [[nodiscard]] std::string back(std::string now, std::string_view text, const std::function<bool(std::string_view was, std::string_view now)>& same) const;

private:
    struct Text {
        std::string value, text;
    };
    mutable std::mutex                   mutex_;
    std::map<std::uint64_t, Text>        texts_;  // by the hash of the file and the value
    std::map<std::uint64_t, std::string> steps_;  // by the hash of what each became
};

// Where the nodes that changes put in or moved are once they are written, by the nodes inside what holds them before and
// after: what `Answer::changed` tells, so that who looks is shown the node itself and not what it was put into.
class Placing {
public:
    using Inside = std::function<std::vector<std::string>(std::string_view address)>;  // the addresses of the nodes inside one, in order
    // `asked`: the changes in order, each a request of a `<name>.insert` or `<name>.move` by `node` (others are passed
    // over), none written yet.
    Placing(Inside inside, std::span<const mlibs::json::Node> asked);
    // The node of change `index`, all of them written ("" it cannot say: by a file's pointer, or among several moved).
    [[nodiscard]] std::string now(std::size_t index);

private:
    struct One {
        std::string holder, was, name;  // what holds it now, its address before (a move's), its own name (an insert's)
        std::optional<std::int64_t> index;
        bool insert = false;
    };
    Inside inside_;
    std::vector<One> asked_;
    std::map<std::string, std::vector<std::string>, std::less<>> before_, fresh_;  // by holder
};

// A designed node opened: its address split, its file read, and where the kind finds it there.
template <class Found>
struct Opened {
    Address               address;
    mlibs::json::Document document;
    Found                 located;
};

struct Files {
    std::string_view      name;       // the operations' prefix: "machine" for machine.set …
    std::string_view      suffix;     // a document's file name ends so: ".machine.xdef.json"
    std::filesystem::path directory;  // empty: requests name their file alone (no designed nodes)
    // An address below a document's stem ("upper" of "arm/bones/upper" is in `inside`) to its place in its value.
    std::function<std::expected<Located, std::string>(const mlibs::json::Node& root, const std::string& stem, std::span<const std::string> inside)> locate;
    // Why a text is not a document of the kind (nothing: it reads).
    std::function<std::optional<std::string>(std::string_view text, std::string_view file)> refused;
    // The JSON a text stands for (none: the text is JSON itself).
    std::function<std::expected<std::string, std::string>(std::string_view text, std::string_view file)> value = {};
    // Whether what is at a pointer may be one or a list of them (none: nowhere): inserting beside the one makes the list.
    std::function<bool(std::string_view pointer)> one_or_list = {};
    // What a change of the kind's own is made of (empty: the change as it is asked): each a request by `file` and
    // `pointer`, worked out in order — a member's `rename` (its key, `to` the new one) among them.
    std::function<std::expected<std::vector<std::string>, std::string>(std::string_view verb, const mlibs::json::Node& asked, const mlibs::json::Node& root)> steps = {};

    // A request's `file`: one of the directory's documents by its name, a path from the directory, or a whole path.
    [[nodiscard]] std::filesystem::path path(std::string_view file) const;
    // A document of the directory by its stem, its value read.
    [[nodiscard]] std::expected<mlibs::json::Document, std::string> open(std::string_view stem) const;
    // The node at `address`: its document opened, and `find` — the kind's own, of the root and the split address —
    // says where in it.
    template <class Find>
    [[nodiscard]] auto node(std::string_view address, const Find& find) const
        -> std::expected<Opened<typename std::invoke_result_t<const Find&, const mlibs::json::Node&, const Address&>::value_type>, std::string> {
        Address split_address = split(address);
        auto    document = open(split_address.stem);
        if (!document) return std::unexpected(std::move(document.error()));
        auto located = find(document->root(), std::as_const(split_address));
        if (!located) return std::unexpected(std::move(located.error()));
        return Opened<typename decltype(located)::value_type>{std::move(split_address), std::move(*document), std::move(*located)};
    }
    // A text's value (its problem names `file`).
    [[nodiscard]] std::expected<mlibs::json::Document, std::string> read(std::string_view text, std::string_view file) const;

    // The directory's files of the kind.
    [[nodiscard]] Folder folder() const;
    // The directory's texts by their file names; and those put in place of them: each read before any is written, one
    // not among them removed. Answers {"changed": […], "removed": […]}.
    [[nodiscard]] std::map<std::string, std::string> texts() const;
    [[nodiscard]] std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts) const;
    // Their hash (no directory: 0).
    [[nodiscard]] std::uint64_t hash() const;

    // One of the changes, or `<name>.edit`: several (`edits`, each a request of one of them) as one, each worked out on
    // the text the ones before it left, the document read and written once, and taken back as one. The answer's data says
    // what was done, by pointer, and the request that takes it back (`undo`).
    // `inside`: the kind's nodes, by which an insert is told as the node it made (none: as the one it was put into).
    void change(std::string_view operation, const Request& request, Answer& answer, const Placing::Inside& inside = {}) const;
    // What a change's request writes, for the claims and the activity (an insert: not known before it is done).
    [[nodiscard]] std::optional<Design::Place> place_of(const Request& request) const;
    // A node's property, written by `<name>.set`; a duration is in seconds, zero or more.
    [[nodiscard]] DesignProperty property(std::string_view node, std::string_view property, ValueType type, const mlibs::json::Node& value, bool optional = false,
                                          std::string values = {}) const;
};

// A subject that is its directory's files of one kind (`machine`, `rig`, `behavior`): its state is their hash, it is
// designed when it has a directory, and its sources are their texts. What it operates and what its nodes are is the
// kind's own.
class Designed : public Carded<DesignSubject>, public Sources {
public:
    Designed(const Card& card, Files files) : Carded<DesignSubject>(card), files_(std::move(files)) {}
    // Its directory's texts hashed (none: its state is the files it is given).
    [[nodiscard]] std::uint64_t state_hash() const override { return files_.hash(); }
    [[nodiscard]] Design* design() noexcept override { return files_.directory.empty() ? nullptr : this; }
    [[nodiscard]] Sources* sources() noexcept override { return this; }
    [[nodiscard]] std::optional<Design::Place> place_of(const Request& request) const override { return files_.place_of(request); }
    // Each text read before any is written.
    [[nodiscard]] std::map<std::string, std::string> texts() override { return files_.texts(); }
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override { return files_.apply(texts); }
    [[nodiscard]] std::string state() override { return std::format("{:016x}", files_.hash()); }

protected:
    // One of its files' changes, told by the nodes it has.
    void change(std::string_view operation, const Request& request, Answer& answer) {
        files_.change(operation, request, answer, [this](std::string_view address) { return addresses_in(*this, address); });
    }

    Files files_;
};

}  // namespace meng::agent::documents
