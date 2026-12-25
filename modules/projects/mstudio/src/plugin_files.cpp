// mstudio:plugin_files (plugin_files.cppm): the files of a project's own plugins as one of its domains' sources.
module mstudio;

import std;
import openas;
import meng.agent;
import mlibs.hash;
import mlibs.log;
import mcpplibs.os;

namespace mstudio {

using meng::agent::json_text;

namespace plugin_files {

std::string kind_of(std::string_view path) {
    if (path.ends_with(".plugin.xdef.ts") || path.ends_with(".plugin.xdef.json")) return "manifest";
    if (path.ends_with(".ops.xdef.ts") || path.ends_with(".ops.xdef.json")) return "catalog";
    if (path.ends_with(".cases.xdef.ts") || path.ends_with(".cases.xdef.json")) return "cases";
    if (path.ends_with(".view.xdef.ts") || path.ends_with(".view.xdef.json")) return "view";
    if (path.ends_with(".ts") || path.ends_with(".js")) return "code";
    return "file";
}

std::vector<meng::agent::NodeKind> kinds(std::string_view written_by, std::string_view remove) {
    std::vector<meng::agent::NodeKind> out;
    for (const std::string_view kind : {"manifest", "catalog", "code", "view", "cases", "file"})
        out.push_back({.kind = std::string(kind), .summary = std::format("a {} of the plugin, its text written by {}", kind, written_by), .insert = {}, .remove = std::string(remove), .move = {}});
    out.push_back({.kind = "folder", .summary = "a folder of the plugin's files", .insert = {}, .remove = {}, .move = {}});
    return out;
}

bool inside(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.contains('\\') || path.contains(':')) return false;
    for (const auto part : std::views::split(path, '/')) {
        const std::string_view word(part.begin(), part.end());
        if (word.empty() || word == "." || word == ".." || word.front() == '.') return false;
    }
    return true;
}

Texts read(const std::filesystem::path& root) {
    Texts out;
    std::error_code error;
    const std::filesystem::path on_disk = mcpplibs::os::fs::extended(root);
    for (auto file = std::filesystem::recursive_directory_iterator(on_disk, error); file != std::filesystem::recursive_directory_iterator(); file.increment(error)) {
        // (What is built or fetched is no source.)
        const std::string name = mcpplibs::os::fs::utf8(file->path().filename());
        if (name.starts_with('.') || name == "target" || name == "node_modules") {
            if (file->is_directory(error)) file.disable_recursion_pending();
            continue;
        }
        if (!file->is_regular_file(error)) continue;
        out.emplace(mcpplibs::os::fs::generic_utf8(file->path().lexically_relative(on_disk)), mcpplibs::os::fs::read(file->path()).value_or(""));
    }
    return out;
}

std::vector<std::string> write(const std::filesystem::path& root, const Texts& wanted, const Texts& now) {
    std::vector<std::string> changed;
    std::error_code error;
    for (const auto& [path, text] : wanted) {
        const auto found = now.find(path);
        if (found != now.end() && found->second == text) continue;
        const auto file = root / mcpplibs::os::fs::from_utf8(path);
        std::filesystem::create_directories(mcpplibs::os::fs::extended(file.parent_path()), error);  // the long spelling: a deep project on Windows
        (void)mcpplibs::os::fs::write_atomic(file, text);
        changed.push_back(path);
    }
    for (const auto& [path, text] : now)
        if (!wanted.contains(path)) {
            std::filesystem::remove(mcpplibs::os::fs::extended(root / mcpplibs::os::fs::from_utf8(path)), error);
            changed.push_back(path);
        }
    return changed;
}

namespace {

bool holds(const Texts& texts, std::string_view folder) {
    const std::string prefix = std::format("{}/", folder);
    const auto first = texts.lower_bound(prefix);
    return first != texts.end() && first->first.starts_with(prefix);
}

}  // namespace

std::optional<std::vector<meng::agent::DesignNode>> children(const Texts& texts, std::string_view address) {
    if (!address.empty() && !texts.contains(std::string(address)) && !holds(texts, address)) return std::nullopt;
    std::vector<meng::agent::DesignNode> out;
    const std::string prefix = address.empty() ? std::string() : std::format("{}/", address);
    std::map<std::string, std::set<std::string>> folders;  // each with what is directly in it, by name
    for (const auto& [path, text] : texts) {
        if (!path.starts_with(prefix)) continue;
        const std::string rest = path.substr(prefix.size());
        if (const auto slash = rest.find('/'); slash != std::string::npos) {
            const std::string below = rest.substr(slash + 1);
            folders[prefix + rest.substr(0, slash)].insert(below.substr(0, below.find('/')));
            continue;
        }
        out.push_back({.address = path, .kind = kind_of(path), .label = rest, .children = 0});
    }
    for (const auto& [folder, inside] : folders) out.push_back({.address = folder, .kind = "folder", .label = folder.substr(prefix.size()), .children = inside.size()});
    return out;
}

std::optional<std::vector<meng::agent::DesignProperty>> properties(const Texts& texts, std::string_view address, std::string write) {
    const auto found = texts.find(std::string(address));
    if (found == texts.end()) return holds(texts, address) ? std::optional(std::vector<meng::agent::DesignProperty>{}) : std::nullopt;
    // What is no text is told by its size: a picture is not edited as words.
    if (!meng::agent::is_text(found->second)) return std::vector<meng::agent::DesignProperty>{{.name = "bytes", .type = meng::agent::ValueType::integer, .value = std::to_string(found->second.size())}};
    return std::vector<meng::agent::DesignProperty>{
        {.name = "text",
         .type = meng::agent::ValueType::text,
         .value = json_text(found->second),
         .values = {},
         .unit = {},
         .minimum = {},
         .maximum = {},
         .animatable = false,
         .optional = false,
         .write = std::move(write)}};
}

}  // namespace plugin_files

