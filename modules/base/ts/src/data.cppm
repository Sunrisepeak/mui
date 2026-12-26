// mlibs.ts:data — a declared data module to the JSON it stands for (D-139, D-209: TS in, data out). Code,
// config and data are one language; the tools read the evaluated JSON, the canonical form.
//
//     // button.contract.xdef.ts
//     import { defineContract } from "openmui/define";
//     export default defineContract({ button: { role: "button", … } });
//
// The module runs on a script host of its own (:host) with the language alone, so it gives the same answer every time
// and stops: no Date, no Math.random, no WeakRef, no I/O; memory and time are bounded. It imports the named modules its options give
// (a kind's define module, written by the kind's owner: this package knows no kind) and its own files by path,
// inside `root`. The export asked for (its default, or the one named) must be a `{ kind, value }` — what a define function gives — holding data
// only (objects, arrays, strings, finite numbers, booleans, null): a function, undefined, NaN or a cycle is a
// problem at its JSON pointer.
export module mlibs.ts:data;

import std;
import :error;
import :host;  // script_stack

export namespace mlibs::ts {

// A module a data module imports by name (`"openmui/define"`): its JavaScript.
struct NamedModule {
    std::string name;
    std::string source;
};

struct DataOptions {
    std::filesystem::path root;                   // imports by path stay inside it (empty: the module's directory)
    std::size_t memory_bytes = 64 * 1024 * 1024;  // the heap it may use
    std::size_t stack_bytes = script_stack();     // the stack its calls may use, deeper is a problem
    std::chrono::milliseconds time{2000};         // how long it may run
    std::vector<NamedModule> modules;             // what it may import by name
    std::string exported = "default";             // which of its exports is asked for
    std::map<std::filesystem::path, std::string> texts;  // a file's text in place of the file's: a write in flight
    bool calls = false;  // a project's contents say in which calls each object and list was made (`Export::called`)
};

// What a module exports, as it is written: `src/film.ts` (its default export), `src/film.ts#teaser`.
struct Address {
    std::filesystem::path file;
    std::string exported = "default";
};
[[nodiscard]] Address address_of(std::string_view written);

// What a data module evaluated to: the define function's kind ("contract", "ops", "matter" …), its format
// identifier ("ops@1", D-209: the kind's major version, which its define function writes) and the value as
// JSON text (keys in the module's order).
struct Data {
    std::string kind;
    std::string json;
    std::string format;

    // The snapshot in its canonical form: `{"$format":"<kind>@<major>","<kind>":value}` and a line break.
    [[nodiscard]] std::string snapshot() const;
};

// A kind a define module defines, and its major version.
struct DefinedKind {
    std::string_view name;
    int major = 1;
};

// A data module's file (TypeScript, or JavaScript); a problem as `file:line:column: text` where it has a place.
[[nodiscard]] std::expected<Data, TsFailure> evaluate(const std::filesystem::path& file, const DataOptions& options = {});
// A data module's source; `name` names it in problems and is where its imports by path are found from.
[[nodiscard]] std::expected<Data, TsFailure> evaluate_source(std::string_view source, std::string_view name, const DataOptions& options = {});

// ── a project's content (D-425) ──

// A value an export holds from another export, as it is (a film's shot): where in it, and whose.
struct Held {
    std::string pointer;  // "/from/cut/3/animation"
    std::string address;  // "src/shots/walk.ts#walk"
};

// One content export — a `{ kind, value }` — of a project.
struct Export {
    std::string address;         // its file from the root and its name: "src/shots/walk.ts#walk", "src/film.ts" (default)
    std::filesystem::path file;  // where it is defined: a file that re-exports it does not list it again
    std::string name;            // "default" for the default export
    Data data;                   // its JSON empty where it has a problem
    std::string problem;         // why its value is not data, at its pointer; the other exports are read all the same
    std::vector<Held> held;      // what it holds from others: an edit there, an outline line, leads to their modules
    // What made each object and list of its value, as its JSON has them in order, a held one and what is in it left out:
    // which of `Contents::literals`, from 1 (0: none of the project's, an owner's function made it).
    std::vector<std::uint32_t> made;
    // And, where it was asked for, the calls each was made in: which of `Contents::calls`, from 1 (0: in none, its module
    // made it as it ran). As long as `made`.
    std::vector<std::uint32_t> called;
};

// A number a module gives to the interface to turn (`knob("pace", 1.15, { min: 0.5, max: 2 })` of "mlibs/knob"): the
// value stays written where it is, at the call.
struct Knob {
    std::string name;
    double value = 0;
    std::optional<double> min, max, step;
    std::string file;                    // from the root
    std::uint32_t line = 0, column = 0;  // of the call, in the source as written
};

// An object or a list written in a module: its file from the root, and where its bracket stands in the file's text.
struct Literal {
    std::string file;
    std::size_t offset = 0;
};

struct Contents {
    std::vector<Export> exports;               // by address
    std::vector<std::filesystem::path> files;  // every file the entries reach: a change of one asks for them again
    std::vector<Knob> knobs;                   // by file and line; a name is one knob of its file
    std::vector<Literal> literals;             // of the files, as they ran (none: they were not told apart)
    std::vector<std::vector<CalledAt>> calls;  // the calls something was made in, the innermost first; files from the root
};

// Every content export of the entries and of every file they reach, in one run of one host: each module evaluated once,
// a held value known by being the very value another export gives. `options.root` is the project's directory (empty:
// the first entry's); addresses are from it. Error: a module does not evaluate (a syntax or an import is wrong, it
// throws, it runs out of its time).
//
// Each object and list of the data is known by the literal that made it, whatever functions it went through (D-449): the
// files run with their literals told apart (`source::marked`), and where one does not run so, as they are.
[[nodiscard]] std::expected<Contents, TsFailure> contents(std::span<const std::filesystem::path> entries, const DataOptions& options = {});

// A define module's JavaScript: `export const define<Kind> = …` for each kind, each giving
// `{ kind, format, value }` (the format `<kind>@<major>`).
[[nodiscard]] std::string define_module(std::span<const DefinedKind> kinds);

}  // namespace mlibs::ts
