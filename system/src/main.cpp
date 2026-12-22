// meng-system: the system's tool (design 2026-12-17 §4.4, §5.1, D-312) — every repository's commands over the whole tree
// before the cut-over (mlibs.devtools', omui's, Meng Studio's, the showcase's and the site's), and mui's own: the export of each
// repository (split), the release channel (release), the platforms' table (platforms) and CI's matrix on this machine
// (local).
import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import nlohmann.json;
import mlibs.hash;
import mlibs.image;
import mlibs.version;
import mlibs.devtools.program;
import mlibs.devtools.repos;
import mlibs.devtools.run;
import omui.devtools.check;
import omui.devtools.program;
import mstudio.devtools.program;
import showcase.devtools.program;
import site.devtools.program;
import omui.devtools.templates;
import meng.system.cutover;
import meng.system.org;
import meng.system.platforms;
import meng.system.release;
import meng.system.split;

namespace cmd = mcpplibs::cmdline;
namespace fs = std::filesystem;
namespace run = mlibs::devtools::run;
namespace templates = omui::devtools::templates;
using json = nlohmann::json;
using mlibs::devtools::program::Command;
using mlibs::devtools::program::root;

namespace {

// The copy of mcpp-index this machine's home keeps (`--index` names another).
fs::path mcpp_index_of(const cmd::ParsedArgs& options) {
    if (const auto given = options.value("index")) return mcpplibs::os::fs::from_utf8(*given);
    if (const auto home = mcpplibs::os::env::get("MCPP_HOME"); home && !home->empty())
        return mcpplibs::os::fs::from_utf8(*home) / "indices" / "mcpplibs";
    if (const auto user = mcpplibs::os::env::get(mcpplibs::os::env::get("HOME") ? "HOME" : "USERPROFILE"); user && !user->empty())
        return mcpplibs::os::fs::from_utf8(*user) / ".mcpp" / "indices" / "mcpplibs";
    return {};
}

// `release index`: the templates' closure, what blocks publishing it, and its mcpp-index descriptors.
int release_index(const cmd::ParsedArgs& options, const fs::path& root, std::span<const std::string> also = {}) {
    namespace release = meng::system::release;
    const auto made = release::closure(root, also);
    if (!made) {
        std::cerr << run::program_name() << " release index: " << made.error() << '\n';
        return 2;
    }
    const fs::path index = mcpp_index_of(options);
    const auto missing = release::missing_from(index, made->external);

    std::map<std::string, std::map<std::string, int>> counts;  // project → maturity → packages
    json listed = json::array();
    for (const auto& package : made->packages) {
        const std::string project = package.name.substr(0, package.name.find('.'));
        ++counts[project][package.maturity.empty() ? "unlabelled" : package.maturity];
        std::println("  {:<34} {:<12} {:<6} {}{}", package.name,
                     package.maturity.empty() ? "-" : package.maturity,
                     package.built ? "built" : "feature", package.path,
                     package.outside.empty() ? ""
                                             : std::format("  [{} strings leave its directory]",
                                                           package.outside.size()));
        listed.push_back({{"name", package.name},
                          {"path", package.path},
                          {"version", package.version},
                          {"maturity", package.maturity},
                          {"built", package.built},
                          {"outside", package.outside},
                          {"external", package.external},
                          {"descriptor", release::descriptor_path(package)},
                          {"archive", std::format("{}-{}.tar.gz", package.name, package.version)}});
    }
    const auto built = std::ranges::count_if(made->packages, &release::Package::built);
    std::println("roots: {}", made->roots.size());
    std::println("closure: {} packages ({} built with a template's features, {} reached only by "
                 "another feature)",
                 made->packages.size(), built,
                 made->packages.size() - static_cast<std::size_t>(built));
    for (const auto& [project, by_maturity] : counts) {
        std::string line;
        for (const auto& [maturity, count] : by_maturity)
            line += std::format(" {} {}", count, maturity);
        std::println("  {}:{}", project, line);
    }
    std::println("external: {} ({} not in the index at {})", made->external.size(), missing.size(),
                 mcpplibs::os::fs::utf8(index));
    for (const auto& named : missing)
        std::println("  missing {}", named);
    for (const auto& problem : made->problems)
        std::println("problem: {}", problem);
    if (options.is_flag_set("list"))
        return made->problems.empty() ? 0 : 1;

    // Each member's archive, its sum and its descriptor are mcpp publish's own (2026.11.17.2: by identity, siblings at their
    // own versions; mcpp#947): a dry run over the closure — nothing leaves this machine — then laid out as the index is.
    // target/dist is where mcpp publish writes, a real publish's archives too: cleared only when empty or this command's
    // own (its mark), else left alone and the run refused.
    std::error_code error;
    const fs::path dist = root / "target" / "dist";
    const fs::path mark = dist / ".omui-release-index";
    if (fs::exists(dist, error) && !fs::is_empty(dist, error) && !fs::exists(mark, error)) {
        std::cerr << std::format("{} release index: {} holds what another publish wrote; move it away (or remove it) and run again\n", run::program_name(),
                                 mcpplibs::os::fs::utf8(dist));
        return 1;
    }
    fs::remove_all(dist, error);  // what this run writes, nothing an earlier one left
    std::vector<std::string> args{"publish", "--dry-run", "--allow-dirty"};
    if (const auto tag = options.value("tag")) args.insert(args.end(), {"--tag", *tag});
    for (const auto& package : made->packages) args.insert(args.end(), {"-p", package.name});
    const auto published = mlibs::devtools::run::program(root, "mcpp", args, {.merged = true});
    if (!published || published->status != 0) {
        const std::string said = published ? published->out : published.error();
        std::cerr << run::program_name() << " release index: mcpp publish --dry-run: " << said.substr(said.size() > 3000 ? said.size() - 3000 : 0) << '\n';
        return 1;
    }
    const fs::path out = options.value("out") ? mcpplibs::os::fs::from_utf8(*options.value("out"))
                                              : root / "target" / "release" / "index";
    std::ofstream(mark, std::ios::binary) << "written by " << run::program_name() << " release index (a dry run); safe to remove\n";
    fs::remove_all(out, error);
    // Its sums, one line an archive, a file a release tag (SHA256SUMS, or SHA256SUMS-<tag> when the closure spans several
    // versions: spec's is its own): each of the closure's archives in one of them, or the run is not the whole of it.
    std::string sums;
    std::vector<fs::path> sum_files;
    for (const auto& entry : fs::directory_iterator(dist, error))
        if (mcpplibs::os::fs::utf8(entry.path().filename()).starts_with("SHA256SUMS")) {
            sum_files.push_back(entry.path());
            sums += mcpplibs::os::fs::read(entry.path()).value_or("");
        }
    for (const auto& package : made->packages)
        if (!sums.contains(std::format("  {}-{}.tar.gz", package.name, package.version))) {
            std::cerr << std::format("{} release index: mcpp publish wrote no sum for {}-{}.tar.gz\n", run::program_name(), package.name, package.version);
            return 1;
        }
    for (const auto& package : made->packages) {
        const fs::path file = out / mcpplibs::os::fs::from_utf8(release::descriptor_path(package));
        fs::create_directories(file.parent_path(), error);
        fs::copy_file(dist / (release::descriptor_name(package.name) + ".lua"), file, fs::copy_options::overwrite_existing, error);
        if (error) {
            std::cerr << std::format("{} release index: {}.lua from mcpp publish: {}\n", run::program_name(), release::descriptor_name(package.name), error.message());
            return 1;
        }
    }
    for (const auto& file : sum_files)
        if (fs::copy_file(file, out / file.filename(), fs::copy_options::overwrite_existing, error); error) {
            std::cerr << std::format("{} release index: {}: {}\n", run::program_name(), mcpplibs::os::fs::utf8(file.filename()), error.message());
            return 1;
        }
    const json summary{{"roots", made->roots},
                       {"packages", listed},
                       {"external", made->external},
                       {"missing", missing},
                       {"problems", made->problems}};
    std::ofstream(out / "closure.json", std::ios::binary) << summary.dump(2) << '\n';
    std::println("written: {} descriptors and closure.json under {}", made->packages.size(),
                 mcpplibs::os::fs::utf8(out));
    return made->problems.empty() ? 0 : 1;
}

// What a directory holds, in bytes.
std::uintmax_t bytes_under(const fs::path& directory) {
    std::uintmax_t total = 0;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(directory, fs::directory_options::skip_permission_denied, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error))
        if (it->is_regular_file(error) && !it->is_symlink(error)) total += it->file_size(error);
    return total;
}

