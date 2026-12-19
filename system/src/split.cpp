module meng.system.split;

import std;
import tomlplusplus;
import mcpplibs.os;
import mlibs.json;
import mlibs.xdef.tool;
import mlibs.devtools.deps;
import mlibs.devtools.members;
import mlibs.devtools.repos;
import mlibs.devtools.run;

namespace meng::system::split {

namespace deps = mlibs::devtools::deps;
namespace members = mlibs::devtools::members;
namespace repos = mlibs::devtools::repos;
namespace run = mlibs::devtools::run;

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// A "/" path as the file system spells it: on Windows with `\` throughout, which a name in the long spelling (an
// export's deepest files pass the 260 characters a name may otherwise have) takes and no other separator.
fs::path path_of(std::string_view utf8) { return mcpplibs::os::fs::from_utf8(utf8).make_preferred(); }

std::string normal(const fs::path& path) {
    std::string text = mcpplibs::os::fs::generic_utf8(path.lexically_normal());
    while (text.ends_with('/')) text.pop_back();
    return text == "." ? std::string() : text;
}

// `to` from the directory `from` (both from one root, "" the root itself).
std::string relative(std::string_view to, std::string_view from) {
    const std::string text = mcpplibs::os::fs::generic_utf8(path_of(to.empty() ? "." : to).lexically_relative(path_of(from.empty() ? "." : from)));
    return text.empty() ? std::string(".") : text;
}

// Where a directory of this tree lands when it is no mapping of its own: a project's directory is its repository's
// root (its identity lands there); else the one directory every mapping under it lands in, when there is one.
std::optional<repos::Landing> directory_landing(const repos::Table& table, std::string_view at) {
    for (std::size_t index = 0; index < table.repositories.size(); ++index)
        if (const auto identity = table.place(std::format("{}/{}.project.xdef.ts", at, table.repositories[index].name));
            identity && identity->repository == index && !identity->path.contains('/'))
            return repos::Landing{.repository = index, .path = ""};
    std::optional<repos::Landing> found;
    const auto system = table.place(repos::table_file);
    for (std::size_t index = 0; index < table.repositories.size(); ++index)
        for (const auto& [from, to] : table.repositories[index].paths) {
            if (system && system->repository == index) continue;  // mui's own files under it (a project's tools index)
            if (from == at || !repos::within(from, at)) continue;
            const std::string_view below = std::string_view(from).substr(at.size() + 1);
            if (!to.ends_with(below) || (to.size() > below.size() && to[to.size() - below.size() - 1] != '/')) return std::nullopt;
            const repos::Landing candidate{.repository = index, .path = to.size() == below.size() ? std::string() : to.substr(0, to.size() - below.size() - 1)};
            if (found && (found->repository != candidate.repository || found->path != candidate.path)) return std::nullopt;
            found = candidate;
        }
    return found;
}

// A document's relative links, written for where it lies here, rewritten for where it lands (design 2026-12-17 SP7):
// a file of the same repository by its path there, another repository's by its address. A link to what stays here
// (the records, the release's tables: this tree is internal, no repository names it) is taken out, its text kept.
// Addresses, anchors and fenced blocks are left as they are; `address_of_repository` gives a repository's address.
std::string relinked(std::string_view text, std::string_view here, std::string_view there, std::string_view repository, const repos::Table& table,
                     const std::function<std::string(const std::string&)>& address_of_repository) {
    const auto parent = [](std::string_view path) { return std::string(path.substr(0, path.rfind('/') == std::string_view::npos ? 0 : path.rfind('/'))); };
    const std::string from_here = parent(here), from_there = parent(there);
    const auto rewritten = [&](std::string_view target) -> std::optional<std::string> {
        if (target.empty() || target.starts_with('#') || target.starts_with('/') || target.contains("://") || target.starts_with("mailto:")) return std::nullopt;
        const auto cut = target.find_first_of("#?");
        const std::string_view file = target.substr(0, cut);
        const std::string rest(cut == std::string_view::npos ? std::string_view() : target.substr(cut));
        const std::string at = normal(path_of(from_here) / path_of(file));
        if (at.starts_with("..")) return std::nullopt;
        if (const auto outside = table.external_of(at))
            return std::format("{}/blob/main/{}{}", table.external.at(*outside), at.size() > outside->size() ? at.substr(outside->size() + 1) : std::string(), rest);
        // A directory with mappings of its own below it lands where they do (a project's tools/ in its repository's
        // tools/), before the prefix that holds it.
        auto landed = directory_landing(table, at);
        if (!landed) landed = table.place(at);
        if (!landed) return std::string();  // stays here: no link
        const std::string& name = table.repositories[landed->repository].name;
        if (const auto system = table.place(repos::table_file); system && system->repository == landed->repository) return std::string();
        if (name == repository) {
            std::string near = relative(landed->path, from_there);
            if (file.ends_with('/') && !near.ends_with('/')) near += '/';
            return near + rest;
        }
        const std::string address = address_of_repository(name);
        if (address.empty()) return std::string();
        return std::format("{}/blob/main/{}{}", address, landed->path, rest);
    };
    std::string out;
    out.reserve(text.size());
    bool fenced = false;
    static const std::regex inline_link(R"((!?)\[([^\]]*)\]\(([^()\s]+)((?:\s+"[^"]*")?)\))");
    static const std::regex reference(R"(^(\s{0,3}\[[^\]]+\]:\s*)(\S+)(.*)$)");
    for (auto part : std::views::split(text, '\n')) {
        std::string line(part.begin(), part.end());
        if (std::string_view(line).substr(line.find_first_not_of(" \t") == std::string::npos ? line.size() : line.find_first_not_of(" \t")).starts_with("```"))
            fenced = !fenced;
        if (!fenced) {
            std::smatch found;
            if (std::regex_match(line, found, reference)) {
                if (const auto target = rewritten(found[2].str())) {
                    if (target->empty()) continue;  // a definition of a link to what stays here: dropped
                    line = found[1].str() + *target + found[3].str();
                }
            } else {
                std::string done;
                auto from = line.cbegin();
                for (std::sregex_iterator it(line.begin(), line.end(), inline_link), end; it != end; ++it) {
                    done.append(from, (*it)[0].first);
                    const auto target = rewritten((*it)[3].str());
                    if (target && target->empty()) done += (*it)[2].str();  // its text alone
                    else done += std::format("{}[{}]({}{})", (*it)[1].str(), (*it)[2].str(), target.value_or((*it)[3].str()), (*it)[4].str());
                    from = (*it)[0].second;
                }
                done.append(from, line.cend());
                line = std::move(done);
            }
        }
        out += line;
        out += '\n';
    }
    if (!out.empty()) out.pop_back();  // the lines were joined by '\n'; the text's own last character is its own
    return out;
}

