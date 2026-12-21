// A define module's JavaScript (mlibs.ts:data): the same for every owner's kinds.
module mlibs.ts;

import std;

namespace mlibs::ts {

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
