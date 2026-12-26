// mlibs.schema.tool — a schema's declaration (`<name>.schema.xdef.ts`) evaluated and turned into what its readers
// compile: the C++ partition `<module>:schema` and the TypeScript declarations (D-388). `schema-gen` is its program.
//
//     auto schema = mlibs::schema::tool::read_file("game.schema.xdef.ts");   // evaluated in its workspace, laid out
//     for (const auto& [path, text] : mlibs::schema::tool::outputs(*schema, "game.schema.xdef.ts")) …
export module mlibs.schema.tool;

import std;
export import mlibs.schema;

export namespace mlibs::schema::tool {

// The declaration in `file` — a data module evaluated with its workspace's define modules (outside one, with
// "mlibs/define"'s defineSchema alone), or its JSON snapshot — read and laid out. Error: every problem, each with its
// place.
[[nodiscard]] std::expected<Schema, std::vector<std::string>> read_file(const std::filesystem::path& file);
// The files to write for it, beside `file` in the directory it names (`generated`): `schema.cppm` and
// `<name>.schema.d.ts`.
[[nodiscard]] std::vector<std::pair<std::filesystem::path, std::string>> outputs(const Schema& schema, const std::filesystem::path& file);

}  // namespace mlibs::schema::tool