// `release try` (E1): the release tried on this machine as a new user meets it. A clean mcpp home whose default
// index is mcpp-index with this tree's descriptors in it — their archives seeded into the home's store, as mcpp's
// docs say a payload is used before it is published (11): nothing leaves this machine — then a project from a
// template, built, and its first window drawn (SDL's offscreen driver). Its report: <work>/try.json.
// The omui tool as a release ships it (E2): the command; the player built with the designer, which `omui dev` and
// `omui run` run a TypeScript application of this release through (nothing built); the development host — each
// packed as mcpp packs a program (dist, stripped, vendored: its libraries with it, not the C library), in one
// directory (bin/, share/, licenses/), its archive and its xlings descriptor (omui.lua: xlings installs it onto its
// own C library and graphics stack, red 142).
int release_tool(const cmd::ParsedArgs& options, const fs::path& root) {
    namespace run = mlibs::devtools::run;
    namespace release = meng::system::release;
    const fs::path out = options.value("out") ? fs::absolute(mcpplibs::os::fs::from_utf8(*options.value("out"))) : root / "target/release/tool";
    struct Part {
        std::string_view program, member, features;
    };
    constexpr std::array<Part, 4> parts{{{"omui", "modules/projects/omui/tools/cli", ""},
                                         {"omui-player", "modules/projects/omui/entry/player", ""},
                                         {"mstudio-player", "modules/projects/mstudio/apps/mstudio-player", ""},
                                         {"mstudio-devhost", "modules/projects/mstudio/apps/mstudio-devhost", ""}}};
    // The release's version: the command's package's (the player it ships says the same).
    std::string version;
    for (const auto line : std::views::split(mcpplibs::os::fs::read(root / parts[0].member / "mcpp.toml").value_or(""), '\n'))
        if (const std::string_view text(line.begin(), line.end()); version.empty() && text.starts_with("version"))
            if (const auto open = text.find('"'), close = text.rfind('"'); open != std::string_view::npos && close > open)
                version = std::string(text.substr(open + 1, close - open - 1));
    std::error_code error;
    fs::remove_all(out, error);
    fs::create_directories(out, error);
    fs::path dir;
    for (const Part& part : parts) {
        // Vendored (red 142): no C library in it; xlings installs it onto its own (release::xlings_descriptor).
        const auto packed = release::pack_program(root, part.program, part.member, part.features);
        if (!packed) {
            std::cerr << std::format("{} release tool: {}\n", run::program_name(), packed.error());
            return 1;
        }
        const fs::path made = *packed;
        if (dir.empty()) {
            // <package>-<version>-<triple>: the triple the programs run on
            const std::string name = mcpplibs::os::fs::utf8(made.filename()), prefix = std::format("-{}-", version);
            const auto at = name.find(prefix);
            dir = out / std::format("omui-{}-{}", version, at == std::string::npos ? std::string("unknown") : name.substr(at + prefix.size()));
        }
        fs::copy(made, dir, fs::copy_options::recursive | fs::copy_options::skip_existing, error);
        if (error) {
            std::cerr << std::format("{} release tool: {}: {}\n", run::program_name(), mcpplibs::os::fs::utf8(made), error.message());
            return 1;
        }
    }
    fs::create_directories(dir / "licenses/omui", error);
    fs::copy_file(root / "LICENSE", dir / "licenses/omui/LICENSE", fs::copy_options::overwrite_existing, error);
    // What the player it ships says it is: this release (the command runs an application through it only then).
    // On the C library xlings installs it onto.
    const auto loader = release::xlings_loader(dir);
    if (!loader) {
        std::cerr << std::format("{} release tool: {}\n", run::program_name(), loader.error());
        return 1;
    }
    std::vector<std::string> asked(loader->begin() + 1, loader->end());
    asked.insert(asked.end(), {mcpplibs::os::fs::utf8(dir / "bin/omui-player"), "--version"});
    const auto said = run::program(root, loader->front(), std::move(asked), {.cwd = root, .merged = true});
    std::string answered = said ? said->out : said.error();
    while (!answered.empty() && (answered.back() == '\n' || answered.back() == '\r')) answered.pop_back();
    if (!said || said->status != 0 || answered != version) {
        std::cerr << std::format("{} release tool: bin/omui-player says `{}`, the release is {}\n", run::program_name(), answered, version);
        return 1;
    }
    const fs::path archive = out / std::format("{}.tar.gz", mcpplibs::os::fs::utf8(dir.filename()));
    // No hard links: xlings extracts them with link(2), which some systems refuse.
    if (auto packed = run::output(root, "tar", {"--hard-dereference", "-C", mcpplibs::os::fs::utf8(out), "-czf", mcpplibs::os::fs::utf8(archive), mcpplibs::os::fs::utf8(dir.filename())});
        !packed) {
        std::cerr << std::format("{} release tool: tar: {}\n", run::program_name(), packed.error());
        return 1;
    }
    // Its sha256 and its xlings descriptor (omui.lua): what its programs ask of the machine, read from them.
    const std::string sha256 = mlibs::hash::sha256_hex(mcpplibs::os::fs::read(archive).value_or(""));
    (void)mcpplibs::os::fs::write(fs::path(archive).concat(".sha256"), std::format("{}  {}\n", sha256, mcpplibs::os::fs::utf8(archive.filename())));
    release::XlingsRelease described{
        .name = "omui",
        .description = "omui: the command, the player a TypeScript application of this release runs through, and Meng Studio's development player and host",
        .about = "omui: the tool of an omui release (E2). Written by `meng-system release tool`: `omui new`, `omui dev` and\n"
                 "`omui run` of a TypeScript application through the player it ships, nothing compiled.",
        .programs = {"omui", "omui-player", "mstudio-player", "mstudio-devhost"},
        .categories = {"gui", "tools"},
        .keywords = {"omui", "openmui", "ui", "agent"},
        .versions = {{.version = version, .url = release::release_url(version, mcpplibs::os::fs::utf8(archive.filename())), .sha256 = sha256}},
        .wants = release::wants_of(dir),
    };
    // The omui command makes, builds and packs through mcpp (D-150): the workspace's mcpp, at least.
    const nlohmann::json workspace = nlohmann::json::parse(mcpplibs::os::fs::read(root / ".xlings.json").value_or("{}"), nullptr, false);
    if (!workspace.is_discarded() && workspace.contains("workspace") && workspace["workspace"].contains("mcpp"))
        described.starts.push_back(std::format("xim:mcpp@>={}", workspace["workspace"]["mcpp"].get<std::string>()));
    if (auto written = mcpplibs::os::fs::write(out / "omui.lua", release::xlings_descriptor(described)); !written) {
        std::cerr << std::format("{} release tool: omui.lua: {}\n", run::program_name(), written.error().message());
        return 1;
    }
    for (const Part& part : parts)
        std::println("  bin/{:13} {:>10} B", part.program, fs::file_size(dir / "bin" / std::string(part.program), error));
    std::string wanted = described.wants.glibc.empty() ? std::string() : std::format("xim:glibc@>={}", described.wants.glibc);
    for (const auto& package : described.wants.packages) wanted += std::format("{}{}", wanted.empty() ? "" : ", ", package);
    for (const auto& package : described.starts) wanted += std::format("{}{}", wanted.empty() ? "" : ", ", package);
    std::println("release tool: {} ({} B, archive {} B); omui.lua wants {}{}", mcpplibs::os::fs::utf8(dir), bytes_under(dir), fs::file_size(archive, error), wanted,
                 described.wants.graphics ? ", xim:graphics" : "");
    return 0;
}

