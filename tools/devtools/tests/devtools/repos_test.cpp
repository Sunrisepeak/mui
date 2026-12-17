// mlibs.devtools.repos: a repository's path found in a tree — through the table in mui (a directory taken file by file
// nearer than a project's repository/ above it), as it is in the repository of its own, beside it for a lower one.
import std;
import mcpplibs.mtest;
import mlibs.devtools.repos;

using namespace mcpplibs::mtest;
namespace repos = mlibs::devtools::repos;

namespace {

std::filesystem::path scratch(std::string_view name) {
    auto at = std::filesystem::temp_directory_path() / std::format("mlibs-devtools-repos-{}-{}", name, std::random_device{}());
    std::filesystem::create_directories(at);
    return at;
}

}  // namespace

static UTest cases{"devtools.repos", [] {
    "the other way: an exact mapping, then the directory a path's files all come from, then the nearest that holds it"_test = [] {
        repos::Table table;
        table.repositories.push_back({.name = "gongfu",
                                      .paths = {{"projects/gongfu/mcpp.toml", "modules/gongfu/mcpp.toml"},
                                                {"projects/gongfu/src", "modules/gongfu/src"},
                                                {"projects/gongfu/repository", ""},
                                                {"projects/gongfu/README.md", "README.md"}}});
        expect(table.origin("gongfu", "README.md") == std::optional<std::string>("projects/gongfu/README.md"));
        expect(table.origin("gongfu", "modules/gongfu") == std::optional<std::string>("projects/gongfu")) << "file by file: the directory they come from";
        expect(table.origin("gongfu", "modules/gongfu/src/a.cpp") == std::optional<std::string>("projects/gongfu/src/a.cpp"));
        expect(table.origin("gongfu", "modules/README.md") == std::optional<std::string>("projects/gongfu/repository/modules/README.md"))
            << "the repository's own files under repository/";
        expect(!table.origin("nobody", "x").has_value());
    };

    "a repository of its own: its own paths as they are, a lower repository's beside it"_test = [] {
        const auto root = scratch("own");
        std::ofstream(root / "site.project.xdef.ts") << "export default {};\n";
        expect(repos::in_tree(root, "site", "docs/a.md") == root / "docs/a.md");
        expect(repos::in_tree(root, "omui", "examples/x.ts") == root.parent_path() / "omui" / "examples/x.ts");
        expect(repos::in_tree(root / ".", "omui", "x") == root.parent_path() / "omui" / "x") << "the root spelled with a trailing dot";
        std::error_code error;
        std::filesystem::remove_all(root, error);
    };
}};
