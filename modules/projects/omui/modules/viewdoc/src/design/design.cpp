// omui.viewdoc.design: the subject `view` (see design.cppm) — the documents found, read and checked; the facets; the
// changes sent to meng.agent.documents.
module omui.viewdoc.design;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import mlibs.log;
import mlibs.ts;
import meng.agent.documents;
import omui.lang.ts;
import omui.view;
import omui.viewdoc;

namespace omui::viewdoc::design {

namespace {

namespace os = mcpplibs::os;
namespace agent = meng::agent;
namespace documents = meng::agent::documents;
namespace source = mlibs::ts::source;
using agent::DesignNode;
using agent::DesignProperty;
using agent::json_text;
using mlibs::json::Node;

constexpr mlibs::log::Log log{"viewdoc.design"};

constexpr std::array<std::string_view, 2> suffixes{".view.xdef.ts", ".view.xdef.json"};

bool typescript(std::string_view file) { return file.ends_with(".ts"); }

// Where a value at `pointer` is written, or the nearest of what holds it that is.
std::optional<source::Place> written(std::string_view text, std::string_view pointer) {
    for (std::string at(pointer);; at.erase(at.rfind('/'))) {
        if (auto found = source::place(text, at)) return *found;
        if (at.rfind('/') == std::string::npos) return std::nullopt;
    }
}

}  // namespace

struct Views::State {
    std::filesystem::path root;
    // The JSON a module's text gave, by the text and its name (none of one that imports beside itself).
    std::unordered_map<std::uint64_t, std::string> values;
    std::map<std::string, std::uint64_t, std::less<>> components;  // those defined, by their document's hash
    std::unique_ptr<Stages> stages;
    documents::Kept<std::vector<Fixture>> fixtures;
    std::map<std::string, std::pair<std::uint64_t, Scene>, std::less<>> scenes;  // by what was asked, with what each was made of

    std::expected<std::string, std::string> value(const std::filesystem::path& directory, std::string_view text, std::string_view file) {
        const std::string named = os::fs::generic_utf8(directory / os::fs::from_utf8(file));
        const bool alone = !text.contains("\"./") && !text.contains("'./") && !text.contains("\"../") && !text.contains("'../");
        const std::uint64_t key = documents::text_hash(text) * 1099511628211ull ^ documents::text_hash(named);
        if (const auto kept = values.find(key); alone && kept != values.end()) return kept->second;
        auto data = omui::lang::ts::evaluate_source(text, named, {});
        if (!data) {
            std::string why = data.error().text();
            for (std::size_t at = why.find(named); at != std::string::npos; at = why.find(named, at + file.size())) why.replace(at, named.size(), file);
            return std::unexpected(std::move(why));
        }
        if (data->kind != "view") return std::unexpected(std::format("{} defines `{}`, not a view: export default defineView({{ omui: \"0.1\", view: … }})", file, data->kind));
        if (alone) {
            if (values.size() >= 128) values.clear();
            values.emplace(key, data->json);
        }
        return std::move(data->json);
    }

    // Why a text is not a view document: each problem where the text writes it.
    std::optional<std::string> refused(const std::filesystem::path& directory, std::string_view text, std::string_view file) {
        std::string json(text);
        if (typescript(file)) {
            auto evaluated = value(directory, text, file);
            if (!evaluated) return std::move(evaluated.error());
            json = std::move(*evaluated);
        }
        auto result = viewdoc::read(json, {.file = std::string(file)});
        if (result.ok()) return std::nullopt;
        std::string out;
        for (Diagnostic& problem : result.diagnostics) {
            if (problem.level != Diagnostic::Level::error) continue;
            if (const auto at = typescript(file) ? written(text, problem.pointer) : std::nullopt)
                problem.line = static_cast<std::uint32_t>(at->line), problem.column = static_cast<std::uint32_t>(at->column);
            out += (out.empty() ? "" : "\n") + problem.text(file);
        }
        return out;
    }

