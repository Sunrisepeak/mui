// mlibs.ts:source — where each value of a document is written, and the document changed there (D-389). A
// document is a JSON text or a data module's TypeScript; a value is named by a JSON pointer into what it evaluates
// to (a data module's: the first argument of its default export's define call, through the `const` it names).
//
// Each value is written as itself (a literal) or computed (a name, a call, a spread, an operation). A change is
// spliced into its literal, the rest of the text byte for byte as it was; what is added follows its neighbours'
// layout (one line, or one a line at their indentation), so that a change and its inverse give the text back and a
// line-based history merges what two people changed apart. A computed value is not guessed at: the change is
// refused with its two ways out — change the code that computes it, or override it by id in a layer of its own
// (mlibs.xdef).
//
//     auto text = source::set(module, "/objects/1/fill", R"("#3366ff")");   // replaced where it is written
//     auto where = source::place(module, "/theme/accent");                  // 12:7, computed by a call
export module mlibs.ts:source;

import std;

export namespace mlibs::ts::source {

// A text lexed once: strings, templates, comments and regular expressions taken whole, so the brackets left are
// the code's and each has its partner. TypeScript is lexed as the JavaScript under it (its types blanked, every
// offset the same), so a type never reads as a value; JSON is lexed as it is.
class Code {
public:
    enum class Kind : std::uint8_t { name, punct, literal };
    struct Token {
        Kind kind = Kind::punct;
        std::size_t begin = 0, end = 0;
    };

    // Error: the text is not read (a string, comment or bracket not closed; TypeScript that is not erasable).
    [[nodiscard]] static std::expected<Code, std::string> of(std::string_view text);
    // The same of JavaScript: no types to blank.
    [[nodiscard]] static std::expected<Code, std::string> of_script(std::string_view text);