// What a workspace run leaves out wherever it lands, as the main rows do: omui.reflect (C++26, its own script),
// the development host (its end-to-end case runs mcpp itself, alone), and omui's tool (its checks drive whole
// programs and a browser: they are steps of their own).
constexpr std::array outside_a_workspace_run{std::string_view("omui.reflect"), std::string_view("mstudio.devhost"),
                                             std::string_view("omui.devtools")};

// Tested in a run of their own after the workspace's (D-210's way around a build tool's fault; the members and their
// cases stay the same): a member whose test program takes a path package in another selection than the workspace's
// meets mcpp#1101 — the package's BMI is written again and the workspace's importers read it with a CRC mismatch
// (omui's example 07, its SDK's whole selection). Its run builds the packages outside the workspace in a cache of its
// own (`--cache local`): in the shared one, after the workspace's run, it met the same fault. Gone when mcpp#1101 is fixed.
constexpr std::array tested_alone{std::string_view("omui.example.headless-and-agent")};

// The packages of a written tree: the root's, then each member's, by their full names.
std::vector<std::string> packages_of(const fs::path& tree) {
    std::vector<fs::path> manifests{tree / "mcpp.toml"};
    for (const auto& member : members::expanded(tree)) manifests.push_back(tree / path_of(member) / "mcpp.toml");
    std::vector<std::string> out;
    for (const auto& manifest : manifests) {
        toml::table parsed;
        try {
            parsed = toml::parse(read(manifest));
        } catch (const toml::parse_error&) {
            continue;  // the build says what is wrong with it
        }
        const auto package_namespace = parsed["package"]["namespace"].value<std::string>();
        const auto package_name = parsed["package"]["name"].value<std::string>();
        if (package_name) out.push_back(package_namespace ? std::format("{}.{}", *package_namespace, *package_name) : *package_name);
    }
    return out;
}

