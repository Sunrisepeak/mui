module meng.system.org;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.xdef.tool;
import mlibs.devtools.closure;
import mlibs.devtools.docs;
import mlibs.devtools.repos;
import mlibs.devtools.run;

namespace meng::system::org {

namespace fs = std::filesystem;
namespace repos = mlibs::devtools::repos;
namespace process = mlibs::devtools::run;

namespace {

fs::path path_of(std::string_view utf8) { return mcpplibs::os::fs::from_utf8(utf8); }

// A string as a TypeScript literal.
std::string literal(std::string_view text) {
    std::string out = "\"";
    for (const char character : text) {
        if (character == '"' || character == '\\') out += '\\';
        if (character == '\n') {
            out += "\\n";
            continue;
        }
        out += character;
    }
    return out + "\"";
}

// A package's own name within its repository: what follows the repository's name in it (omui.core → core,
// sunrisepeak.hanim.visual → visual), else its last segment.
std::string part_of(std::string_view package, std::string_view repository) {
    const std::string marker = std::format("{}.", repository);
    if (const auto at = package.find(marker); at != std::string_view::npos && (at == 0 || package[at - 1] == '.'))
        return std::string(package.substr(at + marker.size()));
    return std::string(package.substr(package.rfind('.') == std::string_view::npos ? 0 : package.rfind('.') + 1));
}

// A package the page names among a repository's parts: a library or a tool of its own, not an example, a test, a
// conformance suite or the repository's own common tool.
bool named_part(std::string_view path, std::string_view part) {
    return !path.contains("examples/") && !path.contains("/tests") && !path.starts_with("tests/") && !path.ends_with("/cts") &&
           !path.contains("/cts/") && part != "devtools" && !part.contains('.') && !part.empty();
}

}  // namespace

std::expected<std::vector<Repository>, std::string> read(const fs::path& root) {
    const auto read_table = repos::read(root);
    if (!read_table) return std::unexpected(read_table.error());
    if (!*read_table) return std::unexpected(std::format("no {} here: the facts are read in the system's tree", repos::table_file));
    const repos::Table& table = **read_table;
    const auto registry = mlibs::xdef::Registry::read(root);
    if (!registry) return std::unexpected(registry.error());
    const auto inventory = mlibs::devtools::docs::read(root);
    if (!inventory) return std::unexpected(inventory.error());
    const auto closure = mlibs::devtools::closure::check(root);
    if (!closure) return std::unexpected(closure.error());

    std::vector<Repository> out;
    for (const auto& name : table.exported()) {
        Repository repository{.name = name};
        const auto identity = table.origin(name, std::format("{}.project.xdef.ts", name));
        if (!identity) return std::unexpected(std::format("{} has no identity", name));
        const auto made = mlibs::xdef::snapshot(root / path_of(*identity), *registry);
        if (!made) return std::unexpected(std::format("{}: {}", *identity, made.error().text()));
        const auto document = mlibs::json::Document::parse(*made, *identity);
        if (!document) return std::unexpected(std::format("{}: not JSON", *identity));
        const auto project = document->root()["project"];
        repository.layer = static_cast<int>(project["layer"].integer().value_or(0));
        repository.tier = project["tier"].text().value_or("");
        repository.summary = project["summary"].text().value_or("");
        out.push_back(std::move(repository));
    }
    const auto index_of = [&](std::size_t in_table) -> Repository* {
        const auto found = std::ranges::find(out, table.repositories[in_table].name, &Repository::name);
        return found == out.end() ? nullptr : &*found;
    };
    for (const auto& package : inventory->packages) {
        const auto landed = table.place(package.path + "/mcpp.toml");
        Repository* repository = landed ? index_of(landed->repository) : nullptr;
        if (!repository) continue;
        const std::size_t label = package.label == "stable" ? 0 : package.label == "preview" ? 1 : 2;
        ++repository->labels[label];
        const std::string part = part_of(package.name, repository->name);
        if (named_part(package.path, part) && part != repository->name && !std::ranges::contains(repository->parts, part))
            repository->parts.push_back(part);
    }
    for (const auto& project : closure->projects) {
        const auto found = std::ranges::find(out, project.name, &Repository::name);
        if (found == out.end() || !found->closure.empty()) continue;  // a project's first row: its most mature part's
        for (const auto& cell : project.items) {
            using mlibs::devtools::closure::Mark;
            found->closure += cell.mark == Mark::pass ? 'p' : cell.mark == Mark::owed ? 'o' : cell.mark == Mark::exempt ? 'e' : '-';
        }
    }
    std::ranges::stable_sort(out, {}, &Repository::layer);
    return out;
}

std::string written(const std::vector<Repository>& repositories, std::string_view date) {
    std::string out = std::format(
        "// The facts the page draws, read from the repositories by `meng-system org` on {}: do not edit.\n"
        "// Each repository, lowest layer first: its layer, tier and sentence (its identity), its packages' own names, how\n"
        "// many of its packages are stable, preview and experimental, and its closure checklist's ten items (p passed,\n"
        "// o owed, e an exception, - not required; empty: not tracked).\n"
        "export const updated = {};\n\n"
        "export interface Repository {{\n  name: string;\n  layer: number;\n  tier: string;\n  summary: string;\n  parts: string[];\n"
        "  labels: number[];\n  closure: string;\n}}\n\n"
        "export const repositories: Repository[] = [\n",
        date, literal(date));
    for (const auto& repository : repositories) {
        std::string parts;
        for (const auto& part : repository.parts) parts += std::format("{}{}", parts.empty() ? "" : ", ", literal(part));
        out += std::format("  {{ name: {}, layer: {}, tier: {}, summary: {},\n    parts: [{}],\n    labels: [{}, {}, {}], closure: {} }},\n",
                           literal(repository.name), repository.layer, literal(repository.tier), literal(repository.summary), parts,
                           repository.labels[0], repository.labels[1], repository.labels[2], literal(repository.closure));
    }
    return out + "];\n";
}

int run(const fs::path& root, const Asked& asked) {
    const auto failed = [](std::string_view what) {
        std::cerr << process::program_name() << " org: " << what << '\n';
        return 1;
    };
    const auto repositories = read(root);
    if (!repositories) return failed(repositories.error());
    const std::string text = written(*repositories, process::today());
    std::ofstream(root / path_of(data_file), std::ios::binary) << text;
    std::println("wrote {} ({} repositories)", data_file, repositories->size());

    if (asked.pictures) {
        // Drawn as it was designed: the page in Meng Studio's player (no window: SDL's offscreen driver), each board
        // captured as SVG through the agent endpoint (`mstudio agent capture`), the other board shown by its switch.
        const auto built = process::build(root, {"-p", "modules/projects/mstudio/apps/mstudio-player", "-p", "modules/projects/mstudio/apps/mstudio"});
        if (!built) return failed(built.error());
        const auto artifact = [&](std::string_view name) -> std::optional<fs::path> {
            const auto found = std::ranges::find(*built, std::string(name), &process::Artifact::name);
            return found == built->end() ? std::nullopt : std::optional(found->path);
        };
        const auto player = artifact("mstudio-player");
        const auto studio = artifact("mstudio");
        if (!player || !studio) return failed("the build made no mstudio-player or mstudio");
        namespace os_process = mcpplibs::os::process;
        os_process::spawn_options spawn;
        spawn.program = mcpplibs::os::fs::utf8(*player);
        spawn.args = {"--manifest", mcpplibs::os::fs::utf8(root / path_of(design_directory))};
        spawn.env = {{"SDL_VIDEO_DRIVER", "offscreen"}};
        spawn.in = os_process::stdio::null;
        spawn.out = os_process::stdio::null;
        spawn.err = os_process::stdio::null;
        auto running = os_process::process::spawn(spawn);
        if (!running) return failed(std::format("{} did not start", mcpplibs::os::fs::utf8(*player)));
        const auto stop = [&] {
            running->terminate();
            if (!running->wait_for(std::chrono::seconds(5)).value_or(std::nullopt)) running->kill();
            static_cast<void>(running->wait());
        };
        const std::string program = mcpplibs::os::fs::utf8(*studio);
        const auto agent = [&](std::vector<std::string> args) {
            args.insert(args.begin(), "agent");
            return process::output(root, program, std::move(args), {.merged = true, .timeout = std::chrono::seconds(60)});
        };
        bool listening = false;
        for (int attempt = 0; attempt < 60 && !listening; ++attempt) {
            if (const auto listed = agent({"ls"}); listed && listed->contains(app_id)) listening = true;
            else std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        if (!listening) {
            stop();
            return failed(std::format("{} did not come to the agent endpoint", app_id));
        }
        std::error_code error;
        fs::create_directories(root / path_of(pictures_directory), error);
        for (const std::string_view board : {"architecture", "progress"}) {
            // The board shown by its switch (the group's value: whichever is shown now).
            const auto switched = agent({"act", std::string(app_id), "main/switch/board", "set_value", "--args", std::format(R"({{"value":"{}"}})", board)});
            const auto settled = agent({"wait", std::string(app_id), "--settled", "--timeout", "10"});
            const std::string out = mcpplibs::os::fs::utf8(root / path_of(pictures_directory) / path_of(std::format("{}.svg", board)));
            const auto captured = agent({"capture", std::string(app_id), "--node", std::format("main/{}", board), "--format", "svg", "--out", out});
            if (!switched || !settled || !captured) {
                stop();
                return failed(std::format("{}: {}", board, !switched ? switched.error() : !settled ? settled.error() : captured.error()));
            }
            std::println("drew {}/{}.svg", pictures_directory, board);
        }
        stop();
    }

    if (asked.push) {
        // The organisation's repository: system/org as its tree, a commit that says the date and what changed.
        const fs::path clone = root / "target" / "org" / "clone";
        std::error_code error;
        const auto git = [&](std::vector<std::string> args) {
            return process::output(clone, "git", std::move(args), {.cwd = clone, .merged = true});
        };
        if (!fs::exists(clone / ".git", error)) {
            fs::create_directories(clone.parent_path(), error);
            if (auto cloned = process::output(clone.parent_path(), "git", {"clone", "--quiet", asked.address, "clone"}, {.cwd = clone.parent_path(), .merged = true});
                !cloned)
                return failed(std::format("clone {}: {}", asked.address, cloned.error()));
        }
        if (auto fetched = git({"fetch", "--quiet", "origin"}); !fetched) return failed(fetched.error());
        const bool has_main = git({"rev-parse", "--verify", "--quiet", "origin/main"}).has_value();
        if (has_main)
            if (auto checked = git({"checkout", "--quiet", "-B", "main", "origin/main"}); !checked) return failed(checked.error());
        for (const auto& entry : fs::directory_iterator(clone, error))
            if (entry.path().filename() != ".git") fs::remove_all(entry.path(), error);
        // What the organisation's repository holds: its documents, the pictures and the design's sources.
        const fs::path from = root / "system" / "org";
        for (const auto& entry : fs::recursive_directory_iterator(from, error)) {
            const std::string relative = mcpplibs::os::fs::utf8(entry.path().lexically_relative(from));
            // The designer's own state (.omui/: its history, pictures) stays; the replay is the design's record.
            if (!entry.is_regular_file(error) || relative.contains(".omui/") || relative.contains("/target/")) continue;
            if (relative == "design/build.mcpp" || relative.starts_with("design/tests/")) continue;  // its program's build and test: this tree's
            const fs::path to = clone / entry.path().lexically_relative(from);
            fs::create_directories(to.parent_path(), error);
            if (relative == "design/mcpp.toml") {
                // The application's metadata (its id, title, size, scripts: what a player reads), not this tree's build.
                const std::string text = mcpplibs::os::fs::read(entry.path()).value_or("");
                std::ofstream(to, std::ios::binary) << text.substr(0, text.find("\n[targets.")) << '\n';
                continue;
            }
            fs::copy_file(entry.path(), to, fs::copy_options::overwrite_existing, error);
        }
        if (auto added = git({"add", "-A"}); !added) return failed(added.error());
        if (git({"diff", "--cached", "--quiet"}).has_value()) {
            std::println("the organisation's repository is current");
            return 0;
        }
        const std::string message = std::format("profile: the architecture and progress, read from the repositories on {}", process::today());
        if (auto committed = git({"commit", "--quiet", "-m", message}); !committed) return failed(committed.error());
        if (auto pushed = git({"push", "--quiet", "origin", "HEAD:main"}); !pushed) return failed(pushed.error());
        std::println("pushed to {} main", asked.address);
    }
    return 0;
}

}  // namespace meng::system::org