int release_try(const cmd::ParsedArgs& options, const fs::path& root) {
    namespace release = meng::system::release;
    namespace run = mlibs::devtools::run;
    using clock = std::chrono::steady_clock;
    const std::string template_name(options.value("template").value_or("app-ts"));
    const fs::path work = options.value("work") ? fs::absolute(mcpplibs::os::fs::from_utf8(*options.value("work")))
                                                : fs::absolute(root / "target/release/try");
    const fs::path base = mcpp_index_of(options);
    json report{{"commit", run::commit(root)}, {"date", run::today()}, {"template", template_name}, {"steps", json::array()}};
    const auto written = [&] { std::ofstream(work / "try.json", std::ios::binary) << report.dump(2) << '\n'; };
    const auto failed = [&](std::string_view step, const std::string& why) {
        report["steps"].push_back({{"step", step}, {"ok", false}, {"why", why}});
        written();
        std::cerr << std::format("{} release try: {}: {}\n", run::program_name(), step, why.substr(why.size() > 4000 ? why.size() - 4000 : 0));
        return 1;
    };
    const auto passed = [&](std::string_view step, clock::time_point since, json more = json::object()) {
        const double seconds = std::chrono::duration<double>(clock::now() - since).count();
        more["step"] = step;
        more["ok"] = true;
        more["seconds"] = std::round(seconds * 10) / 10;
        report["steps"].push_back(more);
        std::println("ok   {} ({:.1f} s)", step, seconds);
    };
    std::error_code error;

    // This tree's archives and descriptors: release index (a dry run of mcpp publish).
    // The independent consumers' packages are in it too when they are to be built (`--consumers`, closure item 9).
    std::vector<std::pair<release::Consumer, release::ByVersion>> consumers;
    std::vector<std::string> also;
    if (options.is_flag_set("consumers")) {
        std::map<std::string, std::string> members;
        for (const auto& [name, version] : release::member_versions(root)) members[name] = version;
        for (release::Consumer& consumer : release::consumers()) {
            const auto manifest = mcpplibs::os::fs::read(root / consumer.fixture / "mcpp.toml.in");
            if (!manifest) return failed("consumers", std::format("no {}/mcpp.toml.in", consumer.fixture));
            auto named = release::by_version(*manifest, members);
            if (!named) return failed("consumers", std::format("{}: {}", consumer.name, named.error()));
            for (const std::string& package : named->packages)
                if (!std::ranges::contains(also, package)) also.push_back(package);
            consumers.emplace_back(std::move(consumer), std::move(*named));
        }
    }
    if (const int indexed = release_index(options, root, also); indexed != 0) return indexed;
    const fs::path descriptors = root / "target/release/index", dist = root / "target/dist";
    const auto closure = json::parse(mcpplibs::os::fs::read(descriptors / "closure.json").value_or("{}"), nullptr, false);
    if (closure.is_discarded() || !closure.contains("packages")) return failed("index", "release index wrote no closure.json");
    fs::remove_all(work, error);
    fs::create_directories(work, error);

    // The stand-in for the index a release will be in: this machine's copy of mcpp-index, this tree's descriptors
    // added as mcpp publish wrote them — a git repository the clean home reads as its default index.
    auto since = clock::now();
    const fs::path index = work / "index";
    if (base.empty() || !fs::exists(base / "pkgs", error)) return failed("index", std::format("no copy of mcpp-index at {} (--index names one)", mcpplibs::os::fs::utf8(base)));
    fs::copy(base, index, fs::copy_options::recursive, error);
    if (error) return failed("index", std::format("copying {}: {}", mcpplibs::os::fs::utf8(base), error.message()));
    fs::remove_all(index / ".git", error);
    for (const auto& package : closure["packages"]) {
        const std::string relative = package.value("descriptor", "");
        fs::create_directories((index / relative).parent_path(), error);
        fs::copy_file(descriptors / relative, index / relative, fs::copy_options::overwrite_existing, error);
        if (error) return failed("index", std::format("{}: {}", relative, error.message()));
    }
    const std::string index_path = mcpplibs::os::fs::utf8(index);
    for (const std::vector<std::string>& args : {std::vector<std::string>{"-C", index_path, "init", "-q"},
                                                 std::vector<std::string>{"-C", index_path, "add", "-A"},
                                                 std::vector<std::string>{"-C", index_path, "-c", "user.name=meng-system", "-c",
                                                                          "user.email=meng-system@localhost", "-c", "commit.gpgsign=false",
                                                                          "commit", "-q", "-m", "mcpp-index with this tree's descriptors (release try)"}})
        if (auto git = run::output(root, "git", args); !git) return failed("index", git.error());
    passed("index", since, {{"packages", closure["packages"].size()}});

    // A clean home: its own store, toolchains and index (MCPP_HOME), the stand-in as its default index.
    since = clock::now();
    const fs::path home = work / "home";
    const std::vector<std::pair<std::string, std::string>> in_home{{"MCPP_HOME", mcpplibs::os::fs::utf8(home)},
                                                                   {"MCPP_JOBS", std::to_string(run::share_of_machine())}};
    const auto mcpp = [&](std::vector<std::string> args, const fs::path& cwd, std::vector<std::pair<std::string, std::string>> extra = {}) {
        run::How how{.cwd = cwd, .merged = true, .variables = in_home};
        how.variables.insert(how.variables.end(), extra.begin(), extra.end());
        return run::program(root, "mcpp", std::move(args), how);
    };
    const auto ok = [](const std::expected<run::Ran, std::string>& ran) { return ran && ran->status == 0; };
    const auto said = [](const std::expected<run::Ran, std::string>& ran) { return ran ? ran->out : ran.error(); };
    if (auto made = mcpp({"self", "init"}, work); !ok(made)) return failed("home", said(made));
    const std::string config = release::with_default_index(mcpplibs::os::fs::read(home / "config.toml").value_or(""), mcpplibs::os::fs::generic_utf8(index));
    if (config.empty()) return failed("home", "the new home's config.toml has no [index.repos.\"mcpplibs\"]");
    std::ofstream(home / "config.toml", std::ios::binary) << config;
    if (auto updated = mcpp({"index", "update"}, work); !ok(updated)) return failed("home", said(updated));
    // Each archive where the home's store keeps the payload of that version.
    std::map<std::string, std::string> versions;
    for (const auto& package : closure["packages"]) versions[package.value("path", "")] = package.value("version", "");
    for (const auto& package : closure["packages"]) {
        const std::string text = mcpplibs::os::fs::read(descriptors / package.value("descriptor", "")).value_or("");
        const auto [namespace_, name] = release::identity_of(text);
        if (name.empty()) return failed("home", std::format("{}: its descriptor states no name", package.value("name", "")));
        const fs::path into = home / release::store_path(namespace_, name, package.value("version", ""));
        fs::create_directories(into, error);
        const fs::path archive = dist / package.value("archive", "");
        if (auto unpacked = run::output(root, "tar", {"-xzf", mcpplibs::os::fs::utf8(archive), "-C", mcpplibs::os::fs::utf8(into)}); !unpacked)
            return failed("home", std::format("{}: {}", mcpplibs::os::fs::utf8(archive.filename()), unpacked.error()));
        std::ofstream(into / ".xpkg.lua", std::ios::binary) << text;
        // What publish left as paths, pinned to the members' versions (mcpp#962; the stand-in's alone).
        const fs::path manifest = into / mcpplibs::os::fs::from_utf8(std::format("{}-{}", package.value("name", ""), package.value("version", ""))) / "mcpp.toml";
        auto made_pinned = release::pinned(mcpplibs::os::fs::read(manifest).value_or(""), package.value("path", ""), versions);
        if (!made_pinned) return failed("home", std::format("{}: {}", mcpplibs::os::fs::utf8(manifest), made_pinned.error()));
        std::ofstream(manifest, std::ios::binary) << *made_pinned;
    }
    passed("home", since);

    // Projects of their own, each naming this tree's packages by version alone: built and run from the index.
    for (const auto& [consumer, named] : consumers) {
        since = clock::now();
        const fs::path project = work / "consumers" / std::string(consumer.name), pictures = project / "pictures";
        fs::create_directories(pictures, error);
        fs::copy(root / consumer.fixture / "src", project / "src", fs::copy_options::recursive, error);
        std::ofstream(project / "mcpp.toml", std::ios::binary) << named.manifest;
        const std::string step = std::format("consumer {}", consumer.name);
        std::vector<std::string> args{"run"};
        if (!consumer.arguments.empty()) args.push_back("--");
        for (const std::string& argument : consumer.arguments) args.push_back(argument == "{out}" ? mcpplibs::os::fs::utf8(pictures) : argument);
        const auto ran = mcpp(std::move(args), project);
        std::ofstream(project / "run.log", std::ios::binary) << said(ran);
        if (!ok(ran)) return failed(step, said(ran));
        // Its packages came from the index: nothing of this checkout is in what was resolved.
        if (const auto lock = mcpplibs::os::fs::read(project / "mcpp.lock").value_or(""); lock.contains(mcpplibs::os::fs::generic_utf8(root / "modules")))
            return failed(step, "its lock names this checkout's modules");
        passed(step, since, {{"packages", named.packages}});
    }

    // With the omui tool (E2): `omui new`, then the first window through the player it ships — nothing compiled;
    // new to first window within a minute on this home (the downloads are the seeded store's).
    if (const auto tool_text = options.value("tool")) {
        // The tool installed as a user installs it (red 142): through xlings from its descriptor (omui.lua), in an xlings
        // home of its own, onto xlings' C library and graphics stack; the host's (glibc 2.39 here) is never used. Its
        // archive seeded where xlings downloads to (nothing is published); its dependencies from this machine's store.
        const fs::path released = fs::absolute(mcpplibs::os::fs::from_utf8(*tool_text));
        fs::path archive;
        for (const auto& entry : fs::directory_iterator(released, error))
            if (const std::string name = mcpplibs::os::fs::utf8(entry.path().filename()); name.starts_with("omui-") && name.ends_with(".tar.gz")) archive = entry.path();
        if (archive.empty() || !fs::exists(released / "omui.lua", error))
            return failed("tool", std::format("no omui.lua and omui-*.tar.gz in {} ({} release tool)", *tool_text, run::program_name()));
        since = clock::now();
        // Outside any project: inside the checkout, xlings would take the checkout's .xlings.json as the scope of what
        // the home installs and its shims run.
        const fs::path xlings_home = fs::temp_directory_path() / "omui-release-xlings";
        const auto in_xlings = release::xlings_home(root, xlings_home, released / "omui.lua");
        if (!in_xlings) return failed("tool: install", in_xlings.error());
        fs::create_directories(xlings_home / "data/runtimedir", error);
        fs::remove(xlings_home / "data/runtimedir" / archive.filename(), error);
        fs::copy_file(archive, xlings_home / "data/runtimedir" / archive.filename(), error);
        const auto xlings = [&](std::vector<std::string> args) {
            return run::program(root, mcpplibs::os::fs::utf8(xlings_home / "bin/xlings"), std::move(args),
                                {.cwd = xlings_home, .merged = true, .variables = in_xlings->variables, .unset = in_xlings->unset, .timeout = std::chrono::seconds(900)});
        };
        (void)xlings({"remove", "omui", "-y", "--global"});
        if (auto installed = xlings({"install", "omui", "-y", "--global"}); !ok(installed)) return failed("tool: install", said(installed));
        // Its programs on PATH as xvm puts them, and where the package went.
        const fs::path shims = in_xlings->shims;
        fs::path installed;
        for (const auto& package : fs::directory_iterator(xlings_home / "data/xpkgs", error))
            if (mcpplibs::os::fs::utf8(package.path().filename()).ends_with("-x-omui"))
                for (const auto& version : fs::directory_iterator(package.path(), error)) installed = version.path();
        if (!fs::exists(shims / "omui", error) || !fs::exists(shims / "omui-player", error) || installed.empty())
            return failed("tool: install", std::format("no omui and omui-player shims in {}, or no package under its xpkgs", mcpplibs::os::fs::utf8(shims)));
        passed("tool: install", since, {{"package_bytes", bytes_under(installed)}, {"archive_bytes", fs::file_size(archive, error)}});
        // The project outside any checkout (fonts, the source tree's fallbacks: none of them here).
        const fs::path scratch = fs::temp_directory_path() / "omui-release-try-tool";
        fs::remove_all(scratch, error);
        fs::create_directories(scratch, error);
        std::vector<std::pair<std::string, std::string>> with_tool = in_home;
        with_tool.insert(with_tool.end(), in_xlings->variables.begin(), in_xlings->variables.end());
        with_tool.emplace_back("PATH", std::format("{}:{}", mcpplibs::os::fs::utf8(shims), mcpplibs::os::env::get("PATH").value_or("/usr/bin:/bin")));
        const auto omui = [&](std::vector<std::string> args, const fs::path& cwd, std::vector<std::pair<std::string, std::string>> extra = {}) {
            run::How how{.cwd = cwd, .merged = true, .variables = with_tool, .unset = in_xlings->unset};
            how.variables.insert(how.variables.end(), extra.begin(), extra.end());
            return run::program(root, mcpplibs::os::fs::utf8(shims / "omui"), std::move(args), how);
        };
        since = clock::now();
        if (auto made = omui({"new", "hello", "--template", template_name}, scratch); !ok(made)) return failed("tool: new", said(made));
        const fs::path picture = scratch / "first.png";
        if (auto shown = omui({"run", "--", "--frames", "3", "--png", mcpplibs::os::fs::utf8(picture)}, scratch / "hello", {{"SDL_VIDEO_DRIVER", "offscreen"}});
            !ok(shown))
            return failed("tool: first window", said(shown));
        const double seconds = std::chrono::duration<double>(clock::now() - since).count();
        const auto dark = release::ink(picture);
        if (!dark) return failed("tool: first window", dark.error());
        fs::copy_file(picture, work / "first.png", fs::copy_options::overwrite_existing, error);
        if (fs::exists(scratch / "hello/target", error))
            return failed("tool: first window", "the project was built (hello/target is there): the player the tool ships was not used");
        // Its words drawn: dark pixels of the title and the count (no fonts found draws none).
        const std::size_t ink = dark->dark;
        if (ink < 200) return failed("tool: first window", std::format("{} dark pixels: its text was not drawn (the fonts the tool carries not found)", ink));
        if (seconds > 60) return failed("tool: first window", std::format("{:.1f} s from new to the first window: over the minute E2 allows", seconds));
        passed("tool: new to first window", since, {{"width", dark->width}, {"height", dark->height}, {"compiled", false}, {"ink_pixels", ink}, {"limit_seconds", 60}});
        fs::remove_all(scratch, error);
        report["ok"] = true;
        written();
        std::println("release try (tool): ok — {}", mcpplibs::os::fs::utf8(work / "try.json"));
        return 0;
    }

    // A project from the template, as `omui new` makes one (mcpp new --template omui.sdk:…).
    since = clock::now();
    const std::string project_name = "hello";
    if (auto made = mcpp({"new", project_name, "--template", std::format("{}:{}", templates::template_package, template_name)}, work); !ok(made))
        return failed("new", said(made));
    const fs::path project = work / project_name;
    // Every template's project, made the same way: its manifest one that a strict TOML reader takes (the player reads
    // its own; mcpp's parser takes more, mcpp#964).
    std::string unreadable;
    for (const std::string_view other : templates::template_names) {
        const fs::path where = work / "new" / std::string(other);
        fs::create_directories(where, error);
        const std::string name = std::format("t_{}", other.substr(0, other.find('-')));
        if (auto made = mcpp({"new", name, "--template", std::format("{}:{}", templates::template_package, other)}, where); !ok(made))
            return failed("new", std::format("{}: {}", other, said(made)));
        if (const auto problem = templates::toml_problem(mcpplibs::os::fs::read(where / name / "mcpp.toml").value_or("")); !problem.empty())
            unreadable += std::format("{}: mcpp.toml:{}\n", other, problem);
    }
    if (!unreadable.empty()) return failed("new", unreadable);
    passed("new", since, {{"templates", templates::template_names.size()}});

    // Built: everything it needs from the index, the toolchain too, into the clean home.
    since = clock::now();
    if (auto built = mcpp({"build"}, project); !ok(built)) return failed("build", said(built));
    passed("build", since, {{"home_bytes", bytes_under(home)}, {"target_bytes", bytes_under(project / "target")}});

    // Its first window, drawn and read back (SDL's offscreen driver: the window path without a display).
    since = clock::now();
    const fs::path picture = work / "first.png";
    if (auto shown = mcpp({"run", "--", "--frames", "3", "--png", mcpplibs::os::fs::utf8(picture)}, project, {{"SDL_VIDEO_DRIVER", "offscreen"}});
        !ok(shown))
        return failed("first window", said(shown));
    auto image = mlibs::image::load_png(picture);
    if (!image) return failed("first window", std::format("{}: {}", mcpplibs::os::fs::utf8(picture), image.error()));
    std::set<std::uint32_t> colours;
    for (int y = 0; y < image->height && colours.size() < 64; y += 4) {
        const auto line = image->row(y);
        for (std::size_t x = 0; x + 4 <= line.size() && colours.size() < 64; x += 16)
            colours.insert(static_cast<std::uint32_t>(line[x]) << 24 | static_cast<std::uint32_t>(line[x + 1]) << 16 | static_cast<std::uint32_t>(line[x + 2]) << 8 | line[x + 3]);
    }
    if (colours.size() < 2) return failed("first window", "the first frame is one colour: nothing was drawn");
    passed("first window", since, {{"width", image->width}, {"height", image->height}, {"colours_sampled", colours.size()}});
    report["ok"] = true;
    written();
    std::println("release try: ok — {}", mcpplibs::os::fs::utf8(work / "try.json"));
    return 0;
}

