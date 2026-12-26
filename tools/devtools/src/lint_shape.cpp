// The rules over a repository's shape (design 2026-12-17 §4.3): readme, root-shape and links. A repository is read
// where its files are in this tree — through the repositories' table in the system's tree, at the root in a repository of its own;
// a tree that is neither (a planted one) has no repository's shape to hold.
//
// readme      its README at most 50 lines, opening with its title and its identity's sentence word for word; the
//             Chinese twin beside it; AGENTS.md at most 60 lines; STATUS.md at most 200. Every package has a README,
//             and none is over 50 lines: the detail is a document's, under docs/.
// root-shape  its root holds what every repository holds (the licence, the build's settings, the manifest, its
//             identity, the four documents) and, of directories, src, modules, apps, tools, examples, templates, tests,
//             docs and media — with a root package, its shaders, assets and data too.
// links       a document's relative link names a file or directory that is there (an address, an anchor and a fenced
//             block are left alone; the records under .agents/ are history).
module mlibs.devtools.lint;

import std;
import mcpplibs.os;
import :tree;

namespace mlibs::devtools::lint {

namespace fs = std::filesystem;

namespace {

constexpr std::array root_files{"README.md", "README.zh.md", "AGENTS.md", "STATUS.md", "LICENSE", ".clang-format", ".xlings.json", "mcpp.toml"};
// A repository's root (as hanim's): its main package's sources, its libraries, its programs, and what is about them.
constexpr std::array root_directories{"src", "modules", "apps", "tools", "examples", "templates", "tests", "docs", "media", ".github"};
// Beside a root package's sources, what it is made of that is no code: its shaders, a page's pictures and its records.
constexpr std::array package_directories{"shaders", "assets", "data"};
constexpr std::size_t most_lines = 50;  // of a README
constexpr std::array skipped_documents{".agents", "spec"};  // the records (history), the specification (its own repository's)

std::size_t lines_in(std::string_view text) {
    if (text.empty()) return 0;
    return static_cast<std::size_t>(std::ranges::count(text, '\n')) + (text.ends_with('\n') ? 0 : 1);
}

// The relative targets of a document's links, with their lines: inline links and reference definitions, outside fenced
// blocks; an address, an anchor, a root-absolute path and a template's placeholder are not followed.
std::vector<std::pair<std::size_t, std::string>> relative_links(std::string_view text) {
    static const std::regex inline_link(R"(\]\(([^()\s]+)(?:\s+"[^"]*")?\))");
    static const std::regex reference(R"(^\s{0,3}\[[^\]]+\]:\s*(\S+))");
    std::vector<std::pair<std::size_t, std::string>> out;
    bool fenced = false;
    std::size_t number = 0;
    for (const auto part : std::views::split(text, '\n')) {
        ++number;
        const std::string line(part.begin(), part.end());
        const auto first = line.find_first_not_of(" \t");
        if (first != std::string::npos && std::string_view(line).substr(first).starts_with("```")) {
            fenced = !fenced;
            continue;
        }
        if (fenced) continue;
        std::vector<std::string> targets;
        // Each pattern only where its literal part is (red 184: std::regex unoptimized is slow over every line).
        if (std::smatch found; line.contains("]:") && std::regex_search(line, found, reference) && found.position(0) == 0) targets.push_back(found[1].str());
        else if (line.contains("]("))
            for (std::sregex_iterator it(line.begin(), line.end(), inline_link), end; it != end; ++it) targets.push_back((*it)[1].str());
        for (auto& target : targets) {
            if (target.empty() || target.starts_with('#') || target.starts_with('/') || target.contains("://") || target.starts_with("mailto:") ||
                target.contains("{{") || target.starts_with('<'))
                continue;
            target = target.substr(0, target.find_first_of("#?"));
            if (!target.empty()) out.emplace_back(number, std::move(target));
        }
    }
    return out;
}

}  // namespace

