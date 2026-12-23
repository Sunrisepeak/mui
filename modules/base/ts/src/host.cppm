// mlibs.ts:host — the one place a script engine is spoken to (D-423): a context of its own with its module graph,
// limits and errors; what an owner lets a script do is the functions it adds and the modules it registers. The data
// evaluator (:data), Meng Studio's plugins and omui's application scripts are hosts of it.
//
//     Host host({.language = Language::plain});
//     host.module("meng/audio", source);                     // an owner's module, imported by name
//     host.add("__meng", "knob", 3, [](Call& call) -> Answer { … call.args(), call.at() … });
//     auto run = host.run(code, "/project/src/film.ts");      // an entry and what it imports
//
// A host is its thread's. The engine is behind it: nothing of it is in this interface.
export module mlibs.ts:host;

import std;
import :error;

export namespace mlibs::ts {

// The language a script gets: `plain` is the language alone, the same answer every time (no Date, no Math.random, no
// I/O) — content and plugins; `full` is the whole language — an application's scripts.
enum class Language : std::uint8_t { plain, full };

// The stack a script's calls may use here: less than the program has under it, so a call that calls itself without end
// is the script's problem and not the program's end.
[[nodiscard]] std::size_t script_stack() noexcept;

// The file an import by path (`./walk`, `../stage`) names from the file `from`, as a host resolves it (`.ts`,
// `/index.ts` …); none when the specifier is no path or no file is there.
[[nodiscard]] std::optional<std::filesystem::path> imported_file(const std::filesystem::path& from, std::string_view specifier);

struct Limits {
    std::chrono::milliseconds time{2000};  // each entry into the script; 0: as long as it takes
    std::size_t memory_bytes = 64 * 1024 * 1024;  // its heap; 0: no limit
    std::size_t stack_bytes = script_stack();
};

// A place in a script as written (its types blanked keep lines and columns).
struct Position {
    std::string file;
    std::uint32_t line = 0, column = 0;
};

// Where a function was called: its name as the engine knows it (`<anonymous>` where it has none), and a place in the call —
// what is called there, or the last thing its arguments name.
struct CalledAt {
    std::string function;
    Position at;
};

struct ScriptError {
    std::string message;
    Position    at;     // where it was thrown, when known
    std::string stack;  // as the engine says it
    bool        out_of_time = false;
    bool        unfinished = false;  // a module's promise left pending
    [[nodiscard]] std::string text() const;  // message, then the stack
};

// A JavaScript function an owner keeps to call later.
enum class Ref : std::uint32_t { none = 0 };

// What goes into a script and comes back: nothing, a boolean, a number (exactly an integer, or a real) or a text.
struct Value {
    std::variant<std::monostate, bool, std::int64_t, double, std::string> held;
    Value() = default;
    Value(bool b) : held(b) {}
    Value(std::int64_t i) : held(i) {}
    Value(double d) : held(d) {}
    Value(std::string s) : held(std::move(s)) {}
};

class Host;

// One call of a function an owner added: its arguments, and what may be asked of it.
class Call {
public:
    [[nodiscard]] std::size_t count() const noexcept;
    [[nodiscard]] std::string text(std::size_t i) const;           // as String(v) would say it ("undefined" past the last)
    [[nodiscard]] std::int64_t integer(std::size_t i) const;
    [[nodiscard]] double number(std::size_t i) const;
    [[nodiscard]] bool truthy(std::size_t i) const;
    [[nodiscard]] bool is_function(std::size_t i) const;
    [[nodiscard]] std::vector<Ref> functions(std::size_t i);       // the functions of an array argument, each kept
    [[nodiscard]] Ref keep(std::size_t i);                         // an argument kept (a function: ask `is_function`)
    // Where this call is written in the script (asked: it costs a stack's reading).
    [[nodiscard]] std::optional<Position> at();
    // The same, and where each function around it was called, the innermost first: as far as the engine keeps a stack; the
    // registered modules' own places left out.
    [[nodiscard]] std::vector<CalledAt> called_from();
    [[nodiscard]] Host& host() const noexcept;
    struct Impl;
    explicit Call(Impl& held) : impl(held) {}

private:
    Impl& impl;
};

// How a promise an async function gave back is settled, later, on the script's thread; settling runs the jobs. Once:
// a second settling does nothing.
class Settle {
public:
    void operator()(std::expected<std::string, std::string> outcome) const;
    // (host's) a host gone by then is found gone
    std::weak_ptr<void> of;
    Ref   resolve = Ref::none, reject = Ref::none;
};

// What a function answers: a value, an error it throws, or a promise the host makes for it (`pending`).
struct Pending {
    std::function<void(Settle)> begin;
};
using Answer = std::variant<Value, std::unexpected<std::string>, Pending>;
using Native = std::function<Answer(Call&)>;

// Where modules that are not registered by name come from, and what may not be left.
struct Modules {
    std::optional<std::filesystem::path> root;  // imports by path stay inside it (none: anywhere)
    // What an import that may not be, or is not there, is told (the importing owner's words).
    std::function<std::string(std::string_view name)> refusal;
    std::function<std::string(std::string_view name)> missing;
    // Names made when asked (`openmui:native/…`): none for a name it does not know; an error is what its import is told.
    std::function<std::optional<std::expected<std::string, std::string>>(std::string_view name)> named;
    // A file's JavaScript as the owner has it run, what it adds on the lines it is on (none: as it is).
    std::function<std::string(std::string_view file, std::string code)> prepared = {};
};

// A module run: what its exports are read through.
struct Module {
    std::uint32_t id = 0;
};

class Host {
public:
    Host(Language language, Limits limits = {}, Modules modules = {});
    ~Host();  // deferred while its JavaScript is on the stack (the outermost entry lets it go)
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    void module(std::string name, std::string source);         // imported by name
    void module(std::string name, std::function<std::optional<std::string>()> source);  // made when first imported
    void add(std::string_view global, std::string_view name, int arity, Native function);  // `global.name(…)`
    void on_error(std::function<void(const ScriptError&)> report);  // an error in a later call or job