int platforms(const cmd::ParsedArgs& options, const fs::path& root) {
    const auto table = mcpplibs::os::fs::read(root / "docs/release.platforms.xdef.json");
    if (!table) {
        std::cerr << run::program_name() << " platforms: cannot read docs/release.platforms.xdef.json\n";
        return 2;
    }
    int stale = 0;
    for (const std::string_view language : {"en", "zh"}) {
        const auto written = meng::system::platforms::page(*table, language);
        if (!written) {
            std::cerr << run::program_name() << " platforms: " << written.error() << '\n';
            return 2;
        }
        const fs::path target = root / "docs" / std::string(language) / "platforms.md";
        if (mcpplibs::os::fs::read(target) == *written) continue;
        if (options.is_flag_set("check")) {
            std::cerr << std::format("{} platforms: docs/{}/platforms.md is not current ({} platforms)\n", run::program_name(), language, run::program_name());
            ++stale;
            continue;
        }
        std::ofstream(target, std::ios::binary) << *written;
        std::cout << std::format("wrote docs/{}/platforms.md\n", language);
    }
    return stale ? 1 : 0;
}

// `split REPOSITORY` / `split --all [--test]`: a repository of the split exported from this tree (SP7).
int split_command(const cmd::ParsedArgs& asked, const fs::path& root) {
    if (const auto where = asked.value("where")) {
        // Where each path of this tree lands: `<repository>:<path>` (the form a document names another repository's file
        // by), `<address>` for the specification's, or nothing.
        const auto table = mlibs::devtools::repos::read(root);
        if (!table || !*table) {
            std::cerr << run::program_name() << " split --where: " << (table ? std::string("this tree has no system.repos.xdef.ts") : table.error()) << '\n';
            return 2;
        }
        int missing = 0;
        for (const auto part : std::views::split(std::string_view(*where), ',')) {
            const std::string path(part.begin(), part.end());
            if (const auto external = (*table)->external_of(path)) std::println("{}\t{}", path, (*table)->external.at(*external));
            else if (const auto landed = (*table)->place(path))
                std::println("{}\t{}:{}", path, (*table)->repositories[landed->repository].name, landed->path);
            else {
                std::println("{}\t(none)", path);
                ++missing;
            }
        }
        return missing == 0 ? 0 : 1;
    }
    if (asked.is_flag_set("all")) {
        const fs::path out = asked.value("out") ? mcpplibs::os::fs::from_utf8(*asked.value("out")) : root / "target" / "split";
        auto written = meng::system::split::write_all(root, out);
        if (!written) {
            std::cerr << run::program_name() << " split: " << written.error() << '\n';
            return 1;
        }
        for (const auto& name : *written) std::println("  {}", name);
        std::println("written to {}: {} trees{}", mcpplibs::os::fs::utf8(out), written->size(), asked.is_flag_set("test") ? "" : "; next: split --all --test");
        if (!asked.is_flag_set("test")) return 0;
        std::vector<std::string> only;
        for (const auto part : std::views::split(std::string_view(asked.value("only").value_or("")), ','))
            if (!part.empty()) only.emplace_back(part.begin(), part.end());
        const auto tested = meng::system::split::test(root, out, only, asked.value("profile").value_or("ci"));
        if (!tested) {
            std::cerr << run::program_name() << " split: " << tested.error() << '\n';
            return 2;
        }
        int failed = 0;
        for (const auto& one : *tested) {
            std::println("  {} {}", one.status == 0 ? "ok    " : "FAILED", one.repository);
            failed += one.status != 0;
        }
        std::println("the drill: {} of {} repositories pass on their own", tested->size() - static_cast<std::size_t>(failed), tested->size());
        return failed == 0 ? 0 : 1;
    }
    const std::string repository(asked.positional(0));
    if (repository.empty()) {
        std::cerr << run::program_name() << " split: name a repository (mlibs, omui, …) or give --all\n";
        return 2;
    }
    auto planned = meng::system::split::plan(root, repository);
    if (!planned) {
        std::cerr << run::program_name() << " split: " << planned.error() << '\n';
        return 2;
    }
    for (const auto& [here, there] : planned->members) std::println("  {} → {}", here, there.empty() ? std::string(".") : there);
    std::println("{}: {} members, {} files", repository, planned->members.size(), planned->files.size());
    if (asked.is_flag_set("list")) return 0;
    const fs::path out = asked.value("out") ? mcpplibs::os::fs::from_utf8(*asked.value("out")) : root / "target" / "split" / mcpplibs::os::fs::from_utf8(repository);
    if (auto written = meng::system::split::write(root, *planned, out); !written) {
        std::cerr << run::program_name() << " split: " << written.error() << '\n';
        return 1;
    }
    std::println("written to {}; its lower repositories are reached beside it (split --all writes them)", mcpplibs::os::fs::utf8(out));
    return 0;
}

