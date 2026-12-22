// mstudio:plugin_design (plugin_design.cppm): a plugin's files as a design's sources, edited and kept in a history.
module mstudio;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.base64;
import mlibs.hash;
import mlibs.json;
import mcpplibs.os;

namespace mstudio {

namespace {

using meng::agent::json_text;

// What kind of source a file is, by its name.
std::string kind_of(std::string_view path) {
    if (path.ends_with(".plugin.xdef.ts") || path.ends_with(".plugin.xdef.json")) return "manifest";
    if (path.ends_with(".ops.xdef.ts") || path.ends_with(".ops.xdef.json")) return "catalog";
    if (path.ends_with(".cases.xdef.ts") || path.ends_with(".cases.xdef.json")) return "cases";
    if (path.ends_with(".view.xdef.ts") || path.ends_with(".view.xdef.json")) return "view";
    if (path.ends_with(".ts") || path.ends_with(".js")) return "code";
    return "file";
}

// A path a plugin's file may have: inside its directory, none of its parts hidden or climbing out.
// Whether a file's bytes are text: UTF-8 with no NUL (a picture, a glTF's buffer: no).
bool is_text(std::string_view bytes) noexcept {
    for (std::size_t at = 0; at < bytes.size();) {
        const auto first = static_cast<unsigned char>(bytes[at]);
        const std::size_t length = first < 0x80 ? 1 : first >= 0xC2 && first < 0xE0 ? 2 : first >= 0xE0 && first < 0xF0 ? 3 : first >= 0xF0 && first < 0xF5 ? 4 : 0;
        if (first == 0 || length == 0 || at + length > bytes.size()) return false;
        char32_t code = length == 1 ? first : first & (0x7Fu >> length);
        for (std::size_t more = 1; more < length; ++more) {
            const auto next = static_cast<unsigned char>(bytes[at + more]);
            if ((next & 0xC0) != 0x80) return false;
            code = (code << 6) | (next & 0x3F);
        }
        if ((length == 3 && code < 0x800) || (length == 4 && (code < 0x10000 || code > 0x10FFFF)) || (code >= 0xD800 && code < 0xE000)) return false;
        at += length;
    }
    return true;
}
// A file as a request carries it: its text, or its bytes where they are none.
std::string carried(std::string_view bytes) {
    if (is_text(bytes)) return json_text(bytes);
    return std::format(R"({{"base64":{}}})", json_text(mlibs::base64::encode(std::span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()))));
}
// What a request puts in a file: nothing (null, or left out: the file taken out), its text, its bytes.
std::expected<std::optional<std::string>, std::string> put_in(const mlibs::json::Node& value) {
    if (!value || value.is_null()) return std::nullopt;
    if (const auto text = value.text()) return std::string(*text);
    const auto coded = value["base64"].text();
    if (!coded) return std::unexpected(std::string("a file is its text, {\"base64\": …} where its bytes are no text, or null to take it out"));
    const auto bytes = mlibs::base64::decode(*coded);
    if (!bytes) return std::unexpected(bytes.error());
    return std::string(bytes->begin(), bytes->end());
}

bool inside(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.contains('\\') || path.contains(':')) return false;
    for (const auto part : std::views::split(path, '/')) {
        const std::string_view word(part.begin(), part.end());
        if (word.empty() || word == "." || word == ".." || word.front() == '.') return false;
    }
    return true;
}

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

    [[nodiscard]] std::filesystem::path directory() const {
        const PluginEntry* entry = host->find(name);
        return entry ? entry->directory : std::filesystem::path();
    }
    [[nodiscard]] std::uint64_t code() const {
        const PluginEntry* entry = host->find(name);
        return entry ? entry->code : 0;
    }
    // Every file of its directory but what is hidden, by its path inside it.
    std::map<std::string, std::string> read() const {
        std::map<std::string, std::string> out;
        const std::filesystem::path root = directory();
        std::error_code error;
        for (auto file = std::filesystem::recursive_directory_iterator(root, error); file != std::filesystem::recursive_directory_iterator(); file.increment(error)) {
            if (mcpplibs::os::fs::utf8(file->path().filename()).starts_with('.')) {
                if (file->is_directory(error)) file.disable_recursion_pending();
                continue;
            }
            if (!file->is_regular_file(error)) continue;
            out.emplace(mcpplibs::os::fs::generic_utf8(file->path().lexically_relative(root)), mcpplibs::os::fs::read(file->path()).value_or(""));
        }
        return out;
    }
    // The files written as `texts` says (one it lacks taken out), then the plugin reloaded; when it does not load,
    // the files put back as they were and the plugin reloaded so, and why.
    std::expected<std::string, std::string> put(const std::map<std::string, std::string>& texts) {
        for (const auto& [path, text] : texts)
            if (!inside(path)) return std::unexpected(std::format("`{}` is no path inside the plugin's directory: a file's path, its parts not hidden", path));
        const std::map<std::string, std::string> before = read();
        const auto write = [&](const std::map<std::string, std::string>& wanted, const std::map<std::string, std::string>& now) -> std::vector<std::string> {
            std::vector<std::string> changed;
            const std::filesystem::path root = directory();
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
        };
        const std::vector<std::string> changed = write(texts, before);
        if (changed.empty()) return std::string(R"({"changed":[]})");
        if (auto reloaded = host->reload(name); !reloaded) {
            (void)write(before, read());
            (void)host->reload(name);
            return std::unexpected(std::format("`{}` does not load so: {} (its files are as they were)", name, reloaded.error()));
        }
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
        *impl_->history, impl_->files, meng::agent::HistoryNames{.list = "plugin.history", .commit = "plugin.history.commit", .edit = "plugin.edit", .merge = "plugin.history.merge"});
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
    const auto texts = impl_->read();
    if (!address.empty() && !texts.contains(std::string(address)) &&
        std::ranges::none_of(texts, [&](const auto& each) { return each.first.starts_with(std::format("{}/", address)); }))
        return std::unexpected(std::format("`{}` is no file or folder of `{}`: ask plugin.sources", address, impl_->name));
    std::vector<meng::agent::DesignNode> out;
    const std::string prefix = address.empty() ? std::string() : std::format("{}/", address);
    std::map<std::string, std::size_t> folders;
    for (const auto& [path, text] : texts) {
        if (!path.starts_with(prefix)) continue;
        const std::string rest = path.substr(prefix.size());
        if (const auto slash = rest.find('/'); slash != std::string::npos) {
            ++folders[prefix + rest.substr(0, slash)];
            continue;
        }
        out.push_back({.address = path, .kind = kind_of(path), .label = rest, .children = 0});
    }
    for (const auto& [folder, count] : folders) out.push_back({.address = folder, .kind = "folder", .label = folder.substr(prefix.size()), .children = count});
    return out;
}

