// Data modules (mlibs.ts:data): evaluated on a script host of their own (:host) with the language alone, so each gives
// the same answer every time (no Date, no Math.random, no WeakRef, no I/O), bounded in memory, stack and time; imports
// are the named modules the options give (a kind's define module) and the module's own files inside its root. And a
// define module's JavaScript, the same for every owner's kinds.
module mlibs.ts;

import std;
import mcpplibs.os;
import mlibs.quote;
import mlibs.trace.api;

namespace mlibs::ts {

namespace {

// Run before the module: Math.random goes, and the check of what it exports.
constexpr std::string_view setup = R"js(
Math.random = () => { throw new Error("Math.random is not here: a data module gives the same data every time"); };
// What is not plain data is refused at its pointer. `other` may take a value off the walk (true): it is given the
// value and what forms its pointer — formed only where it is asked for, so a large value costs no strings.
globalThis.__check = (root, other) => {
  const seen = new Set(), at = [];
  const path = () => at.reduce((whole, key) => `${whole}/${String(key).replaceAll("~", "~0").replaceAll("/", "~1")}`, "");
  const refuse = (why) => { throw new TypeError(`${path() || "/"}: ${why}`); };
  // Gone through without a call a level: a view is nested deep, and a script's stack is small (64 KB in a page).
  const way = [];  // the objects and lists `value` is within: each with its keys (a list's are its places) and the next
  const look = (value) => {
    switch (typeof value) {
      case "string":
      case "boolean":
        return;
      case "number":
        if (!Number.isFinite(value)) refuse(`${value} is not a number data holds`);
        return;
      case "object": {
        if (value === null) return;
        if (other !== undefined && other(value, path)) return;
        if (seen.has(value)) refuse("the value holds itself");
        seen.add(value);
        const list = Array.isArray(value), prototype = Object.getPrototypeOf(value);
        if (!list && prototype !== Object.prototype && prototype !== null) refuse(`a ${value.constructor?.name ?? "object"} is not plain data`);
        const keys = list ? undefined : Object.keys(value);
        way.push({ value, keys, count: list ? value.length : keys.length, next: 0, inside: false });
        return;
      }
      default:
        refuse(`${value === undefined ? "undefined" : "a " + typeof value} is not data`);
    }
  };
  look(root);
  while (way.length > 0) {
    const here = way[way.length - 1];
    if (here.inside) at.pop(), here.inside = false;
    if (here.next === here.count) { seen.delete(here.value); way.pop(); continue; }
    const key = here.keys === undefined ? here.next : here.keys[here.next];
    ++here.next;
    if (here.keys === undefined && !(key in here.value)) continue;  // a hole
    at.push(key), here.inside = true;
    look(here.value[key]);
  }
};
globalThis.__declaredData = (result) => {
  globalThis.__check(result.value);
  return JSON.stringify(result.value);
};
// The export asked for as the host reads it: its kind, its format and its data, apart by NUL.
globalThis.__declaredExport = (exports) => {
  const made = (one) => one !== null && typeof one === "object" && typeof one.kind === "string" && "value" in one;
  const asked = globalThis.__exported, result = exports[asked];
  if (!made(result)) {
    const names = Object.keys(exports).filter((name) => made(exports[name]));
    throw new TypeError(names.length === 0
      ? `the ${asked === "default" ? "default export" : `export \`${asked}\``} is not a define…() result: export default defineContract({ … })`
      : `${asked === "default" ? "its default export holds no content" : `it exports no \`${asked}\``}: what it does export is ${names.join(", ")}`);
  }
  const json = globalThis.__declaredData(result);
  return `${result.kind}\u0000${typeof result.format === "string" ? result.format : ""}\u0000${json}`;
};
// The literal that made an object or a list, by its number: what a module's literals are handed to (`source::marked`).
// Where the calls are asked for, the host is there to say which it was made in (`__called`).
const literals = new WeakMap(), calls = new WeakMap();
globalThis.__made = (number, value) => {
  literals.set(value, number);
  if (globalThis.__called !== undefined) calls.set(value, globalThis.__called());
  return value;
};
// "mlibs/knob": the value itself; the host is told of it and of where it is asked.
globalThis.__knob = (name, value, options = {}) => {
  if (typeof name !== "string" || name === "") throw new TypeError("knob(name, value): a name and a number");
  if (!Number.isFinite(value)) throw new TypeError(`knob "${name}": its value is a number written there, not ${value}`);
  const { min, max, step } = options;
  globalThis.__knobbed(name, value, min ?? NaN, max ?? NaN, step ?? NaN);
  return value;
};
// Every content export of `__modules` ([file, exports], a file before those that import it): each once, where it is
// defined, with what it holds of the others — known by identity — and which literal made each object and list of its own.
// Fields apart by NUL.
globalThis.__declaredContents = () => {
  const made = (one) => one !== null && typeof one === "object" && typeof one.kind === "string" && "value" in one;
  const owner = new Map(), listed = [];
  for (const [file, exports] of globalThis.__modules) {
    for (const name of Object.keys(exports).sort((a, b) => (b === "default") - (a === "default"))) {
      const result = exports[name];
      if (!made(result) || owner.has(result) || !/^[A-Za-z0-9_$]+$/.test(name)) continue;
      owner.set(result, listed.length);
      if (result.value !== null && typeof result.value === "object" && !owner.has(result.value)) owner.set(result.value, listed.length);
      listed.push({ file, name, result });
    }
  }
  // Each export's value walked once: where it holds another's value it is that one's walk that checks it.
  const checked = [];
  const check = (index) => {
    if (checked[index] !== undefined) return checked[index];
    const state = (checked[index] = { problem: "/: the value holds itself", held: [], made: [], called: [] });  // while it is walked
    try {
      globalThis.__check(listed[index].result.value, (value, path) => {
        const from = owner.get(value);
        if (from === undefined || from === index) {
          state.made.push(literals.get(value) ?? 0);
          state.called.push(calls.get(value) ?? 0);
          return false;
        }
        const at = path();
        state.held.push(at, from);
        if (value === listed[from].result) globalThis.__check({ ...value, value: null });
        const theirs = check(from).problem;
        if (theirs !== "") throw new TypeError(at + (theirs.startsWith("/:") ? theirs.slice(1) : theirs));
        return true;
      });
      state.problem = "";
    } catch (thrown) {
      state.problem = String(thrown.message ?? thrown);
    }
    return state;
  };
  const fields = [listed.length];
  listed.forEach(({ file, name, result }, index) => {
    const { problem, held, made, called } = check(index);
    const json = problem === "" ? JSON.stringify(result.value) : "";
    fields.push(file, name, result.kind, typeof result.format === "string" ? result.format : "", problem, json, made.join(","), called.join(","), held.length / 2, ...held);
  });
  return fields.map((field) => String(field).replaceAll("\u0000", "\\u0000")).join("\u0000");
};
)js";

constexpr std::string_view knob_module = "export const knob = globalThis.__knob;\n";  // as typescript/knob.js

// The host's modules, and "mlibs/knob" (an owner's of the same name in the options takes its place): each knob asked is
// kept in `knobs`, its file from `root`.
void add_modules(Host& host, const std::vector<NamedModule>& modules, std::vector<Knob>& knobs, const std::filesystem::path& root) {
    host.module("mlibs/knob", std::string(knob_module));
    for (const auto& module : modules) host.module(module.name, module.source);
    host.add("", "__knobbed", 5, [&knobs, root](Call& call) -> Answer {
        const auto at = call.at();
        if (!at) return Value();
        Knob one{.name = call.text(0), .value = call.number(1)};
        const auto bound = [&](std::size_t index) {
            const double value = call.number(index);
            return std::isfinite(value) ? std::optional<double>(value) : std::nullopt;
        };
        one.min = bound(2), one.max = bound(3), one.step = bound(4);
        one.file = mcpplibs::os::fs::generic_utf8(mcpplibs::os::fs::from_utf8(at->file).lexically_relative(root));
        one.line = at->line, one.column = at->column;
        for (const Knob& kept : knobs)
            if (kept.name == one.name && kept.file == one.file) {
                if (kept.line == one.line && kept.column == one.column) return Value();  // the same place asked again
                return std::unexpected(std::format("knob \"{}\" is at {}:{} already: one name is one knob of a file", one.name, kept.file, kept.line));
            }
        knobs.push_back(std::move(one));
        return Value();
    });
}

// The named modules its options give, and the module's own files inside its root.
Modules inside(std::filesystem::path root, const std::vector<NamedModule>& modules) {
    std::string named;
    for (const auto& one : modules) named += std::format("{}\"{}\"", named.empty() ? "" : ", ", one.name);
    return {.root = std::move(root),
            .refusal = [named](std::string_view name) {
                return std::format("a data module imports {}{}its own files inside its directory, not `{}`", named, named.empty() ? "" : " and ", name);
            },
            .missing = [](std::string_view name) { return std::format("no module `{}`", name); },
            .named = {}};
}

std::unexpected<TsFailure> failed(const ScriptError& error) {
    return std::unexpected(TsFailure{error.unfinished ? TsError::unfinished : TsError::evaluation_failed, error.text()});
}

bool identifier(std::string_view name) {
    return !name.empty() && std::ranges::all_of(name, [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '$'; });
}

std::expected<Data, TsFailure> run(Host& host, const std::string& code, const std::string& name, const std::string& exported) {
    if (!identifier(exported)) return std::unexpected(TsFailure{TsError::evaluation_failed, std::format("`{}` names no export", exported)});
    if (auto prepared = host.prepare(std::format("{}globalThis.__exported = \"{}\";\n", setup, exported), "<setup>"); !prepared) return failed(prepared.error());
    const auto module = host.run(code, name);
    if (!module) return failed(module.error());
    const auto read = host.call_with_exports("__declaredExport", *module);
    if (!read) return failed(read.error());
    const std::size_t kind = read->find('\0'), format = read->find('\0', kind + 1);
    return Data{read->substr(0, kind), read->substr(format + 1), read->substr(kind + 1, format - kind - 1)};
}

// The files (from the root) imported by a module of the host's, their exports left in `__modules` in that order.
std::expected<void, TsFailure> imported(Host& host, std::span<const std::string> files, const std::string& name) {
    std::string code, list;
    for (std::size_t index = 0; index < files.size(); ++index) {
        code += std::format("import * as m{} from {};\n", index, mlibs::quote::json("./" + files[index]));
        list += std::format("[{}, m{}],", mlibs::quote::json(files[index]), index);
    }
    code += std::format("globalThis.__modules = [{}];\n", list);
    if (const auto run = host.run(code, name); !run) return failed(run.error());
    return {};
}

}  // namespace

namespace {

// What was put into a file's lines as its literals were marked: from each place on, the columns are so much further.
struct Shifted {
    struct Put {
        std::uint32_t line = 0, column = 0, size = 0;
    };
    std::vector<Put> puts;  // in order

    Shifted(std::string_view code, std::span<const std::pair<std::size_t, std::size_t>> added) {
        std::uint32_t line = 1;
        std::size_t start = 0, at = 0;
        for (const auto& [offset, size] : added) {
            for (; at < offset; ++at)
                if (code[at] == '\n') ++line, start = at + 1;
            puts.push_back({line, static_cast<std::uint32_t>(offset - start + 1), static_cast<std::uint32_t>(size)});
        }
    }
    // A column of the code as it ran, in the file as it is written.
    [[nodiscard]] std::uint32_t column(std::uint32_t line, std::uint32_t column) const {
        std::uint32_t further = 0;
        for (const Put& put : puts)
            if (put.line == line && column >= put.column + further + put.size) further += put.size;
        return column - further;
    }
};

std::expected<Contents, TsFailure> contents(std::span<const std::filesystem::path> entries, const DataOptions& options, bool marked) {
    std::error_code error;
    const auto absolute = [&](const std::filesystem::path& path) { return std::filesystem::absolute(path, error).lexically_normal(); };
    const auto root = options.root.empty() ? absolute(entries.front()).parent_path() : absolute(options.root);
    Contents out;
    std::map<std::string, Shifted, std::less<>> shifted;
    Modules modules = inside(root, options.modules);
    if (marked)
        modules.prepared = [&](std::string_view file, std::string code) {
            auto with = source::marked(code, out.literals.size() + 1);
            if (!with) return code;
            const std::string name = mcpplibs::os::fs::generic_utf8(mcpplibs::os::fs::from_utf8(file).lexically_relative(root));
            for (const std::size_t offset : with->literals) out.literals.push_back({name, offset});
            shifted.insert_or_assign(name, Shifted(code, with->added));
            return std::move(with->code);
        };
    Host host(Language::plain, {.time = options.time, .memory_bytes = options.memory_bytes, .stack_bytes = options.stack_bytes}, std::move(modules));
    add_modules(host, options.modules, out.knobs, root);
    std::map<std::vector<std::tuple<std::string, std::string, std::uint32_t, std::uint32_t>>, std::int64_t> told;  // each way of calls once
    if (marked && options.calls)
        host.add("", "__called", 0, [&](Call& call) -> Answer {
            std::vector<std::tuple<std::string, std::string, std::uint32_t, std::uint32_t>> way;
            for (CalledAt& one : call.called_from()) way.emplace_back(std::move(one.function), std::move(one.at.file), one.at.line, one.at.column);
            if (way.size() < 2) return Value(std::int64_t{0});
            way.erase(way.begin());  // the literal's own place
            return Value(told.try_emplace(std::move(way), static_cast<std::int64_t>(told.size()) + 1).first->second);
        });
    for (const auto& [file, text] : options.texts) host.change(absolute(file), text);
    if (auto prepared = host.prepare(setup, "<setup>"); !prepared) return failed(prepared.error());
    const auto from_root = [&](const std::filesystem::path& file) { return mcpplibs::os::fs::generic_utf8(file.lexically_relative(root)); };
    const std::string base = mcpplibs::os::fs::generic_utf8(root);
    std::vector<std::string> asked;
    for (const auto& entry : entries) asked.push_back(from_root(absolute(entry)));
    if (auto run = imported(host, asked, base + "/<entries>"); !run) return std::unexpected(std::move(run.error()));
    // What they reach, the deeper first: a file that re-exports has fewer that import it than the one that defines.
    std::vector<std::pair<std::size_t, std::filesystem::path>> reached;
    for (auto& file : host.loaded()) reached.emplace_back(host.dependents(file).size(), std::move(file));
    std::ranges::stable_sort(reached, std::greater{}, [](const auto& one) { return one.first; });
    std::vector<std::string> files;
    for (const auto& [count, file] : reached) {
        files.push_back(from_root(file));
        out.files.push_back(file);
    }
    std::ranges::sort(out.files);
    if (auto run = imported(host, files, base + "/<exports>"); !run) return std::unexpected(std::move(run.error()));
    const auto read = host.call_global("__declaredContents", {});
    if (!read) return failed(read.error());
    std::string_view rest = *read;
    const auto field = [&] {
        const std::size_t end = rest.find('\0');
        const std::string_view one = rest.substr(0, end);
        rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
        return std::string(one);
    };
    const auto number = [&] {
        const std::string text = field();
        std::size_t value = 0;
        std::from_chars(text.data(), text.data() + text.size(), value);
        return value;
    };
    out.exports.resize(number());
    std::vector<std::vector<std::pair<std::string, std::size_t>>> held(out.exports.size());
    for (std::size_t index = 0; index < out.exports.size(); ++index) {
        Export& one = out.exports[index];
        const std::string file = field();
        one.name = field();
        one.data.kind = field();
        one.data.format = field();
        one.problem = field();
        one.data.json = field();
        const auto numbers = [&](std::vector<std::uint32_t>& into, bool wanted) {
            for (const auto part : std::views::split(field(), ',')) {
                std::uint32_t value = 0;
                std::from_chars(part.data(), part.data() + part.size(), value);
                if (wanted && !part.empty()) into.push_back(value);
            }
        };
        numbers(one.made, marked);
        numbers(one.called, marked && options.calls);
        one.file = root / mcpplibs::os::fs::from_utf8(file);
        one.address = one.name == "default" ? file : std::format("{}#{}", file, one.name);
        for (std::size_t left = number(); left > 0; --left) {
            std::string pointer = field();
            const std::size_t from = number();
            held[index].emplace_back(std::move(pointer), from);
        }
    }
    for (std::size_t index = 0; index < out.exports.size(); ++index)
        for (auto& [pointer, from] : held[index]) out.exports[index].held.push_back({std::move(pointer), out.exports.at(from).address});
    std::ranges::sort(out.exports, {}, &Export::address);
    out.calls.resize(told.size());
    for (const auto& [way, index] : told)
        for (const auto& [function, file, line, column] : way) {
            Position at{.file = from_root(mcpplibs::os::fs::from_utf8(file)), .line = line, .column = column};
            if (const auto added = shifted.find(at.file); added != shifted.end()) at.column = added->second.column(line, column);
            out.calls[static_cast<std::size_t>(index) - 1].push_back({function, std::move(at)});
        }
    for (Knob& knob : out.knobs)
        if (const auto file = shifted.find(knob.file); file != shifted.end()) knob.column = file->second.column(knob.line, knob.column);
    std::ranges::sort(out.knobs, {}, [](const Knob& knob) { return std::tie(knob.file, knob.line, knob.column); });
    return out;
}

}  // namespace

std::expected<Contents, TsFailure> contents(std::span<const std::filesystem::path> entries, const DataOptions& options) {
    const mlibs::trace::Span span("ts.contents", "mlibs.ts");
    if (entries.empty()) return Contents{};
    std::string what = "contents";
    std::error_code error;
    for (const auto& entry : entries) what += "\n" + mcpplibs::os::fs::generic_utf8(std::filesystem::absolute(entry, error).lexically_normal());
    const kept::Asked asked{.what = std::move(what), .text = {}, .options = options};
    if (auto held = kept::contents(asked)) return std::move(*held);
    // What fails is told as the files are written: read again as they are.
    if (auto read = contents(entries, options, true)) {
        kept::keep(asked, *read);
        return read;
    }
    return contents(entries, options, false);
}

Address address_of(std::string_view written) {
    const auto mark = written.rfind('#');
    if (mark == std::string_view::npos || !written.substr(0, mark).ends_with(".ts")) return {.file = mcpplibs::os::fs::from_utf8(written)};
    return {.file = mcpplibs::os::fs::from_utf8(written.substr(0, mark)), .exported = std::string(written.substr(mark + 1))};
}

std::expected<Data, TsFailure> evaluate(const std::filesystem::path& file, const DataOptions& options) {
    // Opened in the long spelling (`extended`): on Windows a file deep in a project passes the 260 characters a name
    // may otherwise have.
    const auto source = mcpplibs::os::fs::read(mcpplibs::os::fs::extended(file));
    if (!source) return std::unexpected(TsFailure{TsError::unreadable, "it cannot be read", mcpplibs::os::fs::utf8(file)});
    std::error_code error;
    const auto absolute = std::filesystem::absolute(file, error);
    // Named with `/` (generic) everywhere: QuickJS finds a relative import's base at the name's last `/`,
    // so on Windows a `\`-separated name would make `./shared` no path at all.
    return evaluate_source(*source, mcpplibs::os::fs::generic_utf8(error ? file : absolute), options);
}

std::expected<Data, TsFailure> evaluate_source(std::string_view source, std::string_view name, const DataOptions& options) {
    const kept::Asked asked{.what = std::string(name), .text = source, .options = options};
    if (auto held = kept::data(asked)) return std::move(*held);
    const mlibs::trace::Span span("ts.evaluate", "mlibs.ts");
    auto code = compile_source(source, name);
    if (!code) return std::unexpected(code.error());
    const auto path = mcpplibs::os::fs::from_utf8(name).lexically_normal();
    const auto root = options.root.empty() ? path.parent_path() : options.root.lexically_normal();
    std::vector<Knob> knobs;  // one export's evaluation says none: `contents` does
    Host host(Language::plain, {.time = options.time, .memory_bytes = options.memory_bytes, .stack_bytes = options.stack_bytes},
              inside(root, options.modules));
    add_modules(host, options.modules, knobs, root);
    for (const auto& [file, text] : options.texts) host.change(file.lexically_normal(), text);
    auto result = run(host, *code, mcpplibs::os::fs::generic_utf8(path), options.exported);  // `/`-named: see evaluate()
    if (!result) {
        result.error().where = std::string(name);
        return std::unexpected(std::move(result.error()));
    }
    std::vector<std::filesystem::path> reached = host.loaded();
    std::erase(reached, path);  // its own text is `source`
    kept::keep(asked, *result, reached);
    return result;
}

std::string define_module(std::span<const DefinedKind> kinds) {
    // A function in a value is data as its source text (`{"$function": "each(e) { … }"}`): what it says is its reader's
    // to read (a behaviour's restricted subset, D-389); it never runs here.
    // A value that holds itself is left as it is, for the check to say where. Gone through without a call a level: a view
    // is nested deep, and a script's stack is small (64 KB in a page).
    std::string out =
        "const held = Symbol();\n"
        "const opens = (value) => value !== null && typeof value === \"object\" && (Array.isArray(value) || Object.getPrototypeOf(value) === Object.prototype);\n"
        "const leaf = (value) => (typeof value === \"function\" ? { $function: String(value) } : value);\n"
        "const put = (to, key, value) => { if (key === \"__proto__\") Object.defineProperty(to, key, { value, writable: true, enumerable: true, configurable: true }); else to[key] = value; };\n"
        "const data = (whole) => {\n"
        "  if (!opens(whole)) return leaf(whole);\n"
        "  const way = [];\n"
        "  const within = new Set();\n"
        "  const into = (from) => {\n"
        "    if (within.has(from)) throw held;\n"
        "    within.add(from);\n"
        "    const to = Array.isArray(from) ? new Array(from.length) : {};\n"
        "    way.push({ from, to, keys: Object.keys(from), next: 0 });\n"
        "    return to;\n"
        "  };\n"
        "  const out = into(whole);\n"
        "  while (way.length > 0) {\n"
        "    const here = way[way.length - 1];\n"
        "    if (here.next === here.keys.length) { within.delete(here.from); way.pop(); continue; }\n"
        "    const key = here.keys[here.next++], value = here.from[key];\n"
        "    put(here.to, key, opens(value) ? into(value) : leaf(value));\n"
        "  }\n"
        "  return out;\n"
        "};\n"
        "const as_data = (value) => { try { return data(value); } catch (thrown) { if (thrown === held) return value; throw thrown; } };\n"
        "const define = (kind, format) => (value) => Object.freeze({ kind, format, value: as_data(value) });\n";
    for (const auto& kind : kinds) {
        std::string name(kind.name);
        if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = static_cast<char>(name[0] - 'a' + 'A');
        out += std::format("export const define{} = define(\"{}\", \"{}@{}\");\n", name, kind.name, kind.name, kind.major);
    }
    return out;
}

std::string Data::snapshot() const {
    return format.empty() ? std::format("{{\"{}\":{}}}\n", kind, json) : std::format("{{\"$format\":\"{}\",\"{}\":{}}}\n", format, kind, json);
}

}  // namespace mlibs::ts