    // The text as it was given (TypeScript with its types).
    [[nodiscard]] std::string_view text() const noexcept { return text_; }
    // Whether the text is one JSON value (an object or an array) rather than a module.
    [[nodiscard]] bool json() const noexcept { return json_; }
    [[nodiscard]] std::size_t size() const noexcept { return tokens_.size(); }
    [[nodiscard]] const Token& token(std::size_t index) const { return tokens_[index]; }
    [[nodiscard]] std::string_view word(std::size_t index) const;
    [[nodiscard]] bool is(std::size_t index, std::string_view word) const;
    // A bracket's partner; npos for any other token.
    [[nodiscard]] std::size_t partner(std::size_t index) const;
    // The first token that ends past `offset` (size() when none).
    [[nodiscard]] std::size_t at(std::size_t offset) const;
    // The items between a bracket and its partner (arguments, members, elements): each one's first and last token.
    [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> items(std::size_t open) const;
    // The last member of the object at `open` written with the key `name` (`name: …`, `"name": …`, `{ name }`).
    [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> member(std::size_t open, std::string_view name) const;
    // A byte's line and column, from 1.
    [[nodiscard]] std::pair<std::size_t, std::size_t> line_column(std::size_t offset) const;

private:
    [[nodiscard]] static std::expected<Code, std::string> read(std::string_view text, std::string_view lexed, bool bracketed);

    std::string text_;
    bool json_ = false;
    std::vector<Token> tokens_;
    std::vector<std::size_t> partners_;
    std::vector<std::size_t> line_starts_;
};

// Splices on a container by its opening token. Each gives the whole text changed.
// `name: value` in the object at `object`: replaced where it is written, else added after its last member (a key
// written as its neighbours write theirs: quoted in JSON and where they are quoted, a bare name elsewhere).
[[nodiscard]] std::string with_member(const Code& code, std::size_t object, std::string_view name, std::string_view value);
// `value` into the list at `open` before its item `index` (at its end when absent or past it).
[[nodiscard]] std::string with_item(const Code& code, std::size_t open, std::optional<std::size_t> index, std::string_view value);
// The item `first`..`last` taken out of the list it is in, with its comma and, when it had the line to itself, its
// line.
[[nodiscard]] std::string without_item(const Code& code, std::size_t first, std::size_t last);

// Where a value is written: its bytes, the line and column it begins at, and whether it is written as itself.
struct Place {
    std::size_t begin = 0, end = 0;
    std::size_t line = 0, column = 0;
    bool literal = true;
    std::string what;  // what computes it, when it is computed: "a call", "a name", "a spread" …
};

// The place of the value `pointer` names. A value under a computed one is placed at what computes it. Error: the
// pointer leads nowhere written (a member the object lacks, an index past the end), or the text is not read.
[[nodiscard]] std::expected<Place, std::string> place(std::string_view text, std::string_view pointer);
// The value at `pointer` as it is written, when it is written as itself.
[[nodiscard]] std::optional<std::string_view> value_at(std::string_view text, std::string_view pointer);

// `value` (JSON text) at `pointer`: replaced where it is written, or added to the object it belongs in. Error: the
// pointer leads nowhere, or the value is computed (the message names where, and the two ways out).
[[nodiscard]] std::expected<std::string, std::string> set(std::string_view text, std::string_view pointer, std::string_view value);
// `value` into the array at `array` before its element `index` (its length or more: at its end).
[[nodiscard]] std::expected<std::string, std::string> insert(std::string_view text, std::string_view array, std::size_t index,
                                                             std::string_view value);
// The member at `pointer` given the key `name`, its value and its place as they are. Error: it is an element, a member
// of that name is there, or its key is computed.
[[nodiscard]] std::expected<std::string, std::string> rename(std::string_view text, std::string_view pointer, std::string_view name);
// The member or element at `pointer` taken out, with its separator.
[[nodiscard]] std::expected<std::string, std::string> remove(std::string_view text, std::string_view pointer);
// The element at `pointer` into the array at `to` before its element `index` (as `to` is before the move).
[[nodiscard]] std::expected<std::string, std::string> move(std::string_view text, std::string_view pointer, std::string_view to,
                                                           std::size_t index);

// ── in a project's modules (D-425, D-449) ──
//
// A value of a project's content is written where its code says it. Each object and list of the data was made by a literal
// of some module, whatever functions it went through since: `contents` marks the literals (`marked`) and says which made
// which, and a value is found from there by the names left — through names to the `const` that writes it, of the same
// module or of the one it is imported from. Where no literal is known it is followed from the export itself, through its
// define call. What is computed is placed where it is computed. Whether what is written there made the value, evaluating
// the project again says.

// A module's source: its name (from the project's root) and its text.
struct Module {
    std::string file, text;
};
// The module `specifier` names from `file`, when it is one of the project's.
using Imports = std::function<std::optional<Module>(std::string_view file, std::string_view specifier)>;

// A module's JavaScript with each of its object and list literals handed to `__made(number, literal)` as it is made, the
// numbers from `first` on, on the lines they were on; where each literal is, by number; and where text was put in (an
// offset in the script, and how much). Brackets that are no values — blocks, parameters, patterns, places in a list —
// are left. None: the script is not read.
struct Marked {
    std::string code;
    std::vector<std::size_t> literals;                       // the offset of each one's bracket
    std::vector<std::pair<std::size_t, std::size_t>> added;  // in order
};
[[nodiscard]] std::optional<Marked> marked(std::string_view script, std::size_t first);

// A value as it is looked for: what holds it — an export's value or, with no name, the object or list literal whose bracket is
// at `literal` in the module's text — and the pointer from that to it.
//
// `elements`: where that is a list the pointer names an element of, what made each of the data's; which of the list's items
// each is, is known by what made it and, between two known so, by its place (a spread before it moves it on).
struct Made {
    std::string file;  // none: no literal of the project's
    std::size_t literal = 0;
};
struct From {
    Module module;
    std::string exported;
    std::size_t literal = 0;
    std::string pointer;
    std::vector<Made> elements;
};
// Where it is written: in which module, and where in it.
struct Written {
    std::string file;
    Place place;
    bool absent = false;  // not written: `place` is the object it would be added to (after a spread that gives it: over it)
};
[[nodiscard]] std::expected<Written, std::string> place(const From& from, const Imports& imports);
// `value` (source) written there: the module changed (maybe another than `from.module`), its text whole.
[[nodiscard]] std::expected<Module, std::string> set(const From& from, std::string_view value, const Imports& imports);
// The member taken out of the object it is written in.
[[nodiscard]] std::expected<Module, std::string> unset(const From& from, const Imports& imports);

// The list found so (`elements`: its own), changed where it is written: `value`, source, put in before its element `index`
// (their number: at its end); its element `index` taken out; its element `index` moved before its element `before`, as the
// list is before the move. Refused: an element no item is written for (a spread, or a function given the list, makes it).
[[nodiscard]] std::expected<Module, std::string> insert(const From& list, std::size_t index, std::string_view value, const Imports& imports);
struct Taken {
    Module module;
    std::string item;  // as it was written
};
[[nodiscard]] std::expected<Taken, std::string> remove(const From& list, std::size_t index, const Imports& imports);
[[nodiscard]] std::expected<Module, std::string> move(const From& list, std::size_t index, std::size_t before, const Imports& imports);

// A call written in a module: where what is called begins, where its brackets open and past where they close.
struct Call {
    std::size_t begin = 0, open = 0, end = 0;
};
// The call of `function` at a place `Contents::calls` says: around it, the innermost by that name; by no such name (it was
// imported by another), the innermost there is. None: no call by a name stands there.
[[nodiscard]] std::optional<Call> call_at(std::string_view text, std::size_t line, std::size_t column, std::string_view function);
// What may be written in a call so that what it makes has `value` (source; empty: nothing there) at the pointer `under`, where
// it has `now` (JSON; empty: nothing): each a whole module, the likelier first. Which of them does it, evaluating says.
struct InCall {
    std::vector<Module> changed;  // the member as an object the call is given writes it (`lamp({ size: 2 })`); an argument that is `now`
    std::vector<Module> added;    // the member put into such an object; one more argument, an object with it or the value itself
};
[[nodiscard]] InCall in_call(const Module& module, const Call& call, std::string_view under, std::string_view value, std::string_view now, const Imports& imports);

// The numbers written in the expression at `begin`..`end` of a text (`STEM.x + 1.5`: 1.5), those added and taken away
// before the others: changing one gives it another value, and leaves it the expression it is.
struct Number {
    std::size_t begin = 0, end = 0;
    double value = 0;
};
[[nodiscard]] std::vector<Number> numbers(std::string_view text, std::size_t begin, std::size_t end);
// Whether a text is one value as a list's item would write it, and nothing more.
[[nodiscard]] bool one_item(std::string_view text);
// Whether two texts are the same code: the same words, whatever stands between them.
[[nodiscard]] bool same_code(std::string_view one, std::string_view other);
// The number of the knob `name` asked on `line` (`knob("pace", 1.15, …)`) written as `value`.
[[nodiscard]] std::expected<std::string, std::string> set_knob(std::string_view text, std::size_t line, std::string_view name, std::string_view value);

}  // namespace mlibs::ts::source
