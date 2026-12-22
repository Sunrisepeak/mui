// mlibs.project: the layout every project keeps (D-422), what a file is, what a project starts from.
module mlibs.project;

import std;

namespace mlibs::project {

std::span<const Directory> layout() {
    static const std::array<Directory, 7> standard{{
        {"src", Holds::code, "the project's code"},
        {"assets", Holds::data, "material: pictures, sounds, models, fonts, each with its source and licence"},
        {"data", Holds::data, "definitions, configuration, tables and texts"},
        {"tests", Holds::code, "cases, and beside them what they are held to"},
        {"plugins", Holds::code, "the project's own plugins, each a project with this layout"},
        {"out", Holds::made, "what is made from the rest; not kept in the repository"},
        {".mstudio", Holds::own, "the workbench's: its layout, its history, its plugins' state"},
    }};
    return standard;
}

Holds kind_of(std::string_view file) noexcept {
    if (file.contains(".xdef.")) return Holds::data;
    constexpr std::array<std::string_view, 16> written{".ts", ".tsx", ".js", ".mjs", ".cpp", ".cppm", ".cc", ".c", ".h", ".hpp", ".mcpp", ".slang", ".wgsl", ".glsl", ".frag", ".vert"};
    return std::ranges::any_of(written, [&](std::string_view suffix) { return file.ends_with(suffix); }) ? Holds::code : Holds::data;
}

const Directory* directory_of(const Package& package, std::string_view file) {
    const Directory* found = nullptr;
    const auto       look = [&](std::span<const Directory> all) {
        for (const Directory& one : all)
            if (file.starts_with(one.name) && file.size() > one.name.size() && file[one.name.size()] == '/' && (!found || one.name.size() > found->name.size())) found = &one;
    };
    look(layout());
    look(package.directories);  // its own may be inside one of the layout's: the nearer says
    return found;
}

std::expected<Entry, std::string> entry_of(const Package& package, std::string_view wanted) {
    if (const auto named = std::ranges::find(package.entries, wanted, &Entry::name); named != package.entries.end()) return *named;
    const auto mark = wanted.find('#');
    Entry      out{.name = std::string(wanted), .file = std::string(wanted.substr(0, mark)), .value = mark == std::string_view::npos ? std::string() : std::string(wanted.substr(mark + 1))};
    if (std::ranges::contains(package.files, out.file)) return out;
    std::string names;
    for (const Entry& one : package.entries) names += (names.empty() ? "" : ", ") + one.name;
    return std::unexpected(std::format("`{}` is no entry of {} and no file in it; its entries: {}", wanted, package.name.empty() ? "the project" : package.name,
                                       names.empty() ? "none ([package.metadata.openmui.entries] names them)" : names));
}

}  // namespace mlibs::project