    // The files of one suffix in one directory.
    documents::Files files(const std::filesystem::path& directory, std::string_view suffix) {
        documents::Files out{.name = "view", .suffix = suffix, .directory = directory, .locate = {}, .refused = {}};
        out.locate = [](const Node& root, const std::string& stem, std::span<const std::string> inside) -> std::expected<documents::Located, std::string> {
            const Item document = outline(root, stem);
            const Item* item = find(document, inside);
            if (!item) return std::unexpected(std::format("`{}` has no node there (ask `tree`)", stem));
            return documents::Located{item->pointer, item->inside};
        };
        out.refused = [this, directory](std::string_view text, std::string_view file) { return refused(directory, text, file); };
        if (typescript(suffix)) out.value = [this, directory](std::string_view text, std::string_view file) { return value(directory, text, file); };
        out.steps = [suffix](std::string_view verb, const Node& asked, const Node& root) { return steps(verb, asked, root, suffix); };
        return out;
    }

    // Where documents are: the directory, its `ui/`, and each plugin's; each with both kinds of file.
    struct Shelf {
        std::string rel;  // below the directory, ending in "/" (the directory itself: empty)
        documents::Files files;
    };
    std::vector<std::string> places() const {
        std::vector<std::string> out{""};
        std::error_code error;
        if (std::filesystem::is_directory(root / "ui", error)) out.emplace_back("ui/");
        std::vector<std::string> plugins;
        for (std::filesystem::directory_iterator one(root / "plugins", error), end; !error && one != end; one.increment(error))
            if (std::filesystem::is_directory(one->path() / "ui", error)) plugins.push_back("plugins/" + os::fs::utf8(one->path().filename()) + "/ui/");
        std::ranges::sort(plugins);
        out.append_range(plugins);
        return out;
    }
    std::vector<Shelf> shelves() {
        std::vector<Shelf> out;
        for (const std::string& rel : places())
            for (const std::string_view suffix : suffixes) out.push_back({rel, files(rel.empty() ? root : root / os::fs::from_utf8(rel), suffix)});
        return out;
    }

    // One document, and where it is.
    struct Doc {
        std::string stem, file, text;  // `file`: its name in its shelf
        Shelf shelf;
        [[nodiscard]] std::string path() const { return shelf.rel + file; }
        [[nodiscard]] std::expected<mlibs::json::Document, std::string> read() const { return shelf.files.read(text, file); }
    };
    // Every document, the first of two of a name.
    std::vector<Doc> documents() {
        std::vector<Doc> out;
        for (const Shelf& shelf : shelves()) {
            const documents::Folder folder = shelf.files.folder();
            for (const std::string& name : folder.names()) {
                std::string stem = name.substr(0, name.size() - shelf.files.suffix.size());
                if (std::ranges::contains(out, stem, &Doc::stem)) continue;
                if (auto text = folder.text(name)) out.push_back({std::move(stem), name, std::move(*text), shelf});
            }
        }
        return out;
    }
    std::optional<Doc> document(std::string_view stem) {
        for (Doc& one : documents())
            if (one.stem == stem) return std::move(one);
        return std::nullopt;
    }

    // The components the directory's documents define, known to the others.
    void define_components() {
        for (const Doc& doc : documents()) {
            if (!doc.text.contains("component")) continue;
            const auto read = doc.read();
            if (!read || !read->root()["component"]) continue;
            const std::string json = read->root().dump();
            const std::uint64_t hash = documents::text_hash(json);
            if (const auto known = components.find(doc.stem); known != components.end() && known->second == hash) continue;
            if (auto defined = define_component(json, {.file = doc.path()})) components.insert_or_assign(doc.stem, hash);
            else log.debug("{}: its component is not defined: {}", doc.path(), defined.error().front().message);
        }
    }