struct PluginFiles::Impl final : meng::agent::Sources {
    PluginHost* host = nullptr;
    std::filesystem::path project;
    std::vector<std::string> held;
    std::optional<openas::Actor> by;
    bool elsewhere = false;

    // The plugins inside the project and not among those installed in it, each by its directory's path in the project.
    [[nodiscard]] std::map<std::string, const PluginEntry*> own() const {
        std::map<std::string, const PluginEntry*> out;
        for (const PluginEntry* each : host->plugins()) {
            if (each->builtin || each->directory.empty()) continue;
            const std::string within = mcpplibs::os::fs::generic_utf8(each->directory.lexically_normal().lexically_relative(project));
            if (plugin_files::inside(within)) out.emplace(within, each);
        }
        return out;
    }
    [[nodiscard]] bool ours(std::string_view path, std::string_view text) const {
        return std::ranges::none_of(held, [&](const std::string& ending) { return path.ends_with(ending); }) && meng::agent::is_text(text);
    }
    // The texts of the plugin at `within` that are here, by their paths inside it.
    [[nodiscard]] plugin_files::Texts of(const PluginEntry& plugin) const {
        plugin_files::Texts out = plugin_files::read(plugin.directory);
        std::erase_if(out, [&](const auto& one) { return !ours(one.first, one.second); });
        return out;
    }

    std::map<std::string, std::string> texts() override {
        std::map<std::string, std::string> out;
        for (const auto& [within, plugin] : own())
            for (auto& [path, text] : of(*plugin)) out.emplace(std::format("{}/{}", within, path), std::move(text));
        return out;
    }
    std::string state() override {
        mlibs::hash::Fnv1a hash;
        for (const auto& [path, text] : texts()) hash.str(path).str(text);
        return std::format("{:016x}", hash.value());
    }

