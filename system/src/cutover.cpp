module mui.system.cutover;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.devtools.run;
import mui.system.split;

namespace mui::system::cutover {

namespace fs = std::filesystem;
namespace process = mlibs::devtools::run;
namespace splitting = mui::system::split;
using json = nlohmann::ordered_json;

namespace {

fs::path path_of(std::string_view utf8) { return mcpplibs::os::fs::from_utf8(utf8); }

// `git ARGS…` in `where`: its output, or what it said when it failed.
std::expected<std::string, std::string> git(const fs::path& where, std::vector<std::string> args) {
    auto done = process::program(where, "git", std::move(args), {.cwd = where, .merged = true});
    if (!done) return std::unexpected(done.error());
    if (done->status != 0) return std::unexpected(done->out);
    std::string out = std::move(done->out);
    while (out.ends_with('\n') || out.ends_with('\r')) out.pop_back();
    return out;
}

// `owner/name` of a GitHub address.
std::string slug_of(std::string_view address) {
    constexpr std::string_view host = "https://github.com/";
    std::string_view rest = address.starts_with(host) ? address.substr(host.size()) : address;
    if (rest.ends_with(".git")) rest.remove_suffix(4);
    return std::string(rest);
}

// The clone's working tree made the export's: every tracked file but .git removed, the export copied in.
std::expected<void, std::string> replace_tree(const fs::path& clone, const fs::path& exported) {
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(clone, error))
        if (entry.path().filename() != ".git") fs::remove_all(entry.path(), error);
    if (error) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(clone), error.message()));
    fs::copy(exported, clone, fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
    if (error) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(exported), error.message()));
    return {};
}

}  // namespace

std::expected<Train, std::string> read(const fs::path& root) {
    Train train;
    const auto text = mcpplibs::os::fs::read(root / path_of(train_file));
    if (!text) return train;  // no train yet: every repository is still to be exported
    const auto document = json::parse(*text, nullptr, false);
    if (document.is_discarded() || !document.contains("repositories")) return std::unexpected(std::format("{} is not JSON with its repositories", train_file));
    for (const auto& car : document["repositories"])
        train.cars.push_back({.name = car.value("name", ""), .address = car.value("address", ""), .branch = car.value("branch", "design"),
                              .commit = car.value("commit", ""), .from = car.value("from", "")});
    return train;
}

std::string written(const Train& train) {
    json document;
    document["$format"] = "mui.train@1";
    document["about"] = "The system at one set of commits (design 2026-12-17 §4.4, D-296): each repository of the split, lowest first, at the "
                        "commit of its branch that the repositories above it take (`mui-system cutover` writes it).";
    document["repositories"] = json::array();
    for (const auto& car : train.cars)
        document["repositories"].push_back(
            {{"name", car.name}, {"address", car.address}, {"branch", car.branch}, {"commit", car.commit}, {"from", car.from}});
    return document.dump(2) + "\n";
}

