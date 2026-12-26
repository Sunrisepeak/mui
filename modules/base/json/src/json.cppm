// mlibs.json — JSON documents read with their places (W1 step 3, D-139).
//
//     auto doc = mlibs::json::Document::parse(text, "piece.music.xdef.json");
//     const auto tempo = doc->root()["music"]["tempo"];
//     if (!tempo.number()) problems.push_back(doc->problem(tempo, "the tempo is a number", "tempo: 96"));
//     // piece.music.xdef.json:3:14: /music/tempo: the tempo is a number (tempo: 96)
//
// Data files are TypeScript data modules evaluated to JSON snapshots; their
// readers (sounds, music, timelines, video descriptions, effects, behaviours)
// read the snapshot through this. A value is a Node: its JSON and its JSON
// pointer (RFC 6901), so a problem names where it is — the pointer, and the
// line and column in the text, found when a problem is made. Members keep
// the order the text has them. Parsing is nlohmann.json's (D-56); the module's
// own scanner places pointers and, for a program that must stay small, reads a
// few values in place (Scan) without linking a parser.
export module mlibs.json;

import std;
import nlohmann.json;

export namespace mlibs::json {

// Where the value at a JSON pointer begins in a text that parses: 1-based
// line and column (in bytes), and its offset. Nothing when the pointer
// names no value.
struct Place {
    std::size_t line = 0;
    std::size_t column = 0;
    std::size_t offset = 0;
};
[[nodiscard]] std::optional<Place> locate(std::string_view text, std::string_view pointer);

// A key as a pointer's token: `~` is `~0`, `/` is `~1`.
[[nodiscard]] std::string escape(std::string_view key);
// A pointer's tokens, `~1` and `~0` read back as `/` and `~`; none where the text is not a pointer.
[[nodiscard]] std::optional<std::vector<std::string>> pointer_tokens(std::string_view pointer);

// What is wrong with a document, where.
struct Problem {
    std::string file;
    std::size_t line = 0;    // 0: no place in the text
    std::size_t column = 0;
    std::string at;          // the JSON pointer: "/music/sections/0/tempo"
    std::string message;
    std::string hint;        // the fix, when there is one

    // file:line:column: at: message (hint)
    [[nodiscard]] std::string text() const;
};

// Objects and arrays one inside another in a text read here: a text from elsewhere may nest without end, and what reads it
// afterwards goes down it a call a level, on a thread's stack that may be 512 KB.
inline constexpr int max_depth = 512;

// A text read in place by this module's own scanner — nothing built, no parser linked: for a program that reads a
// few values of a small file and must stay small (omui-launch reads each runtime's runtime.json so). The text is
// checked when it is read against RFC 8259's grammar (its bytes taken as they are: UTF-8 is not checked); malformed,
// it is one problem at its line and column, as Document::parse says it.
class Scan {
public:
    [[nodiscard]] static std::expected<Scan, Problem> read(std::string_view text, std::string file);

    // The string at a pointer, decoded; nothing when the pointer names no string.
    [[nodiscard]] std::optional<std::string> text(std::string_view pointer) const;
    // The strings of the array at a pointer, in order (an element that is not a string left out); nothing when the
    // pointer names no array.
    [[nodiscard]] std::optional<std::vector<std::string>> texts(std::string_view pointer) const;
    // A problem with what is at a pointer, placed in the text (an absent member at the object that would hold it).
    [[nodiscard]] Problem problem(std::string_view pointer, std::string message, std::string hint = {}) const;

    [[nodiscard]] const std::string& file() const noexcept { return file_; }

private:
    Scan() = default;

    std::string file_;
    std::string text_;
};

class Document;

// A value of a document, or a member or element it does not have (false).
class Node {
public:
    Node() = default;

    explicit operator bool() const noexcept { return value_ != nullptr; }
    // A member (of an object) or an element (of an array); absent when not there.
    [[nodiscard]] Node operator[](std::string_view key) const;
    [[nodiscard]] Node operator[](std::size_t index) const;
    // The value at a JSON pointer from here (RFC 6901: "/playbacks/0/id", "~1" a slash, "~0" a tilde; ""
    // is this value); absent when it leads nowhere.
    [[nodiscard]] Node at(std::string_view pointer) const;

    [[nodiscard]] bool is_object() const noexcept;
    [[nodiscard]] bool is_array() const noexcept;
    [[nodiscard]] bool is_string() const noexcept;
    [[nodiscard]] bool is_number() const noexcept;
    [[nodiscard]] bool is_integer() const noexcept;  // a number written without a fraction or exponent
    [[nodiscard]] bool is_boolean() const noexcept;
    [[nodiscard]] bool is_null() const noexcept;

