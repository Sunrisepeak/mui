// mstudio pack | install (cli.cppm; the plan 2026-12-21's WB4): what Meng Studio distributes — a plugin's directory,
// a project's assets — as a bundle (mlibs.delivery.bundle: one file, its manifest signed by its publisher's key), and
// a bundle installed into a project: checked against its signature and hashes; a plugin unpacked into a directory of
// its own, held to Meng Studio's suite there, and only then placed among the project's plugins and enabled (the
// project's record, `.mstudio/installed.json`, which `mstudio open` reads); assets put into the project's store by
// their hashes, their descriptions beside the project's.
module mstudio.cli;

import :key;
import std;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.crypto;
import mlibs.delivery;
import mlibs.delivery.bundle;
import openas;
import meng.agent.documents;
import mstudio;
import mstudio.assets;
import mstudio.plugin.cts;
import mstudio.editors;

namespace mstudio::cli {

namespace {

namespace os = mcpplibs::os;
using meng::agent::json_text;

// The publisher's key: a file holding its seed as hex, or the keyring's (`mstudio`, `publisher`), made there on first use.
std::expected<mlibs::crypto::SigningKey, std::string> publisher_key(const std::optional<std::string>& file) {
    auto found = key_of(file, "publisher");
    if (!found) return std::unexpected(std::move(found.error()));
    // A publisher's key is kept, or it is none: what it signs is told apart by it.
    if (found->not_kept) return std::unexpected(std::format("no publisher's key: the keyring cannot keep one ({}); name a file with its seed (`--key FILE`)", *found->not_kept));
    return std::move(found->key);
}

bool has_plugin(const std::filesystem::path& directory) {
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(os::fs::extended(directory), error)) {
        const std::string name = os::fs::utf8(file.path().filename());
        if (name.ends_with(".plugin.xdef.ts") || name.ends_with(".plugin.xdef.json")) return true;
    }
    return false;
}

// The project's record of what was installed: by name, its kind, version, publisher and whether it is enabled.
std::filesystem::path record_of(const std::filesystem::path& project) { return project / ".mstudio" / "installed.json"; }

}  // namespace

int pack(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path directory = std::filesystem::absolute(os::fs::from_utf8(arguments.value("dir").value_or(".")));
    mlibs::delivery::Bundle bundle;
    if (has_plugin(directory)) {
        // A plugin: its directory whole, named and versioned by its manifest.
        std::filesystem::path manifest_file;
        for (const auto& file : std::filesystem::directory_iterator(os::fs::extended(directory)))
            if (const std::string name = os::fs::utf8(file.path().filename()); name.ends_with(".plugin.xdef.ts") || name.ends_with(".plugin.xdef.json")) manifest_file = directory / file.path().filename();
        auto manifest = load_manifest(manifest_file);
        if (!manifest) {
            err << std::format("mstudio pack: {}\n", manifest.error().front().text());
            return 1;
        }
        auto files = mlibs::delivery::files_of(directory);
        if (!files) {
            err << std::format("mstudio pack: {}\n", files.error());
            return 1;
        }
        bundle = {.kind = "plugin", .name = manifest->name,
                  .version = std::format("{}.{}.{}", manifest->version.major, manifest->version.minor, manifest->version.patch), .files = std::move(*files), .publisher = {}};
    } else if (std::filesystem::is_directory(os::fs::extended(directory / "assets"))) {
        // A project's assets: each description, and the block it names from the store.
        const mlibs::delivery::Blocks store(directory / ".studio" / "blocks");
        std::vector<mlibs::delivery::BundledFile> files;
        for (const auto& entry : std::filesystem::directory_iterator(os::fs::extended(directory / "assets"))) {
            const std::string name = os::fs::utf8(entry.path().filename());
            if (!name.ends_with(".asset.xdef.json")) continue;
            const auto text = os::fs::read(entry.path());
            if (!text) {
                err << std::format("mstudio pack: {}: {}\n", name, text.error().message());
                return 1;
            }
            const auto description = assets::read_description(*text);
            if (!description) {
                err << std::format("mstudio pack: {}: {}\n", name, description.error());
                return 1;
            }
            auto block = store.get(description->hash, true);
            if (!block) {
                err << std::format("mstudio pack: {}: its block: {}\n", name, block.error());
                return 1;
            }
            files.push_back({.path = "assets/" + name, .bytes = *text, .hash = {}});
            files.push_back({.path = "blocks/" + description->hash.substr(7), .bytes = std::move(*block), .hash = {}});
        }
        std::ranges::sort(files, {}, &mlibs::delivery::BundledFile::path);
        files.erase(std::ranges::unique(files, {}, &mlibs::delivery::BundledFile::path).begin(), files.end());
        bundle = {.kind = "assets", .name = os::fs::utf8(directory.filename()), .version = "0", .files = std::move(files), .publisher = {}};
    } else {
        err << std::format("mstudio pack: `{}` is neither a plugin (its <name>.plugin.xdef.ts) nor a project with assets (assets/)\n", os::fs::utf8(directory));
        return 2;
    }
    auto key = publisher_key(arguments.value("key"));
    if (!key) {
        err << std::format("mstudio pack: {}\n", key.error());
        return 1;
    }
    const std::filesystem::path file = os::fs::from_utf8(arguments.value("out").value_or(std::format("{}-{}.bundle", bundle.name, bundle.version)));
    if (auto written = os::fs::write(file, mlibs::delivery::write_bundle(bundle, *key)); !written) {
        err << std::format("mstudio pack: {}: {}\n", os::fs::utf8(file), written.error().message());
        return 1;
    }
    out << std::format(R"({{"file":{},"kind":{},"name":{},"version":{},"files":{},"publisher":"{}"}})", json_text(os::fs::utf8(std::filesystem::absolute(file))),
                       json_text(bundle.kind), json_text(bundle.name), json_text(bundle.version), bundle.files.size(), key->public_key().hex())
        << '\n';
    return 0;
}