int run(const fs::path& root, const Asked& asked) {
    const auto failed = [](std::string_view what) {
        std::cerr << process::program_name() << " cutover: " << what << '\n';
        return 1;
    };
    auto train = read(root);
    if (!train) return failed(train.error());
    const auto order = splitting::exported(root);
    if (!order) return failed(order.error());
    for (const auto& name : asked.only)
        if (!std::ranges::contains(*order, name)) return failed(std::format("{} is no repository an export writes", name));
    const auto from = git(root, {"rev-parse", "HEAD"});
    if (!from) return failed(from.error());
    // Clean but for the train itself (a run that stopped part way wrote it): the train records the commit it is from.
    if (const auto dirty = git(root, {"status", "--porcelain", "--untracked-files=no", "--", ".", std::format(":!{}", train_file)}); !dirty || !dirty->empty())
        return failed("the tree has uncommitted changes: the train records the commit it was exported from");
    const fs::path work = asked.work.empty() ? root / "target" / "cutover" : asked.work;

    for (const auto& name : *order) {
        if (!asked.only.empty() && !std::ranges::contains(asked.only, name)) continue;
        const auto address = splitting::address(root, name);
        if (!address) return failed(address.error());
        // Its lower repositories at the train's commits (all of them: a member takes only those it names).
        splitting::Reach reach;
        for (const auto& car : train->cars)
            if (car.name != name && !car.commit.empty()) reach.revisions[car.name] = car.commit;
        const auto planned = splitting::plan(root, name);
        if (!planned) return failed(std::format("{}: {}", name, planned.error()));
        const fs::path exported = work / path_of(name) / "export";
        if (auto done = splitting::write(root, *planned, exported, reach); !done) return failed(std::format("{}: {}", name, done.error()));

        // Its clone, on `design`: the branch where it is, else from the seed on main.
        const fs::path clone = work / path_of(name) / "clone";
        std::error_code error;
        if (!fs::exists(clone / ".git", error)) {
            fs::create_directories(clone.parent_path(), error);
            if (auto cloned = git(clone.parent_path(), {"clone", "--quiet", *address, "clone"}); !cloned)
                return failed(std::format("{}: clone {}: {}", name, *address, cloned.error()));
        }
        if (auto fetched = git(clone, {"fetch", "--quiet", "origin"}); !fetched) return failed(std::format("{}: fetch: {}", name, fetched.error()));
        const bool remote_design = git(clone, {"rev-parse", "--verify", "--quiet", "origin/design"}).has_value();
        if (auto checked = git(clone, {"checkout", "--quiet", "-B", "design", remote_design ? "origin/design" : "origin/main"}); !checked)
            return failed(std::format("{}: checkout: {}", name, checked.error()));
        if (auto replaced = replace_tree(clone, exported); !replaced) return failed(std::format("{}: {}", name, replaced.error()));
        if (auto added = git(clone, {"add", "-A"}); !added) return failed(std::format("{}: add: {}", name, added.error()));
        const bool changed = !git(clone, {"diff", "--cached", "--quiet"}).has_value();
        if (changed) {
            std::string lower;
            for (const auto& [repository, commit] : reach.revisions)
                if (commit.size() >= 12) lower += std::format("\n- {} {}", repository, commit.substr(0, 12));
            const std::string message = std::format(
                "{}: the repository exported from mui at {} (design 2026-12-17 SP9)\n\n"
                "Written by `mui-system cutover`: the files mui.repos.xdef.ts gives {}, each where it lands; a lower\n"
                "repository is a git dependency at the commit the train holds.{}{}",
                name, from->substr(0, 12), name, lower.empty() ? "" : "\n\nThe train's commits of the repositories below it:", lower);
            if (auto committed = git(clone, {"commit", "--quiet", "-m", message}); !committed)
                return failed(std::format("{}: commit: {}", name, committed.error()));
        }
        const auto commit = git(clone, {"rev-parse", "HEAD"});
        if (!commit) return failed(commit.error());
        std::println("  {:<9} {} {}", name, commit->substr(0, 12), changed ? "committed on design" : "unchanged");

        if (asked.push) {
            if (auto pushed = git(clone, {"push", "--quiet", "origin", "design"}); !pushed) return failed(std::format("{}: push: {}", name, pushed.error()));
            std::println("  {:<9} pushed to {} design", name, *address);
        }
        if (asked.pull_request) {
            const std::string slug = slug_of(*address);
            auto open = process::output(root, "gh", {"pr", "list", "-R", slug, "--head", "design", "--state", "open", "--json", "number", "--jq", ".[0].number"});
            if (open) std::erase(*open, '\n');
            if (open && !open->empty()) {
                std::println("  {:<9} pull request #{} is open", name, *open);
            } else {
                const std::string body = std::format(
                    "The {} repository of the meng engine, exported from mui (design 2026-12-17 §7, SP9). Its work continues on this "
                    "branch, a checkpoint a commit; it merges with a merge commit once the repository is at release quality, lower "
                    "repositories first (D-298, D-307). Its lower repositories are git dependencies at the commits mui's train holds.",
                    name);
                const auto made = process::program(root, "gh", {"pr", "create", "-R", slug, "--base", "main", "--head", "design", "--title",
                                                            std::format("{}: the repository from mui (design 2026-12-17)", name), "--body", body},
                                               {.merged = true});
                if (!made || made->status != 0) return failed(std::format("{}: pull request: {}", name, made ? made->out : made.error()));
                std::print("  {:<9} {}", name, made->out);
            }
        }
        // The train: this repository at its commit, before the one above it is exported.
        auto car = std::ranges::find(train->cars, name, &Car::name);
        if (car == train->cars.end()) {
            train->cars.push_back({.name = name});
            car = std::prev(train->cars.end());
        }
        car->address = *address;
        car->commit = *commit;
        car->from = *from;
        std::ranges::stable_sort(train->cars, {}, [&](const Car& one) { return std::ranges::find(*order, one.name) - order->begin(); });
        std::ofstream(root / path_of(train_file), std::ios::binary) << written(*train);
    }
    std::println("the train: {} (commit it with the work it records)", train_file);
    return 0;
}

}  // namespace mui::system::cutover
