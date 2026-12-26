// mstudio:plugin_design (plugin_design.cppm): a plugin's files as a design's sources, edited and kept in a history.
module mstudio;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import mlibs.log;
import mcpplibs.os;

namespace mstudio {

namespace {

using meng::agent::json_text;

// The operations of the history, by the catalog's names.
constexpr std::array<std::pair<std::string_view, std::string_view>, 9> history_operations{{{"plugin.history", "history"},
                                                                                           {"plugin.history.commit", "commit"},
                                                                                           {"plugin.history.branch", "branch"},
                                                                                           {"plugin.history.switch", "switch"},
                                                                                           {"plugin.history.revert", "revert"},
                                                                                           {"plugin.history.diff", "diff"},
                                                                                           {"plugin.history.merge", "merge"},
                                                                                           {"plugin.history.tag", "tag"},
                                                                                           {"plugin.history.offer", "offer"}}};

}  // namespace

struct PluginDesign::Impl {
    // The plugin's files as a design's sources: read from its directory, put in by writing them and reloading it.
    struct Files final : meng::agent::Sources {
        Impl* impl = nullptr;
        std::map<std::string, std::string> texts() override { return impl->read(); }
        std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override { return impl->put(texts); }
        std::string state() override { return std::format("{:016x}", impl->code()); }
    };

    PluginHost* host = nullptr;
    std::string name;
    std::filesystem::path history_directory;
    Files files;
    std::unique_ptr<meng::agent::History> history;
    std::unique_ptr<meng::agent::HistoryOperations> operations;
    bool elsewhere = false;  // who asks now joined from another machine

    [[nodiscard]] std::filesystem::path directory() const {
        const PluginEntry* entry = host->find(name);
        return entry ? entry->directory : std::filesystem::path();
    }
    [[nodiscard]] std::uint64_t code() const {
        const PluginEntry* entry = host->find(name);
        return entry ? entry->code : 0;
    }
    std::map<std::string, std::string> read() const { return plugin_files::read(directory()); }
    // The files written as `texts` says (one it lacks taken out), then the plugin reloaded; when it does not load,
    // the files put back as they were and the plugin reloaded so, and why.
    std::expected<std::string, std::string> put(const std::map<std::string, std::string>& texts) {
        for (const auto& [path, text] : texts)
            if (!plugin_files::inside(path)) return std::unexpected(std::format("`{}` is no path inside the plugin's directory: a file's path, its parts not hidden", path));
        const std::map<std::string, std::string> before = read();
        // A script this user agreed to run is agreed to as edited here: its author's edits in this workbench keep the
        // agreement (D-455); a service's program is agreed to again.
        const PluginEntry* const entry = host->find(name);
        // … but not as somebody who joined from elsewhere edits it: it stops, and the person here enables it again.
        const bool keeps = !elsewhere && entry && entry->manifest.tier == Tier::script && host->agreed(name);
        if (elsewhere && entry && entry->state != PluginState::found)
            if (auto stopped = host->disable(name); !stopped) return std::unexpected(stopped.error());
        const std::vector<std::string> changed = plugin_files::write(directory(), texts, before);
        if (changed.empty()) return std::string(R"({"changed":[]})");
        if (auto reloaded = host->reload(name); !reloaded) {
            (void)plugin_files::write(directory(), before, read());
            (void)host->reload(name);
            return std::unexpected(std::format("`{}` does not load so: {} (its files are as they were)", name, reloaded.error()));
        }
        if (keeps)
            if (const auto kept = host->agree(name); !kept) mlibs::log::log(mlibs::log::Level::warning, "studio.plugin", kept.error(), std::source_location::current());
        std::string said;
        for (const std::string& path : changed) said += std::format("{}{}", said.empty() ? "" : ",", json_text(path));
        return std::format(R"({{"changed":[{}],"reloaded":{}}})", said, json_text(name));
    }
};

PluginDesign::PluginDesign(PluginHost& host, std::string name, std::filesystem::path history) : impl_(std::make_unique<Impl>()) {
    impl_->host = &host;
    impl_->name = std::move(name);
    impl_->files.impl = impl_.get();
    impl_->history_directory = history.empty() ? impl_->directory() / ".mstudio" / "history" : std::move(history);
    impl_->history = std::make_unique<meng::agent::History>(impl_->history_directory);
    impl_->operations = std::make_unique<meng::agent::HistoryOperations>(
        *impl_->history, impl_->files, meng::agent::HistoryNames{.list = "plugin.history", .commit = "plugin.history.commit", .edit = "plugin.edit", .merge = "plugin.history.merge", .switch_to = "plugin.history.switch"});
    // Who made its last commit, when an agent did: its author still (not what its manifest's file says).
    const auto log = impl_->history->log(impl_->history->head_branch(), 1);
    if (!log.empty())
        if (const auto actor = openas::parse(log.front().actor); actor && actor->kind != openas::Kind::person) host.edited(impl_->name, *actor);
}

PluginDesign::~PluginDesign() = default;

const std::string& PluginDesign::plugin() const noexcept { return impl_->name; }
const std::filesystem::path& PluginDesign::history_directory() const noexcept { return impl_->history_directory; }

std::span<const meng::agent::control::CatalogEntry> PluginDesign::operations() const noexcept { return plugin_catalog::catalog; }
meng::agent::control::Guide PluginDesign::guide() const noexcept { return plugin_catalog::guide; }
std::string_view PluginDesign::listing() const noexcept { return plugin_catalog::listing; }
std::uint64_t PluginDesign::state_hash() const { return impl_->code(); }

meng::agent::Facets PluginDesign::facets() const noexcept {
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = false, .time = false};
}
meng::agent::Sources* PluginDesign::sources() noexcept { return &impl_->files; }