int install(const meng::agent::Arguments& arguments, const openas::Actor& actor, std::ostream& out, std::ostream& err) {
    std::string named = arguments.value("file").value_or("");
    auto publisher = arguments.value("publisher");
    std::string hash;
    if (const auto from = arguments.value("from")) {
        const auto listed = find_in(os::fs::from_utf8(*from), named);
        if (!listed) {
            err << std::format("mstudio install: {}\n", listed.error());
            return 2;
        }
        named = os::fs::utf8(listed->bundle);
        hash = listed->hash;
        if (!publisher) publisher = listed->publisher;
    }
    const auto bytes = os::fs::read(os::fs::from_utf8(named));
    if (!bytes) {
        err << std::format("mstudio install: `{}`: {}\n", named, bytes.error().message());
        return 2;
    }
    if (!hash.empty() && mlibs::hash::sha256_hex(*bytes) != hash) {
        err << std::format("mstudio install: {} is not the bundle its catalogue lists: another's bytes\n", named);
        return 1;
    }
    auto bundle = mlibs::delivery::read_bundle(*bytes, publisher ? std::optional<std::string_view>(*publisher) : std::nullopt);
    if (!bundle) {
        err << std::format("mstudio install: {}: {}\n", named, bundle.error());
        return 1;
    }
    const std::filesystem::path project = std::filesystem::absolute(os::fs::from_utf8(arguments.value("dir").value_or(".")));
    const bool replace = arguments.flag("replace");
    if (bundle->kind == "assets") {
        // Blocks by their hashes into the store; a description beside the project's, refused where another of its id is there.
        mlibs::delivery::Blocks store(project / ".studio" / "blocks");
        std::size_t blocks = 0, descriptions = 0;
        for (const auto& file : bundle->files)
            if (file.path.starts_with("blocks/")) {
                const auto put = store.put(file.bytes);
                if (!put || *put != "sha256:" + file.path.substr(7)) {
                    err << std::format("mstudio install: {}: not the block it is named for\n", file.path);
                    return 1;
                }
                ++blocks;
            }
        for (const auto& file : bundle->files) {
            if (!file.path.starts_with("assets/")) continue;
            if (const auto description = assets::read_description(file.bytes); !description || !store.has(description->hash)) {
                err << std::format("mstudio install: {}: {}\n", file.path, description ? std::string("its block is not in the bundle") : description.error());
                return 1;
            }
            const std::filesystem::path to = project / os::fs::from_utf8(file.path);
            if (const auto there = os::fs::read(to); there && *there != file.bytes && !replace) {
                err << std::format("mstudio install: {} is there and differs: `--replace` to put this one in its place\n", file.path);
                return 1;
            }
            std::error_code ignored;
            std::filesystem::create_directories(os::fs::extended(to.parent_path()), ignored);
            (void)os::fs::write(to, file.bytes);
            ++descriptions;
        }
        out << std::format(R"({{"kind":"assets","name":{},"publisher":"{}","assets":{},"blocks":{}}})", json_text(bundle->name), bundle->publisher, descriptions, blocks) << '\n';
        return 0;
    }
    if (bundle->kind != "plugin") {
        err << std::format("mstudio install: a bundle of `{}` is not one this installs (plugin, assets)\n", bundle->kind);
        return 1;
    }
    // A plugin: unpacked apart, held to the suite there, and only then placed and enabled. Its bundle's name and version
    // are claims until its manifest is read: they are a manifest's name and version, or nothing is made of them (D-455).
    if (!dotted_name(bundle->name) || !parse_version(bundle->version)) {
        err << std::format("mstudio install: a plugin's name is words of lowercase letters and digits, its version major.minor.patch: `{}` `{}` are not\n", bundle->name, bundle->version);
        return 1;
    }
    const std::filesystem::path plugins = project / ".mstudio" / "plugins";
    const std::filesystem::path place = plugins / os::fs::from_utf8(bundle->name);
    if (std::filesystem::exists(os::fs::extended(place)) && !replace) {
        err << std::format("mstudio install: `{}` is installed: `--replace` to put this one ({}) in its place\n", bundle->name, bundle->version);
        return 1;
    }
    // Beside those installed, which it may require; hidden, it is none of them yet.
    const std::filesystem::path staged = place.parent_path() / std::format(".{}-{}", bundle->name, bundle->version);
    std::error_code ignored;
    std::filesystem::remove_all(os::fs::extended(staged), ignored);
    if (auto unpacked = mlibs::delivery::unpack(*bundle, staged); !unpacked) {
        err << std::format("mstudio install: {}\n", unpacked.error());
        return 1;
    }
    // The manifest it carries says what it is: the bundle's name and version are the same, or it is another's.
    bool named_so = false;
    for (const auto& file : std::filesystem::directory_iterator(os::fs::extended(staged), ignored))
        if (const std::string name = os::fs::utf8(file.path().filename()); name.ends_with(".plugin.xdef.ts") || name.ends_with(".plugin.xdef.json"))
            if (const auto manifest = load_manifest(staged / file.path().filename()); manifest && manifest->name == bundle->name && version_text(manifest->version) == bundle->version) named_so = true;
    if (!named_so) {
        err << std::format("mstudio install: the manifest in `{}` {} does not say that name and version: not installed\n", bundle->name, bundle->version);
        std::filesystem::remove_all(os::fs::extended(staged), ignored);
        return 1;
    }
    // A service's program is a file to run: a bundle keeps bytes, not whether they run.
    bool service = false;
    for (const auto& file : std::filesystem::directory_iterator(os::fs::extended(staged), ignored))
        if (const std::string name = os::fs::utf8(file.path().filename()); name.ends_with(".plugin.xdef.ts") || name.ends_with(".plugin.xdef.json"))
            if (const auto manifest = load_manifest(staged / file.path().filename()); manifest && manifest->tier == Tier::service) {
                service = true;
                if (!meng::agent::documents::below(manifest->entry)) {
                    err << std::format("mstudio install: `{}` names a program outside of its own directory (`{}`): not installed\n", bundle->name, manifest->entry);
                    std::filesystem::remove_all(os::fs::extended(staged), ignored);
                    return 1;
                }
                const std::filesystem::path program = os::fs::from_utf8(manifest->entry);
                for (const auto& each : std::filesystem::recursive_directory_iterator(os::fs::extended(staged / program.parent_path()), ignored))
                    if (each.path().filename() == program.filename())
                        std::filesystem::permissions(each.path(), std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec, std::filesystem::perm_options::add, ignored);
            }
    // The suite runs what it checks. A program is run by a person's asking alone — installing it is that —, never by an
    // agent's: then it is placed unchecked, and waits for the person, who enables it.
    const bool checks = !service || actor.kind == openas::Kind::person;
    mstudio::editors::register_components();
    const mlibs::cts::Tally tally = checks ? plugin::cts::check(staged, project_plugins()) : mlibs::cts::Tally{};
    if (checks && !tally.ok()) {
        out << plugin::cts::report(tally, staged);
        err << std::format("mstudio install: `{}` does not pass the suite: not installed\n", bundle->name);
        std::filesystem::remove_all(os::fs::extended(staged), ignored);
        return 1;
    }
    // What is removed for it is a directory of the plugins' own, checked here, where it is removed.
    if (std::filesystem::weakly_canonical(place, ignored).parent_path() != std::filesystem::weakly_canonical(plugins, ignored)) {
        err << std::format("mstudio install: {} is no directory among the project's plugins: left as it is\n", os::fs::utf8(place));
        std::filesystem::remove_all(os::fs::extended(staged), ignored);
        return 1;
    }
    std::filesystem::remove_all(os::fs::extended(place), ignored);
    std::filesystem::create_directories(os::fs::extended(place.parent_path()), ignored);
    std::error_code moved;
    std::filesystem::rename(os::fs::extended(staged), os::fs::extended(place), moved);
    if (moved) {
        err << std::format("mstudio install: cannot place it in {}: {}\n", os::fs::utf8(place), moved.message());
        return 1;
    }
    // The project's record: this one enabled, the others as they were.
    std::string kept = "{\"$format\":\"installed@1\",\"plugins\":[";
    bool comma = false;
    if (const auto before = os::fs::read(record_of(project)))
        if (auto read = mlibs::json::Document::parse(*before, "installed"))
            for (const auto& one : read->root()["plugins"].items())
                if (one["name"].text() != bundle->name) {
                    kept += std::format("{}{}", comma ? "," : "", one.dump());
                    comma = true;
                }
    kept += std::format(R"({}{{"name":{},"version":{},"publisher":"{}","enabled":true}}]}})", comma ? "," : "", json_text(bundle->name), json_text(bundle->version),
                        bundle->publisher);
    (void)os::fs::write(record_of(project), kept + "\n");
    // Installed by a person, it is theirs to run (D-455). The project's record alone is no agreement: what another
    // installed waits for the person, who enables it in the workbench.
    bool agreed = false;
    if (actor.kind == openas::Kind::person) {
        HostOptions options;
        options.agreements = user_agreements();
        PluginHost host(std::move(options));
        if (host.discover_plugin(place))
            if (const auto kept_agreement = host.agree(bundle->name); !kept_agreement) err << std::format("mstudio install: {}\n", kept_agreement.error());
            else agreed = true;
    }
    out << std::format(R"({{"kind":"plugin","name":{},"version":{},"publisher":"{}","checked":{},"passed":{},"at":{},"enabled":true,"agreed":{}}})", json_text(bundle->name),
                       json_text(bundle->version), bundle->publisher, checks, tally.count(mlibs::cts::Status::passed), json_text(os::fs::utf8(place)), agreed)
        << '\n';
    return 0;
}

// The plugins a project installed and enabled (`.mstudio/installed.json`): where `mstudio open` finds them.
std::vector<std::string> installed_plugins(const std::filesystem::path& project) {
    std::vector<std::string> out;
    if (const auto text = os::fs::read(record_of(project)))
        if (auto read = mlibs::json::Document::parse(*text, "installed"))
            for (const auto& one : read->root()["plugins"].items())
                if (one["enabled"].boolean().value_or(false)) out.emplace_back(one["name"].text().value_or(""));
    return out;
}

}  // namespace mstudio::cli