// Tracked files, as "/" paths from the root.
std::expected<std::vector<std::string>, std::string> tracked(const fs::path& root, std::string_view prefix = {}) {
    auto listed = run::output(prefix.empty() ? root : root / path_of(prefix), "git", {"ls-files", "-z"});
    if (!listed) return std::unexpected(listed.error());
    std::vector<std::string> out;
    for (const auto part : std::views::split(*listed, '\0'))
        if (!part.empty()) out.push_back(prefix.empty() ? std::string(part.begin(), part.end()) : std::format("{}/{}", prefix, std::string_view(part.begin(), part.end())));
    return out;
}


// The root manifest's workspace tables but its members (the tools, the target tables), each with its text.
std::string workspace_tables(const std::string& manifest) {
    std::string out;
    bool keep = false;
    for (const auto part : std::views::split(std::string_view(manifest), '\n')) {
        const std::string_view line(part.begin(), part.end());
        if (line.starts_with('[')) keep = line.starts_with("[workspace.");
        if (keep) out += std::string(line) + "\n";
    }
    return out;
}

// The package's `repo` line pointed at the repository it lands in, its alignment and comment kept.
std::string with_address(std::string_view text, std::string_view address) {
    std::string out;
    bool package = false, done = false;
    for (std::size_t start = 0; start <= text.size();) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        std::string line(text.substr(start, end - start));
        if (line.starts_with('[')) package = line.starts_with("[package]");
        const std::size_t equals = line.find('=');
        if (package && !done && line.starts_with("repo") && equals != std::string::npos &&
            line.find_first_not_of(' ', 4) == equals) {
            const std::size_t open = line.find('"', equals), close = open == std::string::npos ? open : line.find('"', open + 1);
            if (close != std::string::npos) {
                line = std::format("{}{}{}", line.substr(0, open + 1), address, line.substr(close));
                done = true;
            }
        }
        out += line;
        if (end == text.size()) break;
        out += '\n';
        start = end + 1;
    }
    return out;
}

// A repository's address, from its identity (the file that lands at its root as `<name>.project.xdef.ts`).
std::expected<std::string, std::string> address_of(const fs::path& root, const repos::Table& table, std::string_view name,
                                                   const std::vector<std::string>& files) {
    const auto at = static_cast<std::size_t>(table.find(name) - table.repositories.data());
    for (const auto& file : files) {
        const auto landed = table.place(file);
        if (!landed || landed->repository != at || landed->path != std::format("{}.project.xdef.ts", name)) continue;
        const auto registry = mlibs::xdef::Registry::read(root);
        if (!registry) return std::unexpected(registry.error());
        const auto made = mlibs::xdef::snapshot(root / path_of(file), *registry);
        if (!made) return std::unexpected(std::format("{}: {}", file, made.error().text()));
        const auto document = mlibs::json::Document::parse(*made, file);
        if (const auto address = document ? document->root()["project"]["repository"].text() : std::nullopt) return *address;
        return std::unexpected(std::format("{} states no repository", file));
    }
    return std::unexpected(std::format("{} has no identity", name));
}

}  // namespace