    // The files a request's `node` or `file` is of: the change reads and writes there.
    documents::Files target(const agent::Request& request, std::string_view operation) {
        const Node all = request.document->root();
        const Node first = operation == "view.edit" ? all["edits"][std::size_t{0}] : all;
        if (const auto node = first["node"].text()) {
            if (auto found = document(documents::split(*node).stem)) return std::move(found->shelf.files);
        } else if (const auto file = first["file"].text()) {
            const std::string_view suffix = typescript(*file) ? suffixes[0] : suffixes[1];
            if (file->contains('/')) return files(root, suffix);  // a path from the directory
            for (Doc& one : documents())
                if (one.file == *file) return std::move(one.shelf.files);
            return files(root, suffix);
        }
        return files(root, suffixes[0]);
    }

    // `<document>[/node][@states]` (empty: the first document) as it is shown.
    std::expected<Scene, std::string> scene(std::string_view of) {
        const std::size_t mark = of.find('@');
        std::string stem = documents::split(of.substr(0, mark)).stem;
        std::optional<Doc> doc;
        if (stem.empty()) {
            if (auto all = documents(); !all.empty()) doc = std::move(all.front()), stem = doc->stem;
        } else {
            doc = document(stem);
        }
        if (!doc) return std::unexpected(stem.empty() ? std::string("the directory has no view document") : std::format("no view `{}` here (ask `tree`)", stem));
        define_components();
        const std::filesystem::path directory = doc->shelf.rel.empty() ? root : root / os::fs::from_utf8(doc->shelf.rel);
        // Kept while the document, its fixtures and the components it may use are the same.
        std::uint64_t made = documents::text_hash(doc->text) ^ fixtures_hash(directory, stem);
        for (const auto& [name, hash] : components) made = (made ^ hash) * 1099511628211ull;
        if (const auto kept = scenes.find(of); kept != scenes.end() && kept->second.first == made) return kept->second.second;
        Scene out{.stem = stem, .file = doc->path(), .json = {}, .problem = {}, .states = {}};
        auto states = states_of(directory, stem, mark == std::string_view::npos ? std::string_view() : of.substr(mark + 1), fixtures);
        if (!states) return std::unexpected(states.error());
        out.states = std::move(*states);
        if (auto why = doc->shelf.files.refused(doc->text, doc->file)) out.problem = std::move(*why);
        else if (const auto read = doc->read()) out.json = with_addresses(read->root(), stem);
        else out.problem = read.error();
        if (scenes.size() >= 32) scenes.clear();
        scenes.insert_or_assign(std::string(of), std::pair{made, out});
        return out;
    }

