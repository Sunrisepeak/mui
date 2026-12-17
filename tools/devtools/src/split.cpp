module omui.devtools.split;

import std;
import tomlplusplus;
import mcpplibs.os;
import mlibs.json;
import mlibs.xdef.tool;
import omui.devtools.deps;
import omui.devtools.members;
import omui.devtools.repos;
import omui.devtools.run;

namespace omui::devtools::split {

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

fs::path path_of(std::string_view utf8) { return mcpplibs::os::fs::from_utf8(utf8); }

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

// Tracked files, as "/" paths from the root.
std::expected<std::vector<std::string>, std::string> tracked(const fs::path& root, std::string_view prefix = {}) {
    auto listed = run::output(prefix.empty() ? root : root / path_of(prefix), "git", {"ls-files", "-z"});
    if (!listed) return std::unexpected(listed.error());
    std::vector<std::string> out;
    for (const auto part : std::views::split(*listed, '\0'))
        if (!part.empty()) out.push_back(prefix.empty() ? std::string(part.begin(), part.end()) : std::format("{}/{}", prefix, std::string_view(part.begin(), part.end())));
    return out;
}

// The workspace's members, its `dir/*` entries expanded.
std::vector<std::string> members_of(const fs::path& root, const std::string& manifest) {
    std::vector<std::string> all;
    for (auto& listed : members::listed(manifest)) {
        if (!listed.ends_with("/*")) {
            all.push_back(std::move(listed));
            continue;
        }
        std::error_code error;
        std::vector<std::string> children;
        for (const auto& child : fs::directory_iterator(root / path_of(listed.substr(0, listed.size() - 2)), error))
            if (fs::exists(child.path() / "mcpp.toml", error)) children.push_back(mcpplibs::os::fs::generic_utf8(child.path().lexically_relative(root)));
        std::ranges::sort(children);
        all.insert(all.end(), children.begin(), children.end());
    }
    return all;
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
    for (const auto& member : members_of(root, read(root / "mcpp.toml"))) {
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

std::expected<void, std::string> write(const fs::path& root, const Plan& plan, const fs::path& out, const Reach& reach) {
    const auto read_table = repos::read(root);
    if (!read_table || !*read_table) return std::unexpected(read_table ? std::string("no repositories' table") : read_table.error());
    const repos::Table& table = **read_table;
    auto files = tracked(root);
    if (!files) return std::unexpected(files.error());
    std::map<std::string, std::string> landing_of;     // a member here → its directory in its own repository
    std::map<std::string, std::string> repository_of;  // a member here → its repository
    for (const auto& member : members_of(root, read(root / "mcpp.toml")))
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
                               ? std::format("# {}: a repository of the meng-engine system, exported from mui by `omui-devtools split` (design 2026-12-17).\n",
                                             plan.repository)
                               : root_package + (root_package.ends_with('\n') ? "" : "\n");
    if (!listed.empty() || root_package.empty()) manifest += std::format("\n[workspace]\nmembers = [\n{}]\n", listed);
    if (const auto tables = workspace_tables(read(root / "mcpp.toml")); !tables.empty()) manifest += "\n" + tables;
    std::ofstream(out / "mcpp.toml", std::ios::binary) << manifest;
    return {};
}

std::expected<std::vector<std::string>, std::string> write_all(const fs::path& root, const fs::path& out) {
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
    // What a workspace run leaves out wherever it lands, as the main rows do: omui.reflect (C++26, its own script),
    // the development host (its end-to-end case runs mcpp itself, alone), and the repository's tool (its tests read
    // the whole of mui's records until SP4 splits it by repository).
    constexpr std::array outside_a_workspace_run{std::string_view("omui.reflect"), std::string_view("omui.entry.devhost"),
                                                 std::string_view("omui.devtools")};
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
        // A member's package name, from its manifest in the written tree: the root's package, then each member's.
        std::vector<fs::path> manifests{tree / "mcpp.toml"};
        for (const auto& member : members_of(tree, read(tree / "mcpp.toml"))) manifests.push_back(tree / path_of(member) / "mcpp.toml");
        for (const auto& manifest : manifests) {
            toml::table parsed;
            try {
                parsed = toml::parse(read(manifest));
            } catch (const toml::parse_error&) {
                continue;  // the build says what is wrong with it
            }
            const auto package_namespace = parsed["package"]["namespace"].value<std::string>();
            const auto package_name = parsed["package"]["name"].value<std::string>();
            if (!package_name) continue;
            const std::string full = package_namespace ? std::format("{}.{}", *package_namespace, *package_name) : *package_name;
            if (std::ranges::contains(outside_a_workspace_run, full)) args.insert(args.end(), {"--exclude", full});
        }
        std::println("── {}: mcpp {}", name, [&] {
            std::string joined;
            for (const auto& arg : args) joined += (joined.empty() ? "" : " ") + arg;
            return joined;
        }());
        std::cout.flush();
        const auto ran = run::program(root, "mcpp", args, {.cwd = tree, .shown = true, .variables = {{"MCPP_JOBS", std::to_string(run::share_of_machine())}}});
        if (!ran) return std::unexpected(std::format("{}: {}", name, ran.error()));
        results.push_back({.repository = name, .status = ran->status});
    }
    return results;
}

}  // namespace omui::devtools::split