std::expected<Plan, std::string> plan(const fs::path& root, std::string_view repository) {
    const auto read_table = repos::read(root);
    if (!read_table) return std::unexpected(read_table.error());
    if (!*read_table) return std::unexpected(std::format("no {} here: the tree is a repository of its own", repos::table_file));
    const repos::Table& table = **read_table;
    const auto* found = table.find(repository);
    if (!found) return std::unexpected(std::format("no repository named {} in {}", repository, repos::table_file));
    const auto at = static_cast<std::size_t>(found - table.repositories.data());
    Plan out{.repository = std::string(repository)};
    auto files = tracked(root);
    if (!files) return std::unexpected(files.error());
    for (const auto& file : *files) {
        if (std::ranges::contains(table.shared, file)) {
            out.files.emplace_back(file, file);
            continue;
        }
        if (table.external_of(file)) continue;  // another organisation's repository (a submodule's entry)
        if (const auto landed = table.place(file); landed && landed->repository == at) out.files.emplace_back(file, landed->path);
    }
    for (const auto& member : members::expanded(root)) {
        if (table.external_of(member)) continue;  // the specification: its own organisation's repository
        const auto landed = table.place(member + "/mcpp.toml");
        if (!landed) return std::unexpected(std::format("the member {} lands in no repository", member));
        if (landed->repository != at) continue;
        const std::string& manifest = landed->path;
        out.members.emplace_back(member, manifest == "mcpp.toml" ? std::string() : manifest.substr(0, manifest.size() - std::string_view("/mcpp.toml").size()));
    }
    if (out.files.empty()) return std::unexpected(std::format("{} takes no file", repository));
    return out;
}