    void check(const agent::Request& request, agent::Answer& answer) {
        const auto file = request.document->root()["file"].text();
        if (!file || file->empty()) return answer.fail(openas::error_code::invalid_argument, "`view.check` needs `file`, a document of the directory");
        std::optional<Doc> doc;
        for (Doc& one : documents())
            if (one.file == *file || one.path() == *file) doc = std::move(one);
        if (!doc) {
            std::string have;
            for (const Doc& one : documents()) have += (have.empty() ? "" : ", ") + one.path();
            return answer.fail(openas::error_code::not_found, std::format("no document `{}` here ({})", *file, have.empty() ? "the directory has none" : have));
        }
        define_components();
        if (const auto why = doc->shelf.files.refused(doc->text, doc->file)) return answer.fail(openas::error_code::invalid_argument, *why);
        const auto read = doc->read();
        if (!read) return answer.fail(openas::error_code::invalid_argument, read.error());
        const Node root = read->root();
        const Item outlined = outline(root, doc->stem);
        std::string elements, signals, models;
        const auto walk = [&](this const auto& self, const Item& item, const std::string& address) -> void {
            if (is_element(item.kind)) {
                const Node id = root.at(item.pointer)["id"];
                elements += std::format(R"({}{{"node":{},"type":{}{}}})", elements.empty() ? "" : ",", json_text(address), json_text(item.kind),
                                        id ? std::format(R"(,"id":{})", id.dump()) : std::string());
            }
            for (const Item& one : item.items) self(one, address + "/" + one.word);
        };
        walk(outlined, doc->stem);
        for (const Item& section : outlined.items) {
            std::string* into = section.kind == "signals" ? &signals : section.kind == "models" ? &models : nullptr;
            if (into)
                for (const Item& one : section.items) *into += (into->empty() ? "" : ",") + json_text(one.word);
        }
        std::string warnings;
        const std::string json = root.dump();
        const auto result = viewdoc::read(typescript(doc->file) ? json : doc->text, {.file = doc->file});
        for (const Diagnostic& one : result.diagnostics) {
            std::uint32_t line = one.line, column = one.column;
            if (const auto at = typescript(doc->file) ? written(doc->text, one.pointer) : std::nullopt)
                line = static_cast<std::uint32_t>(at->line), column = static_cast<std::uint32_t>(at->column);
            warnings += std::format(R"({}{{"message":{},"line":{},"column":{},"pointer":{}}})", warnings.empty() ? "" : ",", json_text(one.message), line, column,
                                    json_text(one.pointer));
        }
        answer.data(std::format(R"({{"file":{},"name":{},"kind":{},"elements":[{}],"signals":[{}],"models":[{}],"warnings":[{}]}})", json_text(doc->path()),
                                json_text(outlined.label), json_text(root["component"] ? "component" : "view"), elements, signals, models, warnings));
        answer.result();
    }
};

namespace {

const agent::Card card{.name = "view",
                       .interface_name = "omui.viewdoc@1",
                       .capabilities = {.observation = true, .control = true},
                       .operations = catalog,
                       .listing = design::listing,
                       .guide = design::guide};

}  // namespace

Views::Views(std::filesystem::path directory, std::vector<std::string> theme) : Views(std::move(directory), std::make_shared<State>()) {
    state_->stages = std::make_unique<Stages>(std::move(theme));
}

Views::Views(std::filesystem::path directory, std::shared_ptr<State> state)
    : Designed(card, state->files(std::filesystem::absolute(directory), suffixes[0])), state_(std::move(state)) {
    state_->root = std::filesystem::absolute(directory);
    register_primitives();
}

Views::~Views() = default;

void Views::operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    if (operation == "view.check") return state_->check(request, answer);
    constexpr std::array<std::string_view, 5> changes{"view.set", "view.insert", "view.remove", "view.move", "view.edit"};
    if (!std::ranges::contains(changes, operation)) return answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the view's operations", operation));
    state_->define_components();
    state_->target(request, operation).change(operation, request, answer, [this](std::string_view address) { return documents::addresses_in(*this, address); });
}

std::uint64_t Views::state_hash() const {
    std::uint64_t out = 0;
    for (const auto& shelf : state_->shelves())
        out = (out ^ (documents::text_hash(shelf.rel + std::string(shelf.files.suffix)) + shelf.files.hash())) * 1099511628211ull;
    return out;
}

std::map<std::string, std::string> Views::texts() {
    std::map<std::string, std::string> out;
    for (const auto& shelf : state_->shelves())
        for (auto& [name, text] : shelf.files.texts()) out.emplace(shelf.rel + name, std::move(text));
    return out;
}

std::expected<std::string, std::string> Views::apply(const std::map<std::string, std::string>& texts, Reason) {
    std::set<std::string> places;
    for (std::string& rel : state_->places()) places.insert(std::move(rel));
    for (const auto& [key, text] : texts) places.insert(key.substr(0, key.rfind('/') + 1));
    std::string changed, removed;
    for (const std::string& rel : places)
        for (const std::string_view suffix : suffixes) {
            std::map<std::string, std::string> here;
            for (const auto& [key, text] : texts)
                if (key.substr(0, key.rfind('/') + 1) == rel && key.ends_with(suffix)) here.emplace(key.substr(rel.size()), text);
            const std::filesystem::path directory = rel.empty() ? state_->root : state_->root / os::fs::from_utf8(rel);
            std::error_code error;
            if (here.empty() && !std::filesystem::is_directory(directory, error)) continue;
            const auto done = state_->files(directory, suffix).apply(here);
            if (!done) return std::unexpected(done.error());
            const auto read = mlibs::json::Document::parse(*done, "applied");
            if (!read) continue;
            for (const Node& one : read->root()["changed"].items()) changed += (changed.empty() ? "" : ",") + json_text(rel + one.text().value_or(""));
            for (const Node& one : read->root()["removed"].items()) removed += (removed.empty() ? "" : ",") + json_text(rel + one.text().value_or(""));
        }
    return std::format(R"({{"changed":[{}],"removed":[{}]}})", changed, removed);
}