std::optional<meng::agent::Design::Place> PluginDesign::place_of(const meng::agent::Request& request) const {
    if (request.op != "plugin.edit") return std::nullopt;
    return Place{.address = request["path"].text().value_or(""), .property = "text"};
}

std::expected<std::vector<meng::agent::DesignNode>, std::string> PluginDesign::children(std::string_view address) {
    if (auto found = plugin_files::children(impl_->read(), address)) return std::move(*found);
    return std::unexpected(std::format("`{}` is no file or folder of `{}`: ask plugin.sources", address, impl_->name));
}

std::vector<meng::agent::NodeKind> PluginDesign::kinds() const { return plugin_files::kinds("plugin.edit", R"({"op":"plugin.edit","path":{"$address":{}},"text":null})"); }

std::expected<std::vector<meng::agent::DesignProperty>, std::string> PluginDesign::properties(std::string_view address) {
    auto found = plugin_files::properties(impl_->read(), address, std::format(R"({{"op":"plugin.edit","path":{},"text":{{"$value":{{}}}}}})", json_text(address)));
    if (found) return std::move(*found);
    return std::unexpected(std::format("`{}` is no file of `{}`: ask plugin.sources", address, impl_->name));
}

void PluginDesign::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    Impl& impl = *impl_;
    impl.elsewhere = request.joined;
    const PluginEntry* entry = impl.host->find(impl.name);
    if (!entry) return answer.fail(openas::error_code::not_found, std::format("no plugin `{}` is here", impl.name));
    if (operation == "plugin.sources") {
        std::string out;
        for (const auto& [path, text] : impl.read())
            out += std::format("{}{{\"path\":{},\"kind\":{},\"bytes\":{}}}", out.empty() ? "" : ",", json_text(path), json_text(plugin_files::kind_of(path)), text.size());
        std::string effects;
        for (const std::string& effect : entry->manifest.effects) effects += std::format("{}{}", effects.empty() ? "" : ",", json_text(effect));
        answer.data(std::format(R"({{"plugin":{},"directory":{},"author":{},"effects":[{}],"sources":[{}]}})", json_text(impl.name),
                                json_text(mcpplibs::os::fs::generic_utf8(entry->directory)), json_text(entry->author()), effects, out));
        return answer.result();
    }
    if (operation == "plugin.edit") {
        // One file (`path`, and `text` or one stretch of it, `find` and `put`) or several at once (`files`: path → text, a
        // stretch, or null taking one out): what has to change together — a catalog and the code that defines it — put in by
        // one reload, one change, one undo.
        auto texts = impl.read();
        std::vector<std::pair<std::string, std::optional<std::string>>> wanted;
        const auto take = [&](const std::string& path, std::expected<std::optional<std::string>, std::string> read) {
            if (!read) answer.fail(openas::error_code::invalid_argument, std::format("`{}`: {}", path, read.error()));
            else wanted.emplace_back(path, std::move(*read));
            return read.has_value();
        };
        const auto want = [&](const std::string& path, const mlibs::json::Node& value) {
            const auto now = texts.find(path);
            return take(path, meng::agent::read_source_edit(value, now == texts.end() ? nullptr : &now->second));
        };
        if (request["files"].is_object()) {
            for (const auto& [path, value] : request["files"].members())
                if (!want(path, value)) return;
        } else if (request["find"] || request["put"]) {
            const std::string path = request["path"].text().value_or("");
            const auto find = request["find"].text(), put = request["put"].text();
            const auto now = texts.find(path);
            if (!find || !put || now == texts.end())
                return answer.fail(openas::error_code::invalid_argument, "`find` and `put`, both texts, change one stretch of the file at `path`, which is there",
                                   openas::exit_code::failed, std::format("[{}]", meng::agent::way_out("its files", R"({"op":"plugin.sources"})")));
            auto made = meng::agent::with_stretch(now->second, *find, *put);
            if (!take(path, made ? std::expected<std::optional<std::string>, std::string>(std::move(*made)) : std::unexpected(made.error()))) return;
        } else if (!want(request["path"].text().value_or(""), request["text"])) {
            return;
        }
        if (wanted.empty())
            return answer.fail(openas::error_code::invalid_argument, "`plugin.edit` names a file (`path`, `text`) or several (`files`)", openas::exit_code::failed,
                               std::format("[{}]", meng::agent::way_out("its files", R"({"op":"plugin.sources"})")));
        for (const auto& [path, text] : wanted)
            if (!plugin_files::inside(path))
                return answer.fail(openas::error_code::invalid_argument, std::format("`{}` is no path inside the plugin's directory", path), openas::exit_code::failed,
                                   std::format("[{}]", meng::agent::way_out("its files", R"({"op":"plugin.sources"})")));
        const auto before = texts;
        std::string befores;
        for (const auto& [path, text] : wanted) {
            const auto found = texts.find(path);
            befores += std::format("{}{}:{}", befores.empty() ? "" : ",", json_text(path), found == texts.end() ? std::string("null") : meng::agent::source_json(found->second));
            if (text) texts[path] = *text;
            else if (found != texts.end()) texts.erase(found);
        }
        const std::string first = wanted.front().first;
        auto put = impl.put(texts);
        if (!put)
            return answer.fail(openas::error_code::failed, put.error(), openas::exit_code::failed,
                               std::format("[{}]", meng::agent::way_out("the file as it is, to edit again", std::format(R"({{"op":"props","subject":"plugin","at":{}}})", json_text(first)))));
        // Who edits it is its author from now on (the session's actor, never what a file says).
        impl.host->edited(impl.name, request.actor);
        const std::string undo = std::format(R"({{"op":"plugin.edit","files":{{{}}}}})", befores);
        std::string paths;
        for (const auto& [path, text] : wanted) {
            answer.changed(path, "text", text ? "set" : "remove", text ? meng::agent::source_json(*text) : std::string("null"));
            paths += std::format("{}{}", paths.empty() ? "" : ",", json_text(path));
        }
        answer.undo(undo);
        answer.data(std::format(R"({{"paths":[{}],"lines":{},"author":{},"put":{},"undo":{}}})", paths, meng::agent::changed_lines_json(before, texts),
                                json_text(impl.host->find(impl.name)->author()), *put, undo));
        return answer.result();
    }
    const auto named = std::ranges::find(history_operations, operation, &std::pair<std::string_view, std::string_view>::first);
    if (named == history_operations.end()) return answer.fail(openas::error_code::not_found, std::format("`{}` is no operation of `plugin`", operation));
    const std::string actor = openas::format(request.actor);
    auto done = impl.operations->run(named->second, request.document->root(), actor);
    if (!done) {
        impl.operations->refuse(answer, done.error(), R"({"op":"plugin.history"})");
        return;
    }
    // A switch, a revert or a merge puts other files in: who did it is the author of what runs now.
    if (!impl.operations->undo.empty()) {
        impl.host->edited(impl.name, request.actor);
        answer.changed("", "", "set");
        answer.undo(impl.operations->undo);
    }
    answer.data(*done);
    answer.result();
}

}  // namespace mstudio
