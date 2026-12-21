module meng.system.cutover;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.devtools.run;
import mlibs.devtools.repos;
import meng.system.split;

namespace meng::system::cutover {

namespace fs = std::filesystem;
namespace process = mlibs::devtools::run;
namespace splitting = meng::system::split;
using json = nlohmann::ordered_json;

namespace {

fs::path path_of(std::string_view utf8) { return mcpplibs::os::fs::from_utf8(utf8); }

// `git ARGS…` in `where`, as `as` acts: its output, or what it said when it failed.
std::expected<std::string, std::string> git(const fs::path& where, std::vector<std::string> args, const Acting& as = {}) {
    std::vector<std::string> all = as.git;
    std::ranges::move(args, std::back_inserter(all));
    auto done = process::program(where, "git", std::move(all), {.cwd = where, .merged = true, .variables = as.variables});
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

// Whether an export's manifests take a commit (a repository below it, by git).
bool taken_in(const fs::path& exported, std::string_view commit) {
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(exported, error); !error && it != fs::recursive_directory_iterator(); it.increment(error))
        if (it->path().filename() == "mcpp.toml")
            if (const auto text = mcpplibs::os::fs::read(it->path()); text && text->contains(commit)) return true;
    return false;
}

// `gh ARGS…`, tried again after a moment when it fails (GitHub's API ends a connection now and then: `EOF`).
std::expected<process::Ran, std::string> gh(const fs::path& root, std::vector<std::string> args, const Acting& as = {}) {
    std::expected<process::Ran, std::string> ran = std::unexpected(std::string("not run"));
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (attempt > 0) std::this_thread::sleep_for(std::chrono::seconds(5 * attempt));
        ran = process::program(root, "gh", args, {.merged = true, .variables = as.variables});
        if (ran && ran->status == 0) break;
    }
    return ran;
}

}  // namespace

Acting acting(std::string_view account, std::string_view token) {
    if (account.empty()) return {};
    return {.git = {"-c", "credential.helper=", "-c", "credential.helper=!gh auth git-credential"}, .variables = {{"GH_TOKEN", std::string(token)}}};
}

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
                        "commit of its branch that the repositories above it take (`meng-system cutover` writes it).";
    document["repositories"] = json::array();
    for (const auto& car : train.cars)
        document["repositories"].push_back(
            {{"name", car.name}, {"address", car.address}, {"branch", car.branch}, {"commit", car.commit}, {"from", car.from}});
    return document.dump(2) + "\n";
}