std::vector<meng::agent::NodeKind> PluginDesign::kinds() const {
    std::vector<meng::agent::NodeKind> out;
    for (const std::string_view kind : {"manifest", "catalog", "code", "view", "cases", "file"})
        out.push_back({.kind = std::string(kind), .summary = std::format("a {} of the plugin, its text written by plugin.edit", kind),
                       .insert = {}, .remove = R"({"op":"plugin.edit","path":{"$address":{}},"text":null})", .move = {}});
    out.push_back({.kind = "folder", .summary = "a folder of the plugin's files", .insert = {}, .remove = {}, .move = {}});
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> PluginDesign::properties(std::string_view address) {
    const auto texts = impl_->read();
    const auto found = texts.find(std::string(address));
    if (found == texts.end()) {
        if (std::ranges::any_of(texts, [&](const auto& each) { return each.first.starts_with(std::format("{}/", address)); })) return std::vector<meng::agent::DesignProperty>{};
        return std::unexpected(std::format("`{}` is no file of `{}`: ask plugin.sources", address, impl_->name));
    }
    // What is no text is told by its size: a picture is not edited as words.
    if (!is_text(found->second)) return std::vector<meng::agent::DesignProperty>{{.name = "bytes", .type = meng::agent::ValueType::integer, .value = std::to_string(found->second.size())}};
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
         .write = std::format(R"({{"op":"plugin.edit","path":{},"text":{{"$value":{{}}}}}})", json_text(address))}};
}

