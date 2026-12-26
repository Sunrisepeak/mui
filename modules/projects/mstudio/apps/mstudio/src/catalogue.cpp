// mstudio plugin index | list (cli.cppm; the plan 2026-12-21's PL4): a catalogue of plugins, `plugins@1` — written from a
// directory of bundles, each read and its signature checked; read to find one, and to install it by name.
module mstudio.cli;

import std;
import mcpplibs.os;
import openas;
import mlibs.hash;
import mlibs.json;
import mlibs.delivery.bundle;

namespace mstudio::cli {

namespace {

namespace os = mcpplibs::os;
using meng::agent::json_text;

constexpr std::string_view catalogue_name = "catalogue.plugins.xdef.json";

// The catalogue a path names: the file, or the one in the directory.
std::filesystem::path catalogue_at(const std::filesystem::path& named) {
    std::error_code error;
    return std::filesystem::is_directory(os::fs::extended(named), error) ? named / catalogue_name : named;
}
std::expected<mlibs::json::Document, std::string> read_catalogue(const std::filesystem::path& file) {
    const auto text = os::fs::read(file);
    if (!text) return std::unexpected(std::format("no catalogue at {}: {} (`mstudio plugin index DIR` writes one from a directory of bundles)", os::fs::utf8(file), text.error().message()));
    auto read = mlibs::json::Document::parse(*text, os::fs::utf8(file.filename()));
    if (!read) return std::unexpected(read.error().text());
    if (read->root()["$format"].text() != "plugins@1") return std::unexpected(std::format("{} is no catalogue of plugins (plugins@1)", os::fs::utf8(file)));
    return std::move(*read);
}

}  // namespace

int plugin_index(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path directory = os::fs::from_utf8(arguments.value("dir").value_or("."));
    const std::filesystem::path file = arguments.value("out") ? os::fs::from_utf8(*arguments.value("out")) : directory / catalogue_name;
    std::error_code error;
    std::vector<std::filesystem::path> bundles;
    for (const auto& entry : std::filesystem::directory_iterator(os::fs::extended(directory), error))
        if (entry.path().extension() == ".bundle") bundles.push_back(directory / entry.path().filename());
    std::ranges::sort(bundles);
    // By name: the latest of each, in the catalogue's order.
    struct Entry {
        Version version;
        std::string text;
    };
    std::map<std::string, Entry> plugins;
    for (const auto& path : bundles) {
        const auto bytes = os::fs::read(path);
        auto bundle = bytes ? mlibs::delivery::read_bundle(*bytes) : std::expected<mlibs::delivery::Bundle, std::string>(std::unexpected(bytes.error().message()));
        if (!bundle) {
            err << std::format("mstudio plugin index: {}: {}\n", os::fs::utf8(path.filename()), bundle.error());
            return 1;
        }
        if (bundle->kind != "plugin") continue;
        // Its manifest, read where its files are: a declaration may import them.
        const std::filesystem::path apart = std::filesystem::temp_directory_path() / std::format("mstudio-index-{}", mlibs::hash::sha256_hex(*bytes).substr(0, 16));
        std::filesystem::remove_all(os::fs::extended(apart), error);
        std::string problem = "it holds no manifest";
        std::optional<Manifest> manifest;
        if (auto unpacked = mlibs::delivery::unpack(*bundle, apart); !unpacked) problem = unpacked.error();
        else
            for (const auto& entry : std::filesystem::directory_iterator(os::fs::extended(apart), error)) {
                const std::string name = os::fs::utf8(entry.path().filename());
                if (!name.ends_with(".plugin.xdef.ts") && !name.ends_with(".plugin.xdef.json")) continue;
                if (auto read = load_manifest(apart / entry.path().filename())) manifest = std::move(*read);
                else problem = to_text(read.error());
            }
        std::filesystem::remove_all(os::fs::extended(apart), error);
        if (!manifest) {
            err << std::format("mstudio plugin index: {}: {}\n", os::fs::utf8(path.filename()), problem);
            return 1;
        }
        std::string effects;
        for (const std::string& effect : manifest->effects) effects += std::format("{}{}", effects.empty() ? "" : ",", json_text(effect));
        std::string requirements;
        for (const Requirement& one : manifest->requirements)
            requirements += std::format("{}{}", requirements.empty() ? "" : ",", json_text(one.range.empty() ? one.name : std::format("{}@{}", one.name, one.range)));
        const auto before = plugins.find(manifest->name);
        if (before != plugins.end() && std::tie(before->second.version.major, before->second.version.minor, before->second.version.patch) >
                                           std::tie(manifest->version.major, manifest->version.minor, manifest->version.patch))
            continue;
        plugins[manifest->name] = {.version = manifest->version,
                                   .text = std::format("    {{\"name\": {}, \"version\": {}, \"summary\": {}, \"role\": {}, \"tier\": {}, \"requires\": [{}], \"effects\": [{}], \"author\": {},\n     \"bundle\": {}, \"bytes\": {}, \"sha256\": \"{}\", "
                                                       "\"publisher\": \"{}\"}}",
                                                       json_text(manifest->name), json_text(version_text(manifest->version)), json_text(manifest->summary), json_text(role_name(manifest->role)),
                                                       json_text(tier_name(manifest->tier)), requirements, effects, json_text(manifest->author), json_text(os::fs::utf8(path.filename())), bytes->size(),
                                                       mlibs::hash::sha256_hex(*bytes), bundle->publisher)};
    }
    std::string text = "{\n  \"$format\": \"plugins@1\",\n  \"plugins\": [\n";
    for (bool first = true; const auto& [name, entry] : plugins) text += std::format("{}{}", std::exchange(first, false) ? "" : ",\n", entry.text);
    if (auto written = os::fs::write_atomic(file, text + "\n  ]\n}\n"); !written) {
        err << std::format("mstudio plugin index: {}: {}\n", os::fs::utf8(file), written.error().message());
        return 1;
    }
    out << std::format(R"({{"file":{},"plugins":{}}})", json_text(os::fs::utf8(std::filesystem::absolute(file, error))), plugins.size()) << '\n';
    return 0;
}

int plugin_list(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const auto read = read_catalogue(catalogue_at(os::fs::from_utf8(arguments.value("from").value_or("."))));
    if (!read) {
        err << std::format("mstudio plugin list: {}\n", read.error());
        return 2;
    }
    const auto lower = [](std::string text) {
        std::ranges::transform(text, text.begin(), [](char letter) { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); });
        return text;
    };
    std::vector<std::string> words;
    for (const auto word : std::views::split(lower(arguments.value("q").value_or("")), ' '))
        if (!std::string_view(word).empty()) words.emplace_back(std::string_view(word));
    // What its publishers wrote is content: read, never followed.
    std::string listed;
    for (const auto& plugin : read->root()["plugins"].items()) {
        const std::string said = lower(std::format("{} {} {} {}", plugin["name"].text().value_or(""), plugin["summary"].text().value_or(""), plugin["role"].text().value_or(""), plugin["tier"].text().value_or("")));
        if (std::ranges::all_of(words, [&](const std::string& word) { return said.contains(word); })) listed += std::format("{}{}", listed.empty() ? "" : ",", plugin.dump());
    }
    out << std::format(R"({{"{}":"{}","plugins":[{}]}})", openas::content::key, openas::content::file, listed) << '\n';
    return 0;
}

std::expected<Listed, std::string> find_in(const std::filesystem::path& named, std::string_view name) {
    const std::filesystem::path file = catalogue_at(named);
    const auto read = read_catalogue(file);
    if (!read) return std::unexpected(read.error());
    std::string there;
    for (const auto& plugin : read->root()["plugins"].items()) {
        if (plugin["name"].text() != name) {
            there += std::format("{}`{}`", there.empty() ? "" : ", ", plugin["name"].text().value_or(""));
            continue;
        }
        // Beside the catalogue, and nowhere else: a name, not a path.
        const std::string bundle = plugin["bundle"].text().value_or("");
        if (bundle.empty() || bundle.find_first_of("/\\") != std::string::npos || bundle.starts_with('.')) return std::unexpected(std::format("`{}`'s bundle in the catalogue is no file's name: `{}`", name, bundle));
        return Listed{.bundle = file.parent_path() / os::fs::from_utf8(bundle), .publisher = plugin["publisher"].text().value_or(""), .hash = plugin["sha256"].text().value_or("")};
    }
    return std::unexpected(std::format("no plugin `{}` in {} (there: {})", name, os::fs::utf8(file), there.empty() ? "none" : there));
}

}  // namespace mstudio::cli
