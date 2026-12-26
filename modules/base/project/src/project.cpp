// mlibs.project: the general rules, the workspace's, and the check that runs a set of profiles.
module mlibs.project;

import std;
import mcpplibs.os;
import mlibs.xdef;

namespace mlibs::project {

namespace {

std::string where(const Package& package, std::string_view file = {}) {
    if (file.empty()) return package.relative.empty() ? std::string("mcpp.toml") : package.relative + "/mcpp.toml";
    return package.relative.empty() ? std::string(file) : std::format("{}/{}", package.relative, file);
}

std::string last_segment(std::string_view name) { return std::string(name.substr(name.rfind('.') == std::string_view::npos ? 0 : name.rfind('.') + 1)); }

std::string module_form(std::string text) {
    std::ranges::replace(text, '-', '_');
    return text;
}

// A domain's name: lower-case words of letters, digits and '-', each beginning with a letter, joined by '.'.
bool is_domain_name(std::string_view name) {
    if (name.empty()) return false;
    bool word_start = true;
    for (const char c : name) {
        if (c == '.') {
            if (word_start) return false;
            word_start = true;
            continue;
        }
        const bool letter = c >= 'a' && c <= 'z';
        if (word_start ? !letter : !(letter || (c >= '0' && c <= '9') || c == '-')) return false;
        word_start = false;
    }
    return !word_start;
}

// Material: what is looked at, listened to or drawn with, no one's text.
bool is_material(std::string_view file) {
    constexpr std::array<std::string_view, 16> suffixes{".png", ".jpg", ".jpeg", ".webp", ".gif", ".avif", ".ktx2", ".hdr", ".wav", ".ogg", ".mp3", ".weba", ".glb", ".fbx", ".mp4", ".webm"};
    return std::ranges::any_of(suffixes, [&](std::string_view suffix) { return file.ends_with(suffix); });
}

bool is_source(std::string_view file) { return file.ends_with(".cpp") || file.ends_with(".cppm") || file.ends_with(".cc"); }

}  // namespace

Profile general() {
    Profile profile{"general", "what every project keeps, whatever its domain (D-207)", {}};
    profile.rules.push_back({"general.manifest", "a package's one project file is mcpp.toml", [](const Project&, const Package& package, std::vector<Finding>& out) {
        constexpr std::array others{"CMakeLists.txt", "meson.build", "package.json", "Makefile", "xmake.lua", "BUILD.bazel", "BUILD", "conanfile.txt",
                                    "conanfile.py", "vcpkg.json", "premake5.lua", "SConstruct"};
        for (const auto& file : package.files)
            // An npm package.json the package ships ([pack] include) is the product's own manifest, not a build's.
            if (std::ranges::contains(others, file) && !(file == "package.json" && std::ranges::contains(package.packed, file)))
                out.push_back({"general.manifest", where(package, file), std::format("{} is another build system's project file", file),
                               "describe the package in mcpp.toml alone (dependencies, targets, features); tools in [xlings.workspace]"});
    }});
    profile.rules.push_back({"general.path-name", "a member's directory is its name's last part", [](const Project&, const Package& package, std::vector<Finding>& out) {
        if (package.relative.empty() || package.name.empty() || package.other_repository) return;
        std::string leaf = mcpplibs::os::fs::utf8(package.dir.filename());
        // An ordering prefix is not part of the name (`02-hello-ts` is hello-ts, the second of a list).
        if (const auto dash = leaf.find('-'); dash != std::string::npos && dash > 0 && std::ranges::all_of(leaf.substr(0, dash), [](char c) { return c >= '0' && c <= '9'; }))
            leaf = leaf.substr(dash + 1);
        // A project's root package is named by its identity, its directory by the project (magent's is meng.agent); a
        // program for users (apps/<program>, D-327) by the program people type (apps/hanim: sunrisepeak.hanim.studio).
        std::error_code missing;
        const bool project_root = std::filesystem::exists(package.dir / mcpplibs::os::fs::from_utf8(leaf + ".project.xdef.ts"), missing);
        const bool app = mcpplibs::os::fs::utf8(package.dir.parent_path().filename()) == "apps" && std::ranges::contains(package.programs, leaf);
        if (!project_root && !app && module_form(leaf) != module_form(last_segment(package.name)))
            out.push_back({"general.path-name", where(package), std::format("the package {} is in {}/", package.name, leaf),
                           std::format("name the directory {} or the package after its directory", last_segment(package.name))});
    }});
    profile.rules.push_back({"general.module-name", "a library's module is its package's name", [](const Project&, const Package& package, std::vector<Finding>& out) {
        if (package.name.empty() || !package.library || package.other_repository) return;  // an application's modules are its own
        std::vector<std::string> exported;
        for (const auto& file : package.files) {
            if (!file.ends_with(".cppm") || file.starts_with("tests/")) continue;
            const std::string text = mcpplibs::os::fs::read(package.dir / mcpplibs::os::fs::from_utf8(file)).value_or("");
            for (std::size_t at = text.find("export module "); at != std::string::npos; at = text.find("export module ", at + 1)) {
                const auto end = text.find_first_of(";:", at + 14);
                if (end != std::string::npos) exported.push_back(text.substr(at + 14, end - at - 14));
            }
        }
        if (exported.empty() || std::ranges::contains(exported, module_form(package.name))) return;
        // A package whose primary module is another name says it (`primary-module = "omui"`, the SDK's umbrella), or
        // that it is a collection of small tools, each its own module (`primary-module = "*"`).
        if (const auto said = package.metadata.find("primary-module"); said != package.metadata.end() && (said->second == "*" || std::ranges::contains(exported, said->second)))
            return;
        out.push_back({"general.module-name", where(package), std::format("no interface is `export module {};` (it exports {})", module_form(package.name), exported.front()),
                       "a package's primary module is its name; if it is another (an umbrella) or a collection, say so: [package.metadata.openmui] primary-module = \"<module>\" or \"*\""});
    }});
    profile.rules.push_back({"general.tests", "tests are in tests/ and written with mtest", [](const Project&, const Package& package, std::vector<Finding>& out) {
        for (const auto& file : package.files) {
            if (!is_source(file)) continue;
            const bool in_tests = file.starts_with("tests/");
            const std::string leaf = file.substr(file.rfind('/') == std::string::npos ? 0 : file.rfind('/') + 1);
            if (!in_tests && (leaf.ends_with("_test.cpp") || leaf.ends_with("_tests.cpp")))
                out.push_back({"general.tests", where(package, file), "a test outside tests/", "move it into tests/ (mcpp test finds it there)"});
            if (!in_tests) continue;
            const std::string text = mcpplibs::os::fs::read(package.dir / mcpplibs::os::fs::from_utf8(file)).value_or("");
            for (const std::string_view other : {"<gtest/gtest.h>", "<catch2/", "<doctest/doctest.h>", "<boost/test/"})
                if (text.starts_with(std::format("#include {}", other)) || text.contains(std::format("\n#include {}", other)))
                    out.push_back({"general.tests", where(package, file), std::format("a test written with another framework ({})", other),
                                   "write it with mtest (import mcpplibs.mtest; UTest cases{…})"});
        }
    }});
    profile.rules.push_back({"general.data-names", "a declared data file is <name>.<kind>.xdef.<ts|json|jsonl>", [](const Project&, const Package& package, std::vector<Finding>& out) {
        for (const auto& file : package.files) {
            const std::string leaf = file.substr(file.rfind('/') == std::string::npos ? 0 : file.rfind('/') + 1);
            if (const auto name = mlibs::xdef::parse_name(leaf); name && name->container != mlibs::xdef::container) {
                out.push_back({"general.data-names", where(package, file), std::format("named with the earlier suffix (.{}.)", name->container),
                               "xdef migrate renames it and every text that names it"});
                continue;
            }
            // A tool's configuration (`<tool>.config.ts`: omui.config.ts) is named for its tool, not as a data file.
            if (!leaf.ends_with(".ts") || leaf.ends_with(".d.ts") || leaf.ends_with(".config.ts") || mlibs::xdef::parse_name(leaf)) continue;
            const std::string text = mcpplibs::os::fs::read(package.dir / mcpplibs::os::fs::from_utf8(file)).value_or("");
            if (text.contains("export default define"))
                out.push_back({"general.data-names", where(package, file), "a declared data module not named as one",
                               "name it <name>.<kind>.xdef.ts (its kind is its define function's: defineTheme → theme)"});
        }
    }});
    profile.rules.push_back({"general.domains", "a declared domain is a name: lower case, dotted, said once", [](const Project&, const Package& package, std::vector<Finding>& out) {
        std::set<std::string_view> said;
        for (const auto& domain : package.domains) {
            if (!is_domain_name(domain))
                out.push_back({"general.domains", where(package), std::format("the domain \"{}\" is not a name", domain),
                               "name a domain as a plugin's activation names it: lower-case words of letters, digits and '-', joined by '.' (\"hanim\", \"meng.world\")"});
            else if (!said.insert(domain).second)
                out.push_back({"general.domains", where(package), std::format("the domain \"{}\" is said twice", domain), "say each domain once"});
        }
    }});
    profile.rules.push_back({"general.contributions", "a contribution is filled: a program, or a file that is there", [](const Project&, const Package& package, std::vector<Finding>& out) {
        for (const auto& offered : package.contributes) {
            if (offered.program.empty() && offered.file.empty())
                out.push_back({"general.contributions", where(package), std::format("the {} contribution to {} names neither a program nor a file", offered.role, offered.frontend),
                               "say what fills it: `program = \"<program>\"`, or `file = \"<its file, from the package>\"`"});
            std::error_code missing;
            if (!offered.file.empty() && !std::filesystem::exists(package.dir / mcpplibs::os::fs::from_utf8(offered.file), missing))
                out.push_back({"general.contributions", where(package, offered.file),
                               std::format("the {} contribution to {} names {}, which is not there", offered.role, offered.frontend, offered.file),
                               "name the file from the package's directory, or add it"});
        }
    }});
    profile.rules.push_back({"general.layout", "entries and directories are as the manifest says; code is not among data, nor material among code", [](const Project&, const Package& package, std::vector<Finding>& out) {
        if (package.other_repository) return;
        constexpr std::string_view id = "general.layout";
        for (const Entry& entry : package.entries)
            if (!std::ranges::contains(package.files, entry.file))
                out.push_back({std::string(id), where(package), std::format("the entry {} is {}, which is not there", entry.name, entry.file.empty() ? std::string("no file") : entry.file),
                               "name a file from the package's directory (`film = \"src/film.ts\"`; `#teaser` for one of what it exports)"});
        for (const Directory& own : package.directories) {
            const auto say = [&](std::string text, std::string fix) { out.push_back({std::string(id), where(package), std::move(text), std::move(fix)}); };
            if (std::ranges::contains(layout(), own.name, &Directory::name)) say(std::format("{}/ is every project's: what it holds is not the manifest's to say", own.name), "take it out of [package.metadata.openmui.directories], or name your directory otherwise");
            else if (own.holds != Holds::code && own.holds != Holds::data) say(std::format("{}/ does not say what it holds", own.name), std::format("`{} = {{ holds = \"code\", doc = \"…\" }}`: code, which runs, or data", own.name));
            else if (own.doc.empty()) say(std::format("{}/ is not explained", own.name), "say in `doc` what is in it: a tool and an agent read it from there");
            else if (std::ranges::none_of(package.files, [&](const std::string& file) { return file.starts_with(own.name + "/"); })) say(std::format("{}/ is said and is not there", own.name), "add it, or take the line out");
        }
        for (const std::string& file : package.files) {
            const Directory* in = directory_of(package, file);
            if (!in || in->name == "tests" || in->name == "plugins") continue;  // cases stand beside what they are held to
            if (in->holds == Holds::data && kind_of(file) == Holds::code)
                out.push_back({std::string(id), where(package, file), std::format("code in {}/, which holds data", in->name), "move it into src/, or name a definition <name>.<kind>.xdef.ts"});
            if (in->holds == Holds::code && is_material(file))
                out.push_back({std::string(id), where(package, file), std::format("material in {}/, which holds code", in->name), "move it into assets/, with its source and licence"});
        }
    }});
    return profile;
}

std::vector<std::string> domains_of(const Project& project) {
    std::vector<std::string> out;
    for (const auto& package : project.packages)
        for (const auto& domain : package.domains)
            if (!std::ranges::contains(out, domain)) out.push_back(domain);
    return out;
}

Profile workspace() {
    Profile profile{"workspace", "a workspace of packages: what the root lists is what there is (D-207)", {}};
    profile.rules.push_back({"workspace.members", "every listed member has a manifest; every manifest is listed", [](const Project& project, const Package& package, std::vector<Finding>& out) {
        if (!package.relative.empty() || !project.workspace) return;  // once, for the root
        std::error_code error;
        for (const auto& member : project.members)
            if (!std::filesystem::exists(project.root / mcpplibs::os::fs::from_utf8(member) / "mcpp.toml", error))
                out.push_back({"workspace.members", member, "listed and has no mcpp.toml", "give it a manifest or drop it from [workspace] members"});
        each_file(project.root, [&](const std::filesystem::path& file) {
            if (mcpplibs::os::fs::utf8(file.filename()) != "mcpp.toml" ||
                file.parent_path() == project.root)
                return;
            const auto member =
                mcpplibs::os::fs::generic_utf8(file.parent_path().lexically_relative(project.root));
            if (!std::ranges::contains(project.members, member))
                out.push_back({"workspace.members", member + "/mcpp.toml", "a manifest the workspace does not list", "list it in [workspace] members, or move it out"});
        });
    }});
    return profile;
}

std::vector<Finding> check(const Project& project, std::span<const Profile> profiles) {
    std::vector<Finding> out;
    for (const auto& problem : project.problems) out.push_back({"general.manifest", "mcpp.toml", problem, "make the manifest TOML"});
    // The root is looked at once even when it is a workspace with no package of its own (a rule about the whole
    // project runs for the package whose `relative` is empty).
    std::vector<Package> packages = project.packages;
    if (packages.empty() || !packages.front().relative.empty()) packages.insert(packages.begin(), Package{.dir = project.root});
    for (const auto& profile : profiles)
        for (const auto& package : packages) {
            if (package.name.empty() && !package.relative.empty()) continue;
            const bool everyone = profile.name == "general" || profile.name == "workspace";
            if (!everyone && package.profile != profile.name) continue;
            for (const auto& rule : profile.rules) rule.check(project, package, out);
        }
    return out;
}

}  // namespace mlibs::project

namespace mlibs::project {

void each_file(const std::filesystem::path& root,
               const std::function<void(const std::filesystem::path&)>& visit) {
    std::error_code error;
    for (auto walker =
             std::filesystem::recursive_directory_iterator(root,
                                                           std::filesystem::directory_options::
                                                               skip_permission_denied,
                                                           error);
         walker != std::filesystem::recursive_directory_iterator(); walker.increment(error)) {
        if (error)
            break;
        const auto leaf = mcpplibs::os::fs::utf8(walker->path().filename());
        if (walker->is_directory(error)) {
            if (leaf.starts_with('.') || leaf == "target" || leaf == "node_modules" ||
                leaf == "fixtures" ||
                (walker->path() != root && std::filesystem::exists(walker->path() / ".git", error)))
                walker.disable_recursion_pending();
            continue;
        }
        visit(walker->path());
    }
}

}  // namespace mlibs::project