    // Runs `code` as the module `name` and what it imports, its jobs run; its promise rejected or left pending is its
    // failure.
    [[nodiscard]] std::expected<Module, ScriptError> run(std::string_view code, std::string_view name);
    // A global function called with the module's exports (its namespace object); its result as text.
    [[nodiscard]] std::expected<std::string, ScriptError> call_with_exports(std::string_view function, Module module);
    // A global script (a prelude of the owner's), before a module.
    [[nodiscard]] std::expected<void, ScriptError> prepare(std::string_view code, std::string_view name);
    [[nodiscard]] std::expected<std::string, ScriptError> evaluate_text(std::string_view code);  // its value as text

    // A kept function called with a text (parsed as JSON when `json`); its result as text. Errors reported and none.
    [[nodiscard]] std::expected<std::string, ScriptError> call(Ref function, std::string_view argument, bool json);
    // A global function called with texts.
    [[nodiscard]] std::expected<std::string, ScriptError> call_global(std::string_view function, std::span<const std::string_view> arguments);
    void release(Ref function);

    // A file's text in place of the file's (none: the file's again): a new version, so what imports it next runs it.
    void change(const std::filesystem::path& file, std::optional<std::string> text);
    [[nodiscard]] std::vector<std::filesystem::path> loaded() const;
    [[nodiscard]] std::vector<std::filesystem::path> dependents(const std::filesystem::path& file) const;  // those that import it, any way

    [[nodiscard]] std::size_t memory() const;
    [[nodiscard]] bool running() const noexcept;  // its JavaScript is on the stack

    struct Impl;

private:
    std::shared_ptr<Impl> impl_;
};

}  // namespace mlibs::ts
