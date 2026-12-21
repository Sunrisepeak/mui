// mlibs.schema.tool — a declaration evaluated and its outputs (see tool.cppm).
module mlibs.schema.tool;

import std;
import mcpplibs.os;
import mlibs.ts;
import mlibs.xdef;
import mlibs.xdef.tool;

namespace mlibs::schema::tool {

std::expected<Schema, std::vector<std::string>> read_file(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::utf8(file.filename());
    const auto parsed = mlibs::xdef::parse_name(name);
    if (parsed && parsed->extension == "ts") {
        std::string snapshot;
        if (const auto workspace = mlibs::xdef::workspace_of(file)) {
            auto registry = mlibs::xdef::Registry::read(*workspace);
            if (!registry) return std::unexpected(std::vector<std::string>{registry.error()});
            auto text = mlibs::xdef::snapshot(file, *registry);
            if (!text) return std::unexpected(std::vector<std::string>{std::format("{}: {}", name, text.error().message)});
            snapshot = std::move(*text);
        } else {
            constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"schema", 1}};
            const auto data = mlibs::ts::evaluate(file, {.modules = {{"mlibs/define", mlibs::ts::define_module(kinds)}}});
            if (!data) return std::unexpected(std::vector<std::string>{std::format("{}: {}", name, data.error().message)});
            if (data->kind != "schema")
                return std::unexpected(std::vector<std::string>{std::format("{}: its default export is a `{}`, not defineSchema(…) from \"mlibs/define\"", name, data->kind)});
            snapshot = data->snapshot();
        }
        return Schema::read(snapshot, name);
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::unexpected(std::vector<std::string>{std::format("{}: cannot be read", name)});
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return Schema::read(text, name);
}

std::vector<std::pair<std::filesystem::path, std::string>> outputs(const Schema& schema, const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::utf8(file.filename());
    const auto parsed = mlibs::xdef::parse_name(name);
    const std::string stem = parsed ? parsed->name : name;
    const auto directory = file.parent_path() / mcpplibs::os::fs::from_utf8(std::string(schema.generated()));
    return {
        {directory / "schema.cppm", schema.emit_cpp(name)},
        {file.parent_path() / mcpplibs::os::fs::from_utf8(stem + ".schema.d.ts"), schema.emit_declarations()},
    };
}

}  // namespace mlibs::schema::tool