// `release try | tool | runtime | index`: the release channel (RC3.1).
int release_command(const cmd::ParsedArgs& asked, const fs::path& root) {
    if (asked.subcommand_name() == "try") return release_try(asked.subcommand()->get(), root);
    if (asked.subcommand_name() == "tool") return release_tool(asked.subcommand()->get(), root);
    if (asked.subcommand_name() == "runtime") {
        const auto& given = asked.subcommand()->get();
        return meng::system::release::runtime(root, {.out = mcpplibs::os::fs::from_utf8(given.value("out").value_or("")),
                                       .version = given.value("version").value_or(""),
                                       .pack = !given.is_flag_set("no-pack"),
                                       .check = given.is_flag_set("check"),
                                       .home = mcpplibs::os::fs::from_utf8(given.value("home").value_or("")),
                                       .omui = mcpplibs::os::fs::from_utf8(given.value("omui").value_or(""))});
    }
    if (asked.subcommand_name() != "index") {
        std::cerr << "usage: " << run::program_name() << " release index [--out DIR] [--list] [--tag T] [--index DIR] | try [--template T] [--work DIR] [--tool DIR] | tool [--out DIR]\n";
        return 2;
    }
    return release_index(asked.subcommand()->get(), root);
}

// `local [MEMBER…] [--steps A,B]`: CI's matrix on this one Linux machine (wine for the Windows row), recorded for the tree:
// what `ci request` asks before a matrix (D-406).
int local_command(const cmd::ParsedArgs& given, const fs::path& root) {
    std::vector<std::string> members;
    for (std::size_t index = 0; index < given.positional_count(); ++index) members.push_back(given.positional(index));
    std::vector<std::string> steps;
    for (const auto part : std::views::split(std::string_view(given.value("steps").value_or("")), ','))
        if (!part.empty()) steps.emplace_back(part.begin(), part.end());
    return omui::devtools::check::matrix(root, members, steps);
}