void PluginDesign::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    Impl& impl = *impl_;
    const PluginEntry* entry = impl.host->find(impl.name);
    if (!entry) return answer.fail(openas::error_code::not_found, std::format("no plugin `{}` is here", impl.name));
    if (operation == "plugin.sources") {
        std::string out;
        for (const auto& [path, text] : impl.read())
            out += std::format("{}{{\"path\":{},\"kind\":{},\"bytes\":{}}}", out.empty() ? "" : ",", json_text(path), json_text(kind_of(path)), text.size());
        std::string effects;
        for (const std::string& effect : entry->manifest.effects) effects += std::format("{}{}", effects.empty() ? "" : ",", json_text(effect));
        answer.data(std::format(R"({{"plugin":{},"directory":{},"author":{},"effects":[{}],"sources":[{}]}})", json_text(impl.name),
                                json_text(mcpplibs::os::fs::generic_utf8(entry->directory)), json_text(entry->author()), effects, out));
        return answer.result();
    }
    if (operation == "plugin.edit") {
        // One file (`path`, `text`) or several at once (`files`: path → text, null taking one out): what has to change
        // together — a catalog and the code that defines it — put in by one reload, one change, one undo.
        std::vector<std::pair<std::string, std::optional<std::string>>> wanted;
        const auto want = [&](const std::string& path, const mlibs::json::Node& value) {
            auto read = put_in(value);
            if (!read) answer.fail(openas::error_code::invalid_argument, std::format("`{}`: {}", path, read.error()));
            else wanted.emplace_back(path, std::move(*read));
            return read.has_value();
        };
        if (request["files"].is_object()) {
            for (const auto& [path, value] : request["files"].members())
                if (!want(path, value)) return;
        } else if (!want(request["path"].text().value_or(""), request["text"])) {
            return;
        }
        if (wanted.empty())
            return answer.fail(openas::error_code::invalid_argument, "`plugin.edit` names a file (`path`, `text`) or several (`files`)", openas::exit_code::failed,
                               std::format("[{}]", meng::agent::way_out("its files", R"({"op":"plugin.sources"})")));
        for (const auto& [path, text] : wanted)
            if (!inside(path))
                return answer.fail(openas::error_code::invalid_argument, std::format("`{}` is no path inside the plugin's directory", path), openas::exit_code::failed,
                                   std::format("[{}]", meng::agent::way_out("its files", R"({"op":"plugin.sources"})")));
        auto texts = impl.read();
        std::string befores;
        for (const auto& [path, text] : wanted) {
            const auto found = texts.find(path);
            befores += std::format("{}{}:{}", befores.empty() ? "" : ",", json_text(path), found == texts.end() ? std::string("null") : carried(found->second));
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
            answer.changed(path, "text", text ? "set" : "remove", text ? carried(*text) : std::string("null"));
            paths += std::format("{}{}", paths.empty() ? "" : ",", json_text(path));
        }
        answer.undo(undo);
        answer.data(std::format(R"({{"paths":[{}],"author":{},"put":{},"undo":{}}})", paths, json_text(impl.host->find(impl.name)->author()), *put, undo));
        return answer.result();
    }
    const auto named = std::ranges::find(history_operations, operation, &std::pair<std::string_view, std::string_view>::first);
    if (named == history_operations.end()) return answer.fail(openas::error_code::not_found, std::format("`{}` is no operation of `plugin`", operation));
    const std::string actor = openas::format(request.actor);
    const bool puts_files = named->second == "switch" || named->second == "revert" || named->second == "merge";
    const auto before = puts_files ? impl.read() : std::map<std::string, std::string>{};
    auto done = impl.operations->run(named->second, request.document->root(), actor);
    if (!done) {
        const std::string_view code = impl.operations->refused_as.empty() ? std::string_view(openas::error_code::failed) : impl.operations->refused_as;
        return answer.fail(code, done.error(), openas::exit_code::failed,
                           impl.operations->refused_next.empty() ? std::format("[{}]", meng::agent::way_out("the history as it is", R"({"op":"plugin.history"})"))
                                                                 : impl.operations->refused_next);
    }
    // A switch, a revert or a merge puts other files in: who did it is the author of what runs now, and its undo is
    // the files as they were (each that differs; one that was not there, taken out), the bytes they had.
    if (puts_files) {
        impl.host->edited(impl.name, request.actor);
        const auto after = impl.read();
        std::string files;
        const auto restore = [&](const std::string& path, const std::string* text) {
            files += std::format("{}{}:{}", files.empty() ? "" : ",", json_text(path), text ? carried(*text) : std::string("null"));
        };
        for (const auto& [path, text] : before)
            if (const auto now = after.find(path); now == after.end() || now->second != text) restore(path, &text);
        for (const auto& [path, text] : after)
            if (!before.contains(path)) restore(path, nullptr);
        answer.changed("", "", "set");
        if (!files.empty()) answer.undo(std::format(R"({{"op":"plugin.edit","files":{{{}}}}})", files));
    }
    answer.data(*done);
    answer.result();
}

}  // namespace mstudio