std::string Views::state() { return std::format("{:016x}", state_hash()); }

agent::Facets Views::facets() const noexcept {
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .space = true};
}

std::vector<std::string> Views::formats() const { return {std::string(agent::rgba8)}; }

std::expected<agent::Picture, std::string> Views::preview(const agent::PreviewAsk& ask) {
    if (!ask.asset.empty()) return std::unexpected(std::string("a view has no assets"));
    if (!ask.format.empty() && ask.format != agent::rgba8) return std::unexpected(std::format("a view is drawn as {}", agent::rgba8));
    const auto scene = state_->scene(ask.at);
    if (!scene) return std::unexpected(scene.error());
    return state_->stages->picture(*scene, ask.time, ask.scale > 0 ? ask.scale : 1);
}

std::optional<agent::Design::Extent> Views::extent(std::string_view of) {
    const auto scene = state_->scene(of);
    if (!scene) return std::nullopt;
    const auto [width, height] = Stages::extent(*scene);
    return agent::Design::Extent{width, height};
}

std::expected<std::vector<std::string>, std::string> Views::at(std::string_view of, double x, double y, double time) {
    const auto scene = state_->scene(of);
    if (!scene) return std::unexpected(scene.error());
    return state_->stages->at(*scene, x, y, time);
}

std::expected<std::vector<agent::DesignBox>, std::string> Views::boxes(std::string_view of, double time) {
    const auto scene = state_->scene(of);
    if (!scene) return std::unexpected(scene.error());
    return state_->stages->boxes(*scene, time);
}

std::expected<Shown, std::string> Views::drawing(std::string_view of, double time) {
    const auto scene = state_->scene(of);
    if (!scene) return std::unexpected(scene.error());
    return state_->stages->display(*scene, time);
}

std::expected<agent::SourcePlace, std::string> Views::source_of(std::string_view address) {
    const documents::Address at = documents::split(address);
    const auto doc = state_->document(at.stem);
    if (!doc) return std::unexpected(std::format("no view `{}` here (ask `tree`)", at.stem));
    const auto read = doc->read();
    if (!read) return std::unexpected(std::format("{} does not read: {}", doc->path(), read.error()));
    const Item outlined = outline(read->root(), at.stem);
    const Item* item = find(outlined, at.inside);
    if (!item) return std::unexpected(std::format("`{}` has no node `{}` (ask `tree`)", at.stem, address));
    const auto place = written(doc->text, item->pointer);
    if (!place) return std::unexpected(std::format("`{}` is not written in {}", address, doc->path()));
    return agent::SourcePlace{.path = doc->path(), .line = place->line, .column = place->column};
}

std::expected<std::vector<DesignNode>, std::string> Views::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const auto& doc : state_->documents()) {
            const auto read = doc.read();
            if (!read) {
                out.push_back({.address = doc.stem, .kind = "document", .label = doc.stem + " (does not read)", .children = 0});
                continue;
            }
            const Item outlined = outline(read->root(), doc.stem);
            out.push_back({.address = doc.stem, .kind = "document", .label = outlined.label, .children = outlined.items.size()});
        }
        return out;
    }
    const documents::Address at = documents::split(address);
    const auto doc = state_->document(at.stem);
    if (!doc) return std::unexpected(std::format("no view `{}` here", at.stem));
    const auto read = doc->read();
    if (!read) {
        if (at.inside.empty()) return out;
        return std::unexpected(std::format("{} does not read: {}", doc->path(), read.error()));
    }
    const Item outlined = outline(read->root(), at.stem);
    const Item* item = find(outlined, at.inside);
    if (!item) return std::unexpected(std::format("`{}` has no node `{}`", at.stem, address));
    for (const Item& one : item->items)
        out.push_back({.address = std::format("{}/{}", address, one.word), .kind = one.kind, .label = one.label, .children = one.items.size()});
    return out;
}