std::expected<void, std::string> write(const fs::path& root, const Plan& plan, const fs::path& given, const Reach& reach) {
    const fs::path out = mcpplibs::os::fs::extended(given);  // the long spelling on Windows: an export is deep
    const auto read_table = repos::read(root);
    if (!read_table || !*read_table) return std::unexpected(read_table ? std::string("no repositories' table") : read_table.error());
    const repos::Table& table = **read_table;
    auto files = tracked(root);
    if (!files) return std::unexpected(files.error());
    std::map<std::string, std::string> landing_of;     // a member here → its directory in its own repository
    std::map<std::string, std::string> repository_of;  // a member here → its repository
    for (const auto& member : members::expanded(root))
        if (const auto landed = table.place(member + "/mcpp.toml")) {
            const std::string& manifest = landed->path;
            landing_of[member] = manifest == "mcpp.toml" ? std::string() : manifest.substr(0, manifest.size() - std::string_view("/mcpp.toml").size());
            repository_of[member] = table.repositories[landed->repository].name;
        }
    std::map<std::string, std::string> addresses;  // a lower repository → its address (reached by git)
    const auto own_address = address_of(root, table, plan.repository, *files);
    if (!own_address) return std::unexpected(own_address.error());
    std::error_code error;
    fs::remove_all(out, error);
    fs::create_directories(out, error);
    std::string root_package;  // the manifest of a member that is the repository's root
    for (const auto& [here, there] : plan.files) {
        const fs::path to = out / path_of(there);
        fs::create_directories(to.parent_path(), error);
        const auto member = std::ranges::find_if(plan.members, [&](const auto& one) { return here == one.first + "/mcpp.toml"; });
        if (member == plan.members.end()) {
            // A document's links, rewritten for where it lands; one under a project's repository/ is written for the
            // repository already (it exists only there).
            const bool written_there = here.starts_with("repository/") || here.contains("/repository/");
            if (here.ends_with(".md") && !written_there) {
                std::string failure;
                std::ofstream(to, std::ios::binary) << relinked(read(root / path_of(here)), here, there, plan.repository, table, [&](const std::string& name) {
                    if (!addresses.contains(name)) {
                        auto address = address_of(root, table, name, *files);
                        if (!address) failure = address.error();
                        addresses[name] = address.value_or("");
                    }
                    return addresses[name];
                });
                if (!failure.empty()) return std::unexpected(failure);
                continue;
            }
            fs::copy_file(root / path_of(here), to, fs::copy_options::overwrite_existing, error);
            if (error) return std::unexpected(std::format("{}: {}", here, error.message()));
            continue;
        }
        // A member's manifest: each dependency on a path of this tree rewritten for where both land.
        const std::string& own = member->second;
        std::string failure;
        const auto rewritten = deps::rewrite(read(root / path_of(here)), [&](const std::string& name, const toml::node& node) -> std::optional<std::string> {
            const auto* spec = node.as_table();
            const auto written = spec && spec->get("path") ? spec->get("path")->value<std::string>() : std::nullopt;
            if (!written) return std::nullopt;
            const std::string target = normal(path_of(member->first) / path_of(*written));
            if (const auto outside = table.external_of(target)) {
                if (reach.revisions.empty()) return std::format("path = \"{}\"", relative(std::format("../{}", target), own));
                const auto commit = run::output(root, "git", {"rev-parse", std::format("HEAD:{}", *outside)});
                if (!commit) failure = commit.error();
                return std::format("git = \"{}\", rev = \"{}\"", table.external.at(*outside), commit.value_or(""));
            }
            const auto lower = repository_of.find(target);
            if (lower == repository_of.end()) {
                failure = std::format("{}: {} names {}, which is no member", here, name, target);
                return std::nullopt;
            }
            if (lower->second == plan.repository) return std::format("path = \"{}\"", relative(landing_of[target], own));
            if (reach.revisions.empty()) return std::format("path = \"{}\"", relative(std::format("../{}/{}", lower->second, landing_of[target]), own));
            if (!addresses.contains(lower->second)) {
                auto address = address_of(root, table, lower->second, *files);
                if (!address) failure = address.error();
                addresses[lower->second] = address.value_or("");
            }
            const auto commit = reach.revisions.find(lower->second);
            if (commit == reach.revisions.end()) failure = std::format("no commit given for {}", lower->second);
            return std::format("git = \"{}\", rev = \"{}\"", addresses[lower->second], commit == reach.revisions.end() ? std::string() : commit->second);
        });
        if (!rewritten) return std::unexpected(std::format("{}: {}", here, rewritten.error()));
        if (!failure.empty()) return std::unexpected(failure);
        std::string text = with_address(rewritten->text, *own_address);
        if (own.empty()) {
            root_package = std::move(text);
            continue;
        }
        std::ofstream(to, std::ios::binary) << text;
    }
    // The root manifest: the root package's when a member is the root, its members, the workspace's tables.
    std::string listed;
    for (const auto& [_, there] : plan.members)
        if (!there.empty()) listed += std::format("    \"{}\",\n", there);
    std::string manifest = root_package.empty()
                               ? std::format("# {}: a repository of the meng engine; its members below (design 2026-12-17 §4.3).\n", plan.repository)
                               : root_package + (root_package.ends_with('\n') ? "" : "\n");
    if (!listed.empty() || root_package.empty()) manifest += std::format("\n[workspace]\nmembers = [\n{}]\n", listed);
    if (const auto tables = workspace_tables(read(root / "mcpp.toml")); !tables.empty()) manifest += "\n" + tables;
    std::ofstream(out / "mcpp.toml", std::ios::binary) << manifest;
    // Its CI (§4.3): the lint on a push, its members' tests when asked; from mui's one template.
    std::string workflow = read(root / "system" / "templates" / "repository.ci.yml");
    if (workflow.empty()) return std::unexpected("system/templates/repository.ci.yml is missing");
    std::string exclude, alone;
    for (const auto& full : packages_of(out)) {
        if (std::ranges::contains(outside_a_workspace_run, full) || std::ranges::contains(tested_alone, full)) exclude += std::format(" --exclude {}", full);
        if (std::ranges::contains(tested_alone, full)) alone += std::format("\n          mcpp test -p {} --profile ci --cache local", full);
    }
    for (const auto& [name, value] : {std::pair<std::string_view, std::string>{"{{repository}}", plan.repository},
                                      {"{{tool}}", plan.repository + "-devtools"}, {"{{exclude}}", exclude}, {"{{alone}}", alone}})
        for (std::size_t at = workflow.find(name); at != std::string::npos; at = workflow.find(name, at + value.size())) workflow.replace(at, name.size(), value);
    fs::create_directories(out / ".github" / "workflows", error);
    std::ofstream(out / ".github" / "workflows" / "ci.yml", std::ios::binary) << workflow;
    return {};
}

