// mlibs.devtools.repos: a repository's path found in a tree — through the table in the system's tree (a directory taken file by file
// nearer than a project's repository/ above it), as it is in the repository of its own, beside it for a lower one;
// the lower repositories a tree takes by git, found beside it, and their packages there.
import std;
import mcpplibs.mtest;
import mlibs.devtools.repos;
import mlibs.xdef.tool;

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

    "a repository outside the organisation names the account that acts on it; the others name none (EG5)"_test = [] {
        const auto root = scratch("account");
        // The table's kind as its owner declares it (mlibs.xdef's registry reads it from the root's manifest).
        std::ofstream(root / "mcpp.toml") << "[package]\nnamespace = \"mlibs\"\nname = \"devtools\"\n[package.metadata.openmui.xdef]\n"
                                              "kinds = { repos = 1 }\nmodules = { \"mlibs/devtools\" = [\"repos\"] }\n";
        std::ofstream(root / "system.repos.xdef.ts")
            << "import { defineRepos } from \"mlibs/devtools\";\nexport default defineRepos({ shared: [], external: {}, repos: ["
               "{ name: \"system\", paths: { \"system.repos.xdef.ts\": \"system.repos.xdef.ts\" } }, "
               "{ name: \"hanim\", account: \"Sunrisepeak\", paths: { \"hanim\": \"\" } }, { name: \"omui\", paths: { \"omui\": \"\" } }] });\n";
        const auto table = repos::read(root);
        expect(fatal(table.has_value() && table->has_value())) << (table ? "no table" : table.error());
        expect(fatal((*table)->find("hanim") != nullptr && (*table)->find("omui") != nullptr));
        expect((*table)->find("hanim")->account == "Sunrisepeak" && (*table)->find("omui")->account.empty());
        std::filesystem::remove_all(root);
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

    "the repositories below, by git: each beside the tree where its address names, and theirs in turn; a package found there"_test = [] {
        const auto parent = scratch("lower");
        const auto write = [&](const std::filesystem::path& file, std::string_view text) {
            std::filesystem::create_directories((parent / file).parent_path());
            std::ofstream(parent / file) << text;
        };
        const std::string revision(40, 'a');
        write("top/mcpp.toml", "[workspace]\nmembers = [\"tools/one\"]\n");
        write("top/tools/one/mcpp.toml", std::format("[package]\nname = \"one\"\n\n[dependencies]\nlow.pkg = {{ git = \"https://example.org/org/Low.git\", rev = \"{}\" }}\n", revision));
        write("low/mcpp.toml", "[workspace]\nmembers = [\"modules/*\"]\n");
        write("low/modules/pkg/mcpp.toml", std::format("[package]\nnamespace = \"low\"\nname = \"pkg\"\n\n[dependencies]\nopenlifa.openmui = {{ git = \"https://example.org/openlifa/openmui\", rev = \"{}\" }}\n", revision));
        write("spec/mcpp.toml", "[package]\nnamespace = \"openlifa\"\nname = \"openmui\"\n");

        const auto found = repos::lower(parent / "top");
        expect(found.has_value()) << (found ? "" : found.error());
        if (!found) return;
        expect(found->size() == 2U);
        if (found->size() == 2U) {
            expect((*found)[0].directory == "low") << "the address's last segment, in lower case";
            expect((*found)[0].state.starts_with("there, not a clone")) << "a directory that is no clone is left as it is";
            expect((*found)[1].directory == "spec") << "the specification as every tree names it, taken by the one below";
        }
        expect(mlibs::xdef::beside(parent / "top", "https://example.org/org/Low.git", "low.pkg") == std::optional(parent / "low/modules/pkg"));
        expect(!mlibs::xdef::beside(parent / "top", "https://example.org/org/Low.git", "low.other").has_value()) << "no member declares it";
        expect(!mlibs::xdef::beside(parent / "top", "https://example.org/org/absent", "x").has_value()) << "no checkout there";
        std::error_code error;
        std::filesystem::remove_all(parent, error);
    };
}};
