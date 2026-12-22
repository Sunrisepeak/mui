// Data modules (mlibs.ts:data): evaluated on a script host of their own (:host) with the language alone, so each gives
// the same answer every time (no Date, no Math.random, no WeakRef, no I/O), bounded in memory, stack and time; imports
// are the named modules the options give (a kind's define module) and the module's own files inside its root. And a
// define module's JavaScript, the same for every owner's kinds.
module mlibs.ts;

import std;
import mcpplibs.os;

namespace mlibs::ts {

namespace {

// Run before the module: Math.random goes, and the check of what it exports.
constexpr std::string_view setup = R"js(
Math.random = () => { throw new Error("Math.random is not here: a data module gives the same data every time"); };
globalThis.__declaredData = (result) => {
  const seen = new Set();
  const place = (path) => (path === "" ? "/" : path);
  const walk = (value, path) => {
    switch (typeof value) {
      case "string":
      case "boolean":
        return;
      case "number":
        if (!Number.isFinite(value)) throw new TypeError(`${place(path)}: ${value} is not a number data holds`);
        return;
      case "object": {
        if (value === null) return;
        if (seen.has(value)) throw new TypeError(`${place(path)}: the value holds itself`);
        seen.add(value);
        if (Array.isArray(value)) {
          value.forEach((item, index) => walk(item, `${path}/${index}`));
        } else {
          const prototype = Object.getPrototypeOf(value);
          if (prototype !== Object.prototype && prototype !== null)
            throw new TypeError(`${place(path)}: a ${value.constructor?.name ?? "object"} is not plain data`);
          for (const key of Object.keys(value)) walk(value[key], `${path}/${key.replaceAll("~", "~0").replaceAll("/", "~1")}`);
        }
        seen.delete(value);
        return;
      }
      default:
        throw new TypeError(`${place(path)}: ${value === undefined ? "undefined" : "a " + typeof value} is not data`);
    }
  };
  walk(result.value, "");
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
)js";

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

}  // namespace

Address address_of(std::string_view written) {
    const auto mark = written.rfind('#');
    if (mark == std::string_view::npos || !written.substr(0, mark).ends_with(".ts")) return {.file = mcpplibs::os::fs::from_utf8(written)};
    return {.file = mcpplibs::os::fs::from_utf8(written.substr(0, mark)), .exported = std::string(written.substr(mark + 1))};
}

std::expected<Data, TsFailure> evaluate(const std::filesystem::path& file, const DataOptions& options) {
    // Opened in the long spelling (`extended`): on Windows a file deep in a project passes the 260 characters a name
    // may otherwise have.
    std::ifstream in(mcpplibs::os::fs::extended(file), std::ios::binary);
    if (!in) return std::unexpected(TsFailure{TsError::unreadable, {}, mcpplibs::os::fs::utf8(file)});
    const std::string source{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::error_code error;
    const auto absolute = std::filesystem::absolute(file, error);
    // Named with `/` (generic) everywhere: QuickJS finds a relative import's base at the name's last `/`,
    // so on Windows a `\`-separated name would make `./shared` no path at all.
    return evaluate_source(source, mcpplibs::os::fs::generic_utf8(error ? file : absolute), options);
}

std::expected<Data, TsFailure> evaluate_source(std::string_view source, std::string_view name, const DataOptions& options) {
    auto code = compile_source(source, name);
    if (!code) return std::unexpected(code.error());
    const auto path = mcpplibs::os::fs::from_utf8(name).lexically_normal();
    Host host(Language::plain, {.time = options.time, .memory_bytes = options.memory_bytes, .stack_bytes = options.stack_bytes},
              inside(options.root.empty() ? path.parent_path() : options.root.lexically_normal(), options.modules));
    for (const auto& module : options.modules) host.module(module.name, module.source);
    auto result = run(host, *code, mcpplibs::os::fs::generic_utf8(path), options.exported);  // `/`-named: see evaluate()
    if (!result) {
        result.error().where = std::string(name);
        return std::unexpected(std::move(result.error()));
    }
    return result;
}

std::string define_module(std::span<const DefinedKind> kinds) {
    // A function in a value is data as its source text (`{"$function": "each(e) { … }"}`): what it says is its reader's
    // to read (a behaviour's restricted subset, D-389); it never runs here.
    // A value that holds itself is left as it is, for the check to say where.
    std::string out =
        "const held = Symbol();\n"
        "const data = (value, seen) => {\n"
        "  if (typeof value === \"function\") return { $function: String(value) };\n"
        "  if (value === null || typeof value !== \"object\") return value;\n"
        "  if (seen.has(value)) throw held;\n"
        "  seen.add(value);\n"
        "  const out = Array.isArray(value) ? value.map((item) => data(item, seen))\n"
        "    : Object.getPrototypeOf(value) === Object.prototype ? Object.fromEntries(Object.entries(value).map(([key, item]) => [key, data(item, seen)])) : value;\n"
        "  seen.delete(value);\n"
        "  return out;\n"
        "};\n"
        "const as_data = (value) => { try { return data(value, new Set()); } catch (thrown) { if (thrown === held) return value; throw thrown; } };\n"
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