    // The value when it is of that type, else nothing (an integer is a number too).
    [[nodiscard]] std::optional<std::string> text() const;
    [[nodiscard]] std::optional<double> number() const;
    [[nodiscard]] std::optional<std::int64_t> integer() const;
    [[nodiscard]] std::optional<bool> boolean() const;

    // An object's members or an array's elements: how many, and each with its place.
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::vector<std::pair<std::string, Node>> members() const;
    // The members by key: for what must not depend on the order a file
    // writes them in (a mix, a cascade of rules).
    [[nodiscard]] std::vector<std::pair<std::string, Node>> members_by_key() const;
    [[nodiscard]] std::vector<Node> items() const;

    [[nodiscard]] const std::string& pointer() const noexcept { return pointer_; }
    // The value as compact JSON (empty when absent).
    [[nodiscard]] std::string dump() const;

private:
    friend class Document;
    Node(const nlohmann::ordered_json* value, std::string pointer) : value_(value), pointer_(std::move(pointer)) {}

    const nlohmann::ordered_json* value_ = nullptr;
    std::string                   pointer_;
};

class Document {
public:
    // Out of line: the JSON's own members are this module's (an importer
    // never instantiates them). A move keeps every node of it valid.
    ~Document();
    Document(Document&& other) noexcept;
    Document& operator=(Document&& other) noexcept;
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    // The text parsed; `file` names it in problems. One nested deeper than `max_depth` is refused. Malformed text is one
    // problem at its line and column.
    [[nodiscard]] static std::expected<Document, Problem> parse(std::string_view text, std::string file);

    [[nodiscard]] Node root() const { return Node(&value_, ""); }
    [[nodiscard]] const std::string& file() const noexcept { return file_; }
    [[nodiscard]] std::string_view text() const noexcept { return text_; }

    // A problem with what is at `at`, placed in the text.
    [[nodiscard]] Problem problem(const Node& at, std::string message, std::string hint = {}) const;

private:
    Document() = default;

    std::string            file_;
    std::string            text_;
    nlohmann::ordered_json value_;
};

// ── three-way merge ──

// An edit at a JSON pointer: a value set (a member added where its object lacks it), an element inserted into an
// array before `index`, or a member or element taken out. Applied in order, each pointer is the text's as the edits
// before it left it.
struct Edit {
    enum class Kind : std::uint8_t { set, insert, remove };
    Kind        kind = Kind::set;
    std::string pointer;    // set, remove: the place; insert: the array
    std::size_t index = 0;  // insert: before this element
    std::string value;      // set, insert: compact JSON
};
// A place both sides changed apart: its pointer in `ours` and its value in each of the three (compact JSON; empty: it
// is not there).
struct Conflict {
    std::string pointer;
    std::string base, ours, theirs;
    bool in_theirs = false;  // the place is not in ours (ours took it out): the pointer is theirs'
};
struct ThreeWay {
    std::vector<Edit>     edits;      // what makes `ours` the merge
    std::vector<Conflict> conflicts;  // ours kept at each
};
// Two changes of `base` merged onto `ours` (D-349; the plan 2026-12-21's MK2): what both sides changed alike is taken
// once, what one side changed is taken, what both changed apart is a conflict and ours is kept there. Objects merge
// member by member; arrays whose elements are all objects with a distinct string or number member `key` merge element
// by element by it (theirs' new elements after the element they follow in theirs, ours' order kept); arrays of the same
// length in all three merge element by element; of other lengths, where the elements each side changed are apart from
// the other's, both stand; any other value both changed apart is a conflict whole. A member or
// element one side removed and the other left as it was is removed; one side removed and the other changed is a
// conflict.
[[nodiscard]] ThreeWay merge(const Node& base, const Node& ours, const Node& theirs, std::string_view key = "id");
// `edits` applied to a JSON text in order, written compact. Error: the text does not read, or an edit's pointer
// leads nowhere.
[[nodiscard]] std::expected<std::string, std::string> apply(std::string_view text, std::span<const Edit> edits);

// A document held to a JSON Schema (draft 2020-12): each place it breaks the schema, as a problem at the
// instance's pointer. The keywords the openmui specification's schemas use are checked — type, enum, const,
// $ref (within the schema: "#/$defs/…"), properties, required, additionalProperties, propertyNames,
// patternProperties, items, prefixItems, minItems, maxItems, uniqueItems, minLength, maxLength, pattern,
// minProperties, maxProperties, minimum, maximum, exclusiveMinimum, exclusiveMaximum, multipleOf, allOf,
// anyOf, oneOf, not, if/then/else, dependentRequired; annotations (title, description, $comment, default,
// examples, format, $schema, $id, $defs) are read as notes. A keyword outside these is a problem of the
// schema, not passed over.
[[nodiscard]] std::vector<Problem> validate(const Document& schema, const Document& instance);

}  // namespace mlibs::json