std::expected<std::vector<std::string>, std::string> write_all(const fs::path& root, const fs::path& given) {
    const fs::path out = mcpplibs::os::fs::extended(given);
    const auto read_table = repos::read(root);
    if (!read_table || !*read_table) return std::unexpected(read_table ? std::string("no repositories' table") : read_table.error());
    std::vector<std::string> written;
    for (const auto& repository : (**read_table).exported()) {
        auto planned = plan(root, repository);
        if (!planned) return std::unexpected(std::format("{}: {}", repository, planned.error()));
        if (auto done = write(root, *planned, out / path_of(repository)); !done) return std::unexpected(std::format("{}: {}", repository, done.error()));
        written.push_back(repository);
    }
    // The specification beside them, as its own repository's tree.
    for (const auto& [prefix, _] : (**read_table).external) {
        auto files = tracked(root, prefix);
        if (!files) return std::unexpected(files.error());
        std::error_code error;
        fs::remove_all(out / path_of(prefix), error);
        for (const auto& file : *files) {
            const fs::path to = out / path_of(file);
            if (fs::is_directory(root / path_of(file), error)) continue;
            fs::create_directories(to.parent_path(), error);
            fs::copy_file(root / path_of(file), to, fs::copy_options::overwrite_existing, error);
            if (error) return std::unexpected(std::format("{}: {}", file, error.message()));
        }
        written.push_back(prefix);
    }
    return written;
}

std::expected<std::vector<Tested>, std::string> test(const fs::path& root, const fs::path& out, const std::vector<std::string>& only,
                                                    std::string_view profile) {
    const auto read_table = repos::read(root);
    if (!read_table || !*read_table) return std::unexpected(read_table ? std::string("no repositories' table") : read_table.error());
    std::vector<std::string> chosen;
    for (const auto& name : (**read_table).exported())
        if (only.empty() || std::ranges::contains(only, name)) chosen.push_back(name);
    for (const auto& name : only)
        if (!std::ranges::contains(chosen, name)) return std::unexpected(std::format("{} is no repository an export writes", name));
    std::vector<Tested> results;
    for (const auto& name : chosen) {
        const fs::path tree = out / path_of(name);
        std::error_code error;
        if (!fs::exists(tree / "mcpp.toml", error)) return std::unexpected(std::format("{} is not written at {} (split --all first)", name, mcpplibs::os::fs::utf8(tree)));
        std::vector<std::string> args{"test", "--workspace", "--profile", std::string(profile)};
        std::vector<std::string> alone;
        for (const auto& full : packages_of(tree)) {
            if (std::ranges::contains(outside_a_workspace_run, full) || std::ranges::contains(tested_alone, full)) args.insert(args.end(), {"--exclude", full});
            if (std::ranges::contains(tested_alone, full)) alone.push_back(full);
        }
        std::println("── {}: mcpp {}", name, [&] {
            std::string joined;
            for (const auto& arg : args) joined += (joined.empty() ? "" : " ") + arg;
            return joined;
        }());
        std::cout.flush();
        const auto ran = run::program(root, "mcpp", args, {.cwd = tree, .shown = true, .variables = {{"MCPP_JOBS", std::to_string(run::share_of_machine())}}});
        if (!ran) return std::unexpected(std::format("{}: {}", name, ran.error()));
        int status = ran->status;
        for (const auto& member : alone) {  // each in a run of its own (tested_alone)
            std::println("── {}: mcpp test -p {} --profile {} --cache local", name, member, profile);
            std::cout.flush();
            const auto by_itself = run::program(root, "mcpp", {"test", "-p", member, "--profile", std::string(profile), "--cache", "local"},
                                                {.cwd = tree, .shown = true, .variables = {{"MCPP_JOBS", std::to_string(run::share_of_machine())}}});
            if (!by_itself) return std::unexpected(std::format("{}: {}", name, by_itself.error()));
            if (status == 0) status = by_itself->status;
        }
        results.push_back({.repository = name, .status = status});
    }
    return results;
}

std::expected<std::string, std::string> address(const fs::path& root, std::string_view repository) {
    const auto read_table = repos::read(root);
    if (!read_table || !*read_table) return std::unexpected(read_table ? std::string("no repositories' table") : read_table.error());
    if (!(**read_table).find(repository)) return std::unexpected(std::format("{} is no repository of {}", repository, repos::table_file));
    auto files = tracked(root);
    if (!files) return std::unexpected(files.error());
    return address_of(root, **read_table, repository, *files);
}

std::expected<std::vector<std::string>, std::string> exported(const fs::path& root) {
    const auto read_table = repos::read(root);
    if (!read_table || !*read_table) return std::unexpected(read_table ? std::string("no repositories' table") : read_table.error());
    return (**read_table).exported();
}

}  // namespace meng::system::split