std::vector<std::string> left_above(std::span<const std::string> order, std::span<const std::string> only) {
    std::vector<std::string> out;
    const auto lowest = std::ranges::find_if(order, [&](const std::string& name) { return std::ranges::contains(only, name); });
    if (lowest == order.end()) return out;
    for (auto at = lowest; at != order.end(); ++at)
        if (!std::ranges::contains(only, *at)) out.push_back(*at);
    return out;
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
    if (const auto missing = left_above(*order, asked.only); !missing.empty()) {
        std::string names;
        for (const auto& name : missing) names += (names.empty() ? "" : ",") + name;
        return failed(std::format("a round from {} takes every repository above it, which takes it at the train's commit: add {} (or leave --only out)",
                                  *std::ranges::find_if(*order, [&](const std::string& name) { return std::ranges::contains(asked.only, name); }), names));
    }
    // A commit's subject is at most 100 characters in every repository (its AGENTS): `<repository>: <message>` for the
    // longest name, said before anything is committed.
    const std::string said = asked.message.empty() ? "the design checkpoint" : asked.message;
    for (const auto& name : *order) {
        const auto subject = std::format("{}: {}", name, said);
        const auto characters = std::ranges::count_if(subject, [](unsigned char byte) { return (byte & 0xC0) != 0x80; });  // UTF-8
        if (characters > 100)
            return failed(std::format("the subject `{}` is {} characters, over 100: say the round in fewer words", subject, characters));
    }
    const auto from = git(root, {"rev-parse", "HEAD"});
    if (!from) return failed(from.error());
    // Clean but for the train itself (a run that stopped part way wrote it): the train records the commit it is from.
    if (const auto dirty = git(root, {"status", "--porcelain", "--untracked-files=no", "--", ".", std::format(":!{}", train_file)}); !dirty || !dirty->empty())
        return failed("the tree has uncommitted changes: the train records the commit it was exported from");
    const fs::path work = asked.work.empty() ? root / "target" / "cutover" : asked.work;
    const auto read_table = mlibs::devtools::repos::read(root);
    const mlibs::devtools::repos::Table* table = read_table && *read_table ? &**read_table : nullptr;

    for (const auto& name : *order) {
        if (!asked.only.empty() && !std::ranges::contains(asked.only, name)) continue;
        const auto address = splitting::address(root, name);
        if (!address) return failed(address.error());
        // Who acts on it: the account its table entry names (a repository outside the organisation), else the environment.
        Acting as;
        if (const auto* entry = table ? table->find(name) : nullptr; entry && !entry->account.empty()) {
            const auto token = process::output(root, "gh", {"auth", "token", "--user", entry->account});
            if (!token) return failed(std::format("{}: no login for {} here: `gh auth login` as {} first ({})", name, entry->account, entry->account, token.error()));
            as = acting(entry->account, *token);
        }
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
            if (auto cloned = git(clone.parent_path(), {"clone", "--quiet", *address, "clone"}, as); !cloned)
                return failed(std::format("{}: clone {}: {}", name, *address, cloned.error()));
        }
        if (auto fetched = git(clone, {"fetch", "--quiet", "origin"}, as); !fetched) return failed(std::format("{}: fetch: {}", name, fetched.error()));
        const bool remote_design = git(clone, {"rev-parse", "--verify", "--quiet", "origin/design"}).has_value();
        if (auto checked = git(clone, {"checkout", "--quiet", "-B", "design", remote_design && !asked.restart ? "origin/design" : "origin/main"}); !checked)
            return failed(std::format("{}: checkout: {}", name, checked.error()));
        if (auto replaced = replace_tree(clone, exported); !replaced) return failed(std::format("{}: {}", name, replaced.error()));
        if (auto added = git(clone, {"add", "-A"}); !added) return failed(std::format("{}: add: {}", name, added.error()));
        const bool changed = !git(clone, {"diff", "--cached", "--quiet"}).has_value();
        if (changed) {
            // What the commit says is the repository's own: the round, and the commits of the repositories it takes.
            std::string lower;
            for (const auto& [repository, commit] : reach.revisions)
                if (commit.size() >= 12 && taken_in(exported, commit)) lower += std::format("\n- {} {}", repository, commit.substr(0, 12));
            const std::string message = std::format("{}: {}{}{}", name, said,
                                                    lower.empty() ? "" : "\n\nThe repositories below it, taken by git at these commits:", lower) +
                                        (asked.ci.empty() ? std::string() : std::format("\n\nCI: {}", asked.ci));
            if (auto committed = git(clone, {"commit", "--quiet", "-m", message}); !committed)
                return failed(std::format("{}: commit: {}", name, committed.error()));
        }
        const auto commit = git(clone, {"rev-parse", "HEAD"});
        if (!commit) return failed(commit.error());
        std::println("  {:<9} {} {}", name, commit->substr(0, 12), changed ? "committed on design" : "unchanged");

        if (asked.push) {
            std::vector<std::string> push{"push", "--quiet", "origin", "design"};
            if (asked.restart) push.insert(push.begin() + 2, "--force-with-lease=design");
            if (auto pushed = git(clone, push, as); !pushed) return failed(std::format("{}: push: {}", name, pushed.error()));
            std::println("  {:<9} pushed to {} design", name, *address);
        }
        if (asked.pull_request) {
            const std::string slug = slug_of(*address);
            const auto listed = gh(root, {"pr", "list", "-R", slug, "--head", "design", "--state", "open", "--json", "number", "--jq", ".[0].number"}, as);
            if (!listed || listed->status != 0) return failed(std::format("{}: pull requests: {}", name, listed ? listed->out : listed.error()));
            std::optional<std::string> open = listed->out;
            std::erase(*open, '\n');
            const std::string title = std::format("{}: the design branch", name);
            const std::string body = std::format(
                "The {} repository of the meng engine. Its work continues on this branch, a checkpoint a commit; it merges with a "
                "merge commit once the repository is at release quality, lower repositories first. The repositories below it are "
                "git dependencies at the commits its manifests name; `{}-devtools lower` checks them out beside it.",
                name, name);
            if (open && !open->empty()) {
                const auto edited = gh(root, {"pr", "edit", *open, "-R", slug, "--title", title, "--body", body}, as);
                if (!edited || edited->status != 0) return failed(std::format("{}: pull request #{}: {}", name, *open, edited ? edited->out : edited.error()));
                std::println("  {:<9} pull request #{}: title and text current", name, *open);
            } else {
                const auto made = gh(root, {"pr", "create", "-R", slug, "--base", "main", "--head", "design", "--title", title, "--body", body}, as);
                if (!made || made->status != 0) return failed(std::format("{}: pull request: {}", name, made ? made->out : made.error()));
                std::print("  {:<9} {}", name, made->out);
            }
        }
        // Merged into main with a merge commit (release quality reached: the person asked), lowest first.
        if (asked.merge) {
            const std::string slug = slug_of(*address);
            const auto listed = gh(root, {"pr", "list", "-R", slug, "--head", "design", "--state", "open", "--json", "number", "--jq", ".[0].number"}, as);
            std::string open = listed && listed->status == 0 ? listed->out : std::string();
            std::erase(open, '\n');
            if (open.empty()) return failed(std::format("{}: no open pull request from design to merge (`--pr` opens it)", name));
            const auto merged = gh(root, {"pr", "merge", open, "-R", slug, "--merge"}, as);
            if (!merged || merged->status != 0) return failed(std::format("{}: merge #{}: {}", name, open, merged ? merged->out : merged.error()));
            std::println("  {:<9} pull request #{} merged into main", name, open);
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

}  // namespace meng::system::cutover
