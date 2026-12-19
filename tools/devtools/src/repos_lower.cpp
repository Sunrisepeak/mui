// The repositories below a repository, checked out beside it (design 2026-12-17 §4.4): what its manifests take by git
// (`{ git = ADDRESS, rev = COMMIT }`), and what theirs take in turn, each cloned at its commit into the directory the
// address names — where the lint and the declared data's registry read a lower repository's packages
// (mlibs::xdef::beside), as a local build reads them in mcpp's own clone.
module mlibs.devtools.repos;

import std;
import mcpplibs.os;
import tomlplusplus;
import mlibs.xdef.tool;
import mlibs.devtools.members;
import mlibs.devtools.run;

namespace mlibs::devtools::repos {

namespace {

namespace fs = std::filesystem;

struct Wanted {
    std::string address, revision, by;  // `by`: the manifest that names it first
};

// Every `{ git, rev }` a manifest names, in any dependency table (a platform's, a feature's, the root's inherited).
void git_dependencies(const toml::table& table, std::string_view by, std::vector<Wanted>& out) {
    for (const auto& [key, node] : table) {
        const auto* spec = node.as_table();
        if (!spec) continue;
        if (const auto address = (*spec)["git"].value<std::string>()) {
            out.push_back({*address, (*spec)["rev"].value<std::string>().value_or(""), std::string(by)});
            continue;
        }
        git_dependencies(*spec, by, out);
    }
}

std::vector<Wanted> wanted_by(const fs::path& checkout, std::string_view label) {
    std::vector<Wanted> out;
    std::vector<std::string> manifests{"mcpp.toml"};
    for (auto& member : members::expanded(checkout)) manifests.push_back(member + "/mcpp.toml");
    for (const auto& manifest : manifests) {
        const auto text = mcpplibs::os::fs::read(checkout / mcpplibs::os::fs::from_utf8(manifest));
        if (!text) continue;
        toml::table parsed;
        try {
            parsed = toml::parse(*text);
        } catch (const toml::parse_error&) {
            continue;  // a manifest that is not TOML is the lint's (toml)
        }
        const std::string by = std::format("{}{}", label, manifest);
        for (const auto* kind : {"dependencies", "dev-dependencies", "build-dependencies", "feature-deps"})
            if (const auto* table = parsed[kind].as_table()) git_dependencies(*table, by, out);
        if (const auto* targets = parsed["target"].as_table())
            for (const auto& [_, target] : *targets)
                if (const auto* one = target.as_table()) git_dependencies(*one, by, out);
        if (const auto* inherited = parsed["workspace"]["dependencies"].as_table()) git_dependencies(*inherited, by, out);
    }
    return out;
}


}  // namespace

std::expected<std::vector<Lower>, std::string> lower(const fs::path& root) {
    fs::path here = fs::absolute(root).lexically_normal();
    if (!here.has_filename()) here = here.parent_path();
    const fs::path beside = here.parent_path();
    const auto git = [](const fs::path& where, std::vector<std::string> args) {
        return run::output(where, "git", std::move(args), {.cwd = where, .merged = true});
    };
    std::vector<Lower> out;
    std::vector<Wanted> open = wanted_by(here, "");
    for (std::size_t at = 0; at < open.size(); ++at) {
        const Wanted wanted = open[at];
        const std::string name = mlibs::xdef::beside_directory(wanted.address);
        if (name.empty() || wanted.revision.empty())
            return std::unexpected(std::format("{}: {} is taken by git without a commit (`rev`)", wanted.by, wanted.address));
        if (const auto seen = std::ranges::find(out, wanted.address, &Lower::address); seen != out.end()) {
            if (seen->revision != wanted.revision && !std::ranges::contains(seen->also, wanted.by))
                seen->also.push_back(std::format("{} at {}", wanted.by, wanted.revision.substr(0, 12)));
            continue;
        }
        Lower one{.address = wanted.address, .revision = wanted.revision, .directory = name};
        const fs::path checkout = beside / mcpplibs::os::fs::from_utf8(name);
        std::error_code error;
        if (fs::exists(checkout, error) && !fs::exists(checkout / ".git", error)) {
            one.state = "there, not a clone: left as it is";
        } else {
            if (!fs::exists(checkout, error)) {
                if (auto cloned = git(beside, {"clone", "--quiet", "--filter=blob:none", "--no-checkout", wanted.address, name}); !cloned)
                    return std::unexpected(std::format("clone {}: {}", wanted.address, cloned.error()));
                one.state = "cloned";
            } else if (!git(checkout, {"cat-file", "-e", wanted.revision + "^{commit}"})) {
                if (auto fetched = git(checkout, {"fetch", "--quiet", "origin"}); !fetched)
                    return std::unexpected(std::format("fetch {}: {}", wanted.address, fetched.error()));
                one.state = "fetched";
            } else {
                one.state = "had it";
            }
            if (auto checked = git(checkout, {"checkout", "--quiet", "--detach", wanted.revision}); !checked)
                return std::unexpected(std::format("{} at {}: {}", wanted.address, wanted.revision, checked.error()));
        }
        for (auto& next : wanted_by(checkout, std::format("../{}/", name))) open.push_back(std::move(next));
        out.push_back(std::move(one));
    }
    return out;
}

}  // namespace mlibs::devtools::repos