    // The directory of a plugin these texts bring: where its manifest is. None: they bring none that `path` is of.
    [[nodiscard]] static std::string brought(const plugin_files::Texts& texts, std::string_view path) {
        for (auto slash = path.find('/'); slash != std::string_view::npos; slash = path.find('/', slash + 1)) {
            const std::string prefix(path.substr(0, slash + 1));
            for (auto each = texts.lower_bound(prefix); each != texts.end() && each->first.starts_with(prefix); ++each)
                if (!std::string_view(each->first).substr(prefix.size()).contains('/') && plugin_files::kind_of(each->first) == "manifest") return prefix.substr(0, slash);
        }
        return {};
    }

    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override {
        const auto plugins = own();
        std::map<std::string, plugin_files::Texts> wanted;  // by the plugin's directory
        for (const auto& [path, text] : texts) {
            const auto plugin = std::ranges::find_if(plugins, [&](const auto& one) { return path.starts_with(one.first) && path.size() > one.first.size() && path[one.first.size()] == '/'; });
            const std::string within = plugin != plugins.end() ? plugin->first : plugin_files::inside(path) ? brought(texts, path) : std::string();
            if (within.empty() || !plugin_files::inside(path) || !ours(path, text))
                return std::unexpected(std::format("`{}` is no text of a plugin in this project: a new one comes with its manifest, `plugins/<name>/<name>.plugin.xdef.ts`", path));
            wanted[within].emplace(path.substr(within.size() + 1), text);
        }
        // One left out whole: a state of the project that says nothing of it leaves it as it is; an edit does not take one away.
        for (const auto& [within, plugin] : plugins)
            if (!wanted.contains(within)) {
                plugin_files::Texts here = of(*plugin);
                if (reason == Reason::edit && !here.empty()) return std::unexpected(std::format("`{}` would be taken away whole: a person removes its directory", within));
                wanted.emplace(within, std::move(here));
            }
        std::vector<std::pair<const PluginEntry*, plugin_files::Texts>> were;  // those written, as they were
        const auto back = [&](std::string why) {
            for (const auto& [plugin, before] : were) {
                (void)plugin_files::write(plugin->directory, before, of(*plugin));
                (void)host->reload(plugin->manifest.name);
            }
            return std::unexpected(std::move(why));
        };
        std::string changed;
        const auto say = [&](const std::string& within, const std::vector<std::string>& written) {
            for (const std::string& path : written) changed += std::format("{}{}", changed.empty() ? "" : ",", json_text(std::format("{}/{}", within, path)));
        };
        for (const auto& [within, plugin] : plugins) {
            plugin_files::Texts before = of(*plugin);
            if (before == wanted[within]) continue;
            const std::string name = plugin->manifest.name;
            // A script this user agreed to run is agreed to as edited here (D-455), as far as it asks no more than it did.
            const bool runs = plugin->state != PluginState::found, keeps = !elsewhere && plugin->manifest.tier == Tier::script && host->agreed(name);
            if (runs && elsewhere) {
                if (auto stopped = host->disable(name); !stopped) return back(stopped.error());
                mlibs::log::log(mlibs::log::Level::warning, "studio.plugin",
                                std::format("`{}` was changed from elsewhere{}: it stopped, and runs again once the person here enables it", name,
                                            by ? std::format(" by {}", openas::short_form(*by)) : std::string()),
                                std::source_location::current());
            }
            const std::vector<std::string> effects = plugin->manifest.effects;
            const std::vector<std::string> written = plugin_files::write(plugin->directory, wanted[within], before);
            were.emplace_back(plugin, std::move(before));
            for (const std::string& path : written) {
                if (!runs || plugin_files::kind_of(path) != "manifest" || !wanted[within].contains(path)) continue;
                const auto now = load_manifest(plugin->directory / mcpplibs::os::fs::from_utf8(path));
                if (!now) return back(std::format("`{}` does not load so: {} (its files are as they were)", name, to_text(now.error())));
                for (const std::string& effect : now->effects)
                    if (!std::ranges::contains(effects, effect))
                        return back(std::format("`{}` runs without the effect `{}`: a person disables it first, and is asked when it is enabled again", name, effect));
            }
            if (auto reloaded = host->reload(name); !reloaded) return back(std::format("`{}` does not load so: {} (its files are as they were)", name, reloaded.error()));
            if (by) host->edited(name, *by);
            if (keeps)
                if (const auto kept = host->agree(name); !kept) mlibs::log::log(mlibs::log::Level::warning, "studio.plugin", kept.error(), std::source_location::current());
            say(within, written);
        }
        // A new one is found, and runs once a person enables it.
        for (const auto& [within, files] : wanted) {
            if (plugins.contains(within)) continue;
            const std::filesystem::path root = project / mcpplibs::os::fs::from_utf8(within);
            const plugin_files::Texts before = plugin_files::read(root);
            plugin_files::Texts whole = before;
            for (const auto& [path, text] : files) whole[path] = text;
            const std::vector<std::string> written = plugin_files::write(root, whole, before);
            const auto found = host->discover_plugin(root);
            if (!found) {
                (void)plugin_files::write(root, before, plugin_files::read(root));
                return back(std::format("`{}` is no plugin so: {}", within, to_text(found.error())));
            }
            if (by) host->edited(*found, *by);
            say(within, written);
        }
        return std::format(R"({{"changed":[{}]}})", changed);
    }
};

PluginFiles::PluginFiles(PluginHost& host, std::filesystem::path project, std::vector<std::string> held)
    : Carded({.name = "plugin", .interface_name = "mstudio.plugin.files@1", .capabilities = {.observation = true, .control = true}, .operations = {}}),
      impl_(std::make_unique<Impl>()) {
    impl_->host = &host;
    impl_->project = project.lexically_normal();
    impl_->held = std::move(held);
}
PluginFiles::~PluginFiles() = default;
void PluginFiles::by(const std::optional<openas::Actor>& actor, bool elsewhere) { impl_->by = actor, impl_->elsewhere = elsewhere; }

std::uint64_t PluginFiles::state_hash() const {
    mlibs::hash::Fnv1a hash;  // (as they were read: a file changed beside the window is read again, and its plugin with it)
    for (const auto& [within, plugin] : impl_->own()) hash.str(within).str(std::format("{:x}", plugin->code));
    return hash.value();
}
void PluginFiles::operate(std::string_view operation, const meng::agent::Request&, meng::agent::Answer& answer) {
    answer.fail(openas::error_code::not_found, std::format("`{}` is no operation of `plugin`: its files are written by project.edit", operation));
}
meng::agent::Facets PluginFiles::facets() const noexcept { return {.sources = true, .structure = true, .properties = true}; }  // (a project without one: nothing in them)
meng::agent::Sources* PluginFiles::sources() noexcept { return impl_.get(); }

std::expected<std::vector<meng::agent::DesignNode>, std::string> PluginFiles::children(std::string_view address) {
    if (auto found = plugin_files::children(impl_->texts(), address)) return std::move(*found);
    return std::unexpected(std::format("`{}` is no file or folder of the project's plugins", address));
}
std::vector<meng::agent::NodeKind> PluginFiles::kinds() const { return plugin_files::kinds("project.edit", {}); }
std::expected<std::vector<meng::agent::DesignProperty>, std::string> PluginFiles::properties(std::string_view address) {
    auto found = plugin_files::properties(impl_->texts(), address, std::format(R"({{"op":"project.edit","texts":{{{}:{{"$value":{{}}}}}}}})", json_text(std::format("plugin/{}", address))));
    if (found) return std::move(*found);
    return std::unexpected(std::format("`{}` is no file of the project's plugins", address));
}

}  // namespace mstudio