std::vector<Command> commands() {
    using cmd::Arg, cmd::Option;
    std::vector<Command> out;
    out.push_back({.app = cmd::App("cutover")
        .description("The cut-over (design 2026-12-17 §7, SP9): each repository, lowest first, exported by address at the train's commits, committed on its design branch, pushed and proposed; the train written")
        .option(Option("only").takes_value().value_name("A,B").help("these repositories (still lowest first)"))
        .option(Option("work").takes_value().value_name("DIR").help("the clones and the exports (default: target/cutover)"))
        .option(Option("push").help("push each design branch (a repository's table entry names the account that may, else GH_TOKEN's)"))
        .option(Option("pr").help("open each repository's pull request from design to main when it has none, else bring its title and text up to date"))
        .option(Option("message").takes_value().value_name("TEXT").help("what the round's commit says after `<repository>: ` (default: the design checkpoint)"))
        .option(Option("restart").help("begin each design branch again from main: its commits replaced by one (pushed with a lease)"))
        .option(Option("ci").takes_value().value_name("LANES").help("the commit's last paragraph `CI: LANES` (test: each repository's tests run)"))
        .option(Option("merge").help("merge each repository's pull request into main with a merge commit, lowest first (at release quality)"))
                       .action([](const cmd::ParsedArgs& given) {
                           meng::system::cutover::Asked asked{.work = mcpplibs::os::fs::from_utf8(given.value("work").value_or("")),
                                                             .message = given.value("message").value_or(""),
                                                             .ci = given.value("ci").value_or(""),
                                                             .push = given.is_flag_set("push"), .pull_request = given.is_flag_set("pr"),
                                                             .restart = given.is_flag_set("restart"), .merge = given.is_flag_set("merge")};
                           for (const auto part : std::views::split(std::string_view(given.value("only").value_or("")), ','))
                               if (!part.empty()) asked.only.emplace_back(part.begin(), part.end());
                           return meng::system::cutover::run(root(), asked);
                       })});
    out.push_back({.app = cmd::App("org")
        .description("The organisation's page (design 2026-12-17 §14): every repository's facts written as the page's data, its two boards drawn into system/org/profile, the organisation's repository updated")
        .option(Option("no-pictures").help("only the data (system/org/design/app/progress.ts)"))
        .option(Option("push").help("make system/org the organisation's .github repository's main (GH_TOKEN for the account that may)"))
                       .action([](const cmd::ParsedArgs& given) {
                           return meng::system::org::run(root(), {.pictures = !given.is_flag_set("no-pictures"), .push = given.is_flag_set("push")});
                       })});
    out.push_back({.app = cmd::App("split")
        .description("A repository of the split exported from this tree (system.repos.xdef.ts; design 2026-12-17 SP7): its files where they land, its members' dependencies rewritten, a root manifest of its own")
        .arg(cmd::Arg("repository").help("its name (omui, mlibs, …); with --all, none"))
        .option(Option("all").help("every repository and the specification beside one another under --out (the drill: a lower repository reached beside it, by path)"))
        .option(Option("where").takes_value().value_name("PATH,…").help("only say where each path of this tree lands, as <repository>:<path>"))
        .option(Option("test").help("with --all: then each repository tested as a workspace of its own, lowest first (mcpp test --workspace)"))
        .option(Option("only").takes_value().value_name("A,B").help("with --test: these repositories only"))
        .option(Option("profile").takes_value().value_name("NAME").help("with --test: the profile (default: ci)"))
        .option(Option("out").takes_value().value_name("DIR").help("where the tree goes (default: target/split/<repository>; with --all, target/split)"))
        .option(Option("list").help("only say the members and how many files"))
                       .action([](const cmd::ParsedArgs& given) { return split_command(given, root()); })});
    out.push_back({.app = cmd::App("release")
        .description("The release channel (RC3.1): what a new project needs published, and its index entries (nothing is published)")
        .subcommand(cmd::App("try")
                        .description("The release tried here as a new user meets it (E1): a clean mcpp home whose index is mcpp-index with this tree's descriptors (archives seeded, nothing published), a project from a template, built, its first window")
                        .option(Option("template").takes_value().value_name("NAME").help("app-ts (default) or app-cpp"))
                        .option(Option("work").takes_value().value_name("DIR").help("default: target/release/try (emptied first)"))
                        .option(Option("tag").takes_value().value_name("TEMPLATE").help("the release's tag (release index --tag)"))
                        .option(Option("index").takes_value().value_name("DIR").help("the copy of mcpp-index it starts from (default: this home's)"))
                        .option(Option("consumers").help("also projects of their own that name this tree's packages by version alone (hanim's core, its umbrella, a game on meng, hanim in omui: tools/ci), built and run from the index (closure item 9)"))
                        .option(Option("tool").takes_value().value_name("DIR").help("with the omui tool (release tool's directory: its omui.lua and archive), installed through xlings in a home of its own ($TMPDIR/omui-release-xlings): `omui new` and `omui run` through its player, nothing built; the time from new to the first window (E2: ≤ 60 s)")))
        .subcommand(cmd::App("tool")
                        .description("The omui tool as a release ships it (E2): the command, the player built with the designer (a TypeScript application of this release runs through it, nothing built) and the development host, vendored, in one directory, its archive and its xlings descriptor (omui.lua: its C library and graphics stack are xlings', red 142)")
                        .option(Option("out").takes_value().value_name("DIR").help("default: target/release/tool (emptied first)")))
        .subcommand(cmd::App("runtime")
                        .description("The shared runtime as a release ships it (E3b): the player without the designer and omui-launch, vendored (xlings installs it onto its own C library), with runtime.json, as omui-runtime-<version>-<platform>/ and its archive; the xlings descriptor of every version packed (omui-runtime.lua)")
                        .option(Option("out").takes_value().value_name("DIR").help("default: target/release/runtime (each version's directory and archive replaced, the others kept)"))
                        .option(Option("version").takes_value().value_name("V").help("the version it ships as (default: the player's)"))
                        .option(Option("no-pack").help("only the descriptor (and --check) from what is packed"))
                        .option(Option("check").help("in an xlings home of its own: every version installed side by side; two applications from app-ts, one pinned to the oldest, started together each from its runtime and drawing; the way out a refusal gives, run; each package ≤ 100 KB (report: <out>/check.json)"))
                        .option(Option("home").takes_value().value_name("DIR").help("the check's xlings home (default: $TMPDIR/omui-release-xlings, outside any project; made with `xlings self init`, this machine's downloads linked in)"))
                        .option(Option("omui").takes_value().value_name("FILE").help("the check also runs `omui run` with this omui command in the newest application, the launcher on PATH: it starts on its runtime")))
        .subcommand(cmd::App("index")
                        .description("The templates' closure, its mcpp-index descriptors written to a directory, and what blocks `mcpp publish`")
                        .option(Option("out").takes_value().value_name("DIR").help("default: target/release/index"))
                        .option(Option("list").help("only say the closure and its blockers"))
                        .option(Option("tag").takes_value().value_name("TEMPLATE").help("the release's tag, mcpp publish's {version} {name} {namespace} (default: v{version})"))
                        .option(Option("index").takes_value().value_name("DIR").help("a copy of mcpp-index (default: ~/.mcpp/indices/mcpplibs)")))
                       .action([](const cmd::ParsedArgs& given) { return release_command(given, root()); })});
    out.push_back({.app = cmd::App("platforms")
        .description("Write docs/{en,zh}/platforms.md from docs/release.platforms.xdef.json (the verification table, D-201)")
        .option(Option("check").help("only say whether the pages are current (exit 1 when not)"))
                       .action([](const cmd::ParsedArgs& given) { return platforms(given, root()); })});
    out.push_back({.app = cmd::App("local")
            .description("CI's matrix on this one Linux machine (wine for the Windows row): each step's outcome recorded for the committed tree, which `ci request` asks for before a matrix (D-406)")
            .option(Option("steps").takes_value().value_name("A,B").help("only these: lint, tests, stack, budgets, reflect, release, llvm, features, templates, agent, windows"))
            .arg(Arg("member").help("these members (default: the workspace)"))
                       .action([](const cmd::ParsedArgs& given) { return local_command(given, root()); })});
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    auto all = mlibs::devtools::program::generic();
    std::ranges::move(omui::devtools::program::commands(), std::back_inserter(all));
    std::ranges::move(mstudio::devtools::program::commands(), std::back_inserter(all));
    std::ranges::move(showcase::devtools::program::commands(), std::back_inserter(all));
    std::ranges::move(site::devtools::program::commands(), std::back_inserter(all));
    std::ranges::move(commands(), std::back_inserter(all));
    return mlibs::devtools::program::main(argc, argv, "meng-system",
                                          "The system's tool: every repository's commands over the whole tree, the export of each, the release channel, the platforms' table",
                                          std::move(all));
}