std::vector<agent::NodeKind> Views::kinds() const {
    state_->define_components();
    std::set<std::string, std::less<>> containers{"box", "column", "row", "stack", "grid", "scroll_view", "card", "panel", "group", "toolbar", "form", "dialog", "section"};
    for (const auto& doc : state_->documents()) {
        const auto read = doc.read();
        if (!read) continue;
        const auto walk = [&](this const auto& self, const Item& item) -> void {
            if (is_element(item.kind) && !item.items.empty()) containers.insert(item.kind);
            for (const Item& one : item.items) self(one);
        };
        walk(outline(read->root(), doc.stem));
    }
    return node_kinds(containers);
}

std::expected<std::vector<DesignProperty>, std::string> Views::properties(std::string_view address) {
    state_->define_components();
    const documents::Address at = documents::split(address);
    const auto doc = state_->document(at.stem);
    if (!doc) return std::unexpected(std::format("no view `{}` here", at.stem));
    const auto read = doc->read();
    if (!read) return std::unexpected(std::format("{} does not read: {}", doc->path(), read.error()));
    const Node root = read->root();
    const Item outlined = outline(root, at.stem);
    const Item* item = find(outlined, at.inside);
    if (!item) return std::unexpected(std::format("`{}` has no node `{}`", at.stem, address));
    std::vector<DesignProperty> out = node_properties(doc->shelf.files, address, outlined, *item, root);
    // What an expression, a binding or a message gives now, in the document's first state.
    const auto computes = [](const DesignProperty& one) { return one.unit == "expr" || one.unit == "bind" || one.unit == "tr"; };
    if (is_element(item->kind) && std::ranges::any_of(out, computes))
        if (const auto scene = state_->scene(at.stem))
            for (std::size_t index = 0, given = out.size(); index < given; ++index) {
                if (!computes(out[index])) continue;
                const std::string name = out[index].name;
                const auto value = state_->stages->now(*scene, address, name);
                if (!value) continue;
                const auto parsed = mlibs::json::Document::parse(*value, "now");
                const agent::ValueType type = !parsed                    ? agent::ValueType::json
                                              : parsed->root().is_number()  ? agent::ValueType::number
                                              : parsed->root().is_boolean() ? agent::ValueType::boolean
                                              : parsed->root().is_string()  ? agent::ValueType::text
                                                                            : agent::ValueType::json;
                out.push_back({.name = name + ".now", .type = type, .value = *value, .values = {}, .unit = {}, .write = {}, .computed = {}});
            }
    if (!typescript(doc->file)) return out;
    // What the module computes is not written: it says where. Each place is looked for once (a place lexes the text).
    std::map<std::string, std::optional<source::Place>, std::less<>> places;
    for (DesignProperty& property : out) {
        if (property.name.ends_with(".now")) continue;
        std::string pointer = item->pointer;
        if (is_element(item->kind) && property.name != "id" && property.name != "type")
            pointer += property.name.starts_with("on.") ? "/on/" + property.name.substr(3) : "/props/" + mlibs::json::escape(property.name);
        else if (item->kind != "model" || !root.at(item->pointer).is_string())
            pointer += "/" + property.name;
        if (property.unit == "expr" || property.unit == "bind" || property.unit == "tr") {
            if (is_element(item->kind)) pointer += "/" + property.unit;
        }
        // What holds a value the data has not is where it would be written.
        while (!root.at(pointer) && pointer.contains('/')) pointer.erase(pointer.rfind('/'));
        auto found = places.find(pointer);
        if (found == places.end()) found = places.emplace(pointer, written(doc->text, pointer)).first;
        const auto& place = found->second;
        if (!place || place->literal) continue;
        property.write.clear();
        property.computed = std::format("{}:{}", doc->path(), place->line);
    }
    return out;
}

}  // namespace omui::viewdoc::design
