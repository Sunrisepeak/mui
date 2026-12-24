// meng-system split (design 2026-12-17 SP7): a repository's tree is the files system.repos.xdef.ts gives it, each
// where it lands, with the files every repository shares; its members' dependencies on this tree's paths rewritten
// (beside it by path, or by address and commit); its packages pointed at its own address; nothing of another one.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.system.split;

using namespace mcpplibs::mtest;
namespace splitting = meng::system::split;

namespace {

// The repository: the nearest directory above this file with `.xlings.json`.
std::filesystem::path root() {
    auto at = std::filesystem::path(std::source_location::current().file_name()).parent_path();
    while (at.has_parent_path() && at != at.parent_path() && !std::filesystem::exists(at / ".xlings.json")) at = at.parent_path();
    return at;
}

// Where the exports are written: the test's directory in the long spelling (on Windows a name may otherwise have 260
// characters, and an export's deepest files under the test's directory pass it).
std::filesystem::path out_dir() { return mcpplibs::os::fs::extended(temp_dir()); }

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

}  // namespace

static UTest cases{"devtools.split", [] {
    "omui's plan: its members where they land, the shared files, nothing of a lower or a higher repository"_test = [] {
        const auto planned = splitting::plan(root(), "omui");
        expect(planned.has_value()) << (planned ? "" : planned.error());
        if (!planned) return;
        const auto lands = [&](std::string_view here, std::string_view there) {
            return std::ranges::contains(planned->members, std::pair<std::string, std::string>(here, there));
        };
        expect(lands("modules/projects/omui", "") && lands("modules/projects/omui/modules/agent", "modules/agent") && lands("examples/01-hello-im", "examples/01-hello-im"));
        const auto has = [&](std::string_view member) { return std::ranges::contains(planned->members, member, &std::pair<std::string, std::string>::first); };
        expect(!has("modules/base/json") && !has("spec") && !has("modules/projects/hanim/modules/visual")) << "a lower repository's members stay there";
        expect(!has("modules/projects/meng/modules/game/world") && !has("showcase/fighting") && !has("tools/devtools")) << "and a higher one's";
        const auto file = [&](std::string_view here, std::string_view there) {
            return std::ranges::contains(planned->files, std::pair<std::string, std::string>(here, there));
        };
        expect(file("LICENSE", "LICENSE") && file(".xlings.json", ".xlings.json")) << "the shared files, at the root";
        expect(file("modules/projects/omui/omui.project.xdef.ts", "omui.project.xdef.ts")) << "its identity, at the root";
        expect(!std::ranges::any_of(planned->files, [](const auto& one) { return one.first.starts_with(".agents/") || one.first == "AGENTS.md"; }))
            << "mui's records stay";
    };

    "mpal written: its package at the root and its tool, its address its own, the workspace's tables beside it"_test = [] {
        const auto planned = splitting::plan(root(), "mpal");
        expect(planned.has_value()) << (planned ? "" : planned.error());
        if (!planned) return;
        expect(planned->members.size() == 2u && planned->members.front().second.empty() && planned->members.back().second == "tools/devtools");
        const auto out = out_dir() / "mpal";
        const auto written = splitting::write(root(), *planned, out);
        expect(written.has_value()) << (written ? "" : written.error());
        const std::string manifest = read(out / "mcpp.toml");
        expect(manifest.contains("name        = \"mpal\"") && manifest.contains("[workspace.profile.ci]")) << manifest;
        expect(manifest.contains("\"https://github.com/meng-engine/mpal\"") && !manifest.contains("Sunrisepeak/mui")) << manifest;
        expect(std::filesystem::exists(out / "mpal.project.xdef.ts") && std::filesystem::exists(out / "src"));
        expect(!std::filesystem::exists(out / "modules")) << "nothing of another repository";
    };

    "mrender written beside its lower repositories: every path dependency reaches ../mlibs, none this tree"_test = [] {
        const auto planned = splitting::plan(root(), "mrender");
        expect(planned.has_value()) << (planned ? "" : planned.error());
        if (!planned) return;
        const auto out = out_dir() / "beside" / "mrender";
        expect(splitting::write(root(), *planned, out).has_value());
        const std::string manifest = read(out / "modules" / "text" / "mcpp.toml");
        expect(manifest.contains("path = \"../../../mlibs/modules/base/")) << manifest;
        expect(!manifest.contains("\"../../../base/") && !manifest.contains("modules/projects")) << manifest;
        const std::string root_manifest = read(out / "mcpp.toml");
        expect(root_manifest.contains("\"modules/vector\"") && !root_manifest.contains("\"modules/base/")) << root_manifest;
    };

    "by address: a lower repository at the commit the train gives, the specification at the submodule's"_test = [] {
        const auto planned = splitting::plan(root(), "mrender");
        if (!planned) return;
        const auto out = out_dir() / "by-address" / "mrender";
        // mrender's lower repositories: mlibs and the agent kernel (magent, D-326).
        expect(splitting::write(root(), *planned, out, {.revisions = {{"mlibs", "0123456789abcdef0123456789abcdef01234567"},
                                                                     {"magent", "89abcdef0123456789abcdef0123456789abcdef"}}}).has_value());
        const std::string manifest = read(out / "modules" / "text" / "mcpp.toml");
        expect(manifest.contains("git = \"https://github.com/meng-engine/mlibs\", rev = \"0123456789abcdef0123456789abcdef01234567\"")) << manifest;
        expect(!manifest.contains("path = \"../../../mlibs")) << manifest;
        expect(!splitting::write(root(), *planned, out_dir() / "no-commit", {.revisions = {{"hanim", "0"}}}).has_value())
            << "a lower repository with no commit given is refused";
    };

    "every repository but mui, and the specification, exported beside one another"_test = [] {
        const auto written = splitting::write_all(root(), out_dir() / "all");
        expect(written.has_value()) << (written ? "" : written.error());
        if (!written) return;
        expect(std::ranges::contains(*written, std::string("mlibs")) && std::ranges::contains(*written, std::string("site")) &&
               std::ranges::contains(*written, std::string("spec")));
        expect(!std::ranges::contains(*written, std::string("mui")));
        // A document's links for where it lands: hanim's README names its packages where they are in hanim (its tree
        // is the repository's, D-327), a lower repository by its address; generated pages are as their generator wrote them.
        const std::string readme = read(out_dir() / "all" / "hanim" / "README.md");
        expect(readme.contains("](modules/visual)") && readme.contains("](apps/hanim)") && !readme.contains("](core)")) << readme.substr(0, 400);
        expect(readme.contains("](https://github.com/meng-engine/mlibs") || !readme.contains("mlibs")) << "a lower repository by its address";
        expect(read(out_dir() / "all" / "hanim" / "src" / "agent" / "hanim.ops.md") == read(root() / "modules/projects/hanim/src/agent/hanim.ops.md"));
        // This tree is internal: what a repository receives names neither it, its address nor its tool. A link to what
        // stays here is taken out, its text kept.
        const std::array<std::string_view, 3> internal{"github.com/Sunrisepeak/mui", "meng-system", "mui.repos"};
        for (const auto& name : *written) {
            if (name == "spec") continue;  // the specification's own repository, as it is
            std::error_code error;
            for (auto it = std::filesystem::recursive_directory_iterator(out_dir() / "all" / name, error);
                 !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
                if (!it->is_regular_file(error)) continue;
                const std::string text = read(it->path());
                for (const auto word : internal)
                    expect(!text.contains(word)) << std::format("{} names {}", it->path().generic_string(), word);
            }
        }
    };

    "an unknown repository is refused"_test = [] { expect(!splitting::plan(root(), "nowhere").has_value()); };
}};