std::vector<Problem> check_shape(const Workspace& workspace) {
    std::vector<Problem> problems;
    const auto add = [&](std::string rule, std::string where, std::string what) { problems.push_back({std::move(rule), std::move(where), std::move(what)}); };
    std::error_code error;

    // readme and root-shape: each repository this tree holds whole or maps (the system's tree), or the one it is.
    const bool repositories_here = workspace.table.has_value() || !workspace.own.empty();
    if (repositories_here)
        for (const RepositoryData* data : workspace.checked()) {
            if (data->identity.empty()) continue;  // the system's own and the specification's checkout: no repository of the split
            const auto file = [&](std::string_view name) { return workspace.here(data->name, name).value_or(std::string(name)); };
            // readme
            const std::string readme = file("README.md");
            const auto text = mcpplibs::os::fs::read(workspace.root / mcpplibs::os::fs::from_utf8(readme));
            if (!text) {
                add("readme", readme, std::format("{} has no README.md at its root", data->name));
            } else {
                if (const auto count = lines_in(*text); count > most_lines)
                    add("readme", readme, std::format("{} lines: a README is at most {}; the detail goes to docs/", count, most_lines));
                if (!text->starts_with("# ")) add("readme", readme, "a README opens with its title (`# <name>`)");
                if (!data->summary.empty() && !text->contains(data->summary))
                    add("readme", readme, std::format("does not say its identity's sentence word for word: \"{}\"", data->summary));
            }
            for (const auto& [name, most] : {std::pair<std::string_view, std::size_t>{"README.zh.md", most_lines}, {"AGENTS.md", 60}, {"STATUS.md", 200}}) {
                const std::string at = file(name);
                const auto document = mcpplibs::os::fs::read(workspace.root / mcpplibs::os::fs::from_utf8(at));
                if (!document) add("readme", at, std::format("{} has no {} at its root", data->name, name));
                else if (const auto count = lines_in(*document); count > most) add("readme", at, std::format("{} lines: at most {}", count, most));
            }
            // root-shape: what lands at the root is only known in a repository of its own (the system's tree maps it; the export is checked there)
            if (workspace.table) continue;
            for (const auto* name : root_files)
                if (!fs::exists(workspace.root / name, error)) add("root-shape", name, std::format("{} has no {} at its root (design 2026-12-17 §4.3)", data->name, name));
            const bool one_package = [&] {
                const auto manifest = mcpplibs::os::fs::read(workspace.root / "mcpp.toml");
                return manifest && (manifest->starts_with("[package]") || manifest->contains("\n[package]"));
            }();
            for (const auto& entry : fs::directory_iterator(workspace.root, error)) {
                if (!entry.is_directory(error)) continue;
                const std::string name = mcpplibs::os::fs::generic_utf8(entry.path().filename());
                if (name.starts_with('.') && name != ".github") continue;  // tools' state (.git, .mcpp, .xlings)
                if (std::ranges::contains(root_directories, std::string_view(name)) || skipped_directory(entry.path())) continue;
                if (one_package && std::ranges::contains(package_directories, std::string_view(name))) continue;
                add("root-shape", name, std::format("a directory at the root that a repository does not hold (src, modules, apps, tools, examples, templates, tests, docs, "
                                                    "media, .github; beside a root package's sources shaders, assets, data): {}",
                                                    name));
            }
        }

    // readme, of every package and directory that has one: short, and there for each package. (What is under docs/ is a
    // document, and a template's is the one its project begins with.)
    for (const auto& member : workspace.members)
        if (!fs::exists(workspace.root / mcpplibs::os::fs::from_utf8(member.path) / "README.md", error))
            add("readme", member.path.empty() ? std::string("README.md") : member.path + "/README.md", "a package says what it is in a README.md of its own");
    for (const std::string& file : every_file(workspace.root)) {
        if (!(file.ends_with("/README.md") || file.ends_with("/README.zh.md"))) continue;
        if (std::ranges::any_of(skipped_documents, [&](std::string_view prefix) { return file.starts_with(std::string(prefix) + "/"); })) continue;
        if (file.starts_with("docs/") || file.contains("/docs/") || file.contains("templates/") || file.contains("/repository/README")) continue;
        const auto text = mcpplibs::os::fs::read(workspace.root / mcpplibs::os::fs::from_utf8(file));
        if (const auto count = text ? lines_in(*text) : 0; count > most_lines && !std::ranges::any_of(problems, [&](const Problem& one) { return one.rule == "readme" && one.where == file; }))
            add("readme", file, std::format("{} lines: a README is at most {}; the detail goes to docs/", count, most_lines));
    }

    // links: every document of the tree but the records and the specification's.
    for (const std::string& file : every_file(workspace.root)) {
        if (!file.ends_with(".md")) continue;
        if (std::ranges::any_of(skipped_documents, [&](std::string_view prefix) { return file == prefix || file.starts_with(std::string(prefix) + "/"); }))
            continue;
        // A file of a project's repository/ is written for the repository it lands in; the export holds it there.
        if (workspace.table && (file.starts_with("repository/") || file.contains("/repository/"))) continue;
        // A file its repository keeps as another project's own (a competitor's configuration, `lint.scripts`).
        if (const Place at = workspace.place(file);
            at.repository && std::ranges::any_of(at.repository->scripts, [&](const auto& kept) { return glob_match(kept.pattern, at.path); }))
            continue;
        const auto text = mcpplibs::os::fs::read(workspace.root / mcpplibs::os::fs::from_utf8(file));
        if (!text) continue;
        const fs::path directory = mcpplibs::os::fs::from_utf8(file).parent_path();
        for (const auto& [line, target] : relative_links(*text)) {
            const fs::path resolved = (workspace.root / directory / mcpplibs::os::fs::from_utf8(target)).lexically_normal();
            if (!fs::exists(resolved, error)) add("links", std::format("{}:{}", file, line), std::format("`{}` is not there", target));
        }
    }
    return problems;
}

}  // namespace mlibs::devtools::lint
