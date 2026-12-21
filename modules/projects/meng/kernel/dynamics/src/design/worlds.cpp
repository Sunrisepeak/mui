// meng.dynamics.design — the worlds of a directory as a designed subject (see design.cppm).
module meng.dynamics.design;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import mlibs.ts;
import mlibs.xdef;
import mlibs.xdef.compose;
import meng.agent;
import meng.agent.control;
import meng.dynamics.rigid3;
import mlibs.hash;
import mlibs.schema;

namespace meng::dynamics::design {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
namespace agent = meng::agent;
namespace source = mlibs::ts::source;
namespace compose = mlibs::xdef::compose;
using agent::json_text;

namespace {

constexpr std::string_view json_suffix = ".world.xdef.json", ts_suffix = ".world.xdef.ts";

std::string stem_of(std::string_view file) {
    if (file.ends_with(json_suffix)) return std::string(file.substr(0, file.size() - json_suffix.size()));
    if (file.ends_with(ts_suffix)) return std::string(file.substr(0, file.size() - ts_suffix.size()));
    return {};
}

// A world's value of a data module: the snapshot's pointer `/world/…` is the define call's argument's `/…`.
std::string in_text(std::string_view file, std::string_view pointer) {
    if (file.ends_with(ts_suffix) && pointer.starts_with("/world")) return std::string(pointer.substr(6));
    return std::string(pointer);
}

std::string escape(std::string_view key) { return mlibs::json::escape(key); }

struct Address {
    std::string world, kind, id;  // kind: "", "settings", "entities", "entity"
};
Address split(std::string_view address) {
    Address out;
    const auto first = address.find('/');
    out.world = std::string(address.substr(0, first));
    if (first == std::string_view::npos) return out;
    const std::string_view rest = address.substr(first + 1);
    if (rest == "settings") out.kind = "settings";
    else if (rest == "entities") out.kind = "entities";
    else if (rest.starts_with("entities/")) out.kind = "entity", out.id = std::string(rest.substr(9));
    else out.kind = "?";
    return out;
}

std::string set_request(std::string_view node, std::string_view property) {
    return std::format(R"({{"op":"world.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", json_text(node), json_text(property));
}

std::string vector_text(std::span<const double> values) {
    std::string out = "[";
    for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{}", index ? "," : "", values[index]);
    return out + "]";
}

}  // namespace

struct Worlds::Impl {
    fs::path directory;
    std::optional<std::map<std::string, std::string>> overlay;  // a version's texts, in place of the directory's
    // What a remove or a set took out, by file and pointer, as its text was: written back as it was by its undo.
    std::map<std::string, std::string> replaced;

    // ── the files ──
    std::vector<std::string> files() const {
        std::vector<std::string> out;
        if (overlay) {
            for (const auto& [name, text] : *overlay)
                if (!stem_of(name).empty()) out.push_back(name);
            return out;
        }
        std::error_code error;
        for (fs::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error)) {
            const std::string name = os::fs::utf8(entry->path().filename());
            if (!stem_of(name).empty()) out.push_back(name);
        }
        std::ranges::sort(out);
        return out;
    }
    std::optional<std::string> text_of(std::string_view file) const {
        if (overlay) {
            const auto found = overlay->find(std::string(file));
            return found == overlay->end() ? std::nullopt : std::optional(found->second);
        }
        auto read = os::fs::read(directory / os::fs::from_utf8(std::string(file)));
        return read ? std::optional(std::string(*read)) : std::nullopt;
    }
    // The schemas beside the worlds (`<name>.schema.xdef.json` or `.ts`, schema@1; always the directory's, a version's
    // too): a component one declares is checked against its table and its fields are typed properties. Kept by text.
    struct SchemaFile {
        std::string text;
        std::shared_ptr<const mlibs::schema::Schema> schema;
        std::vector<std::string> problems;
    };
    std::vector<std::shared_ptr<const mlibs::schema::Schema>> schemas(std::vector<std::string>* problems = nullptr) const {
        std::vector<std::string> names;
        std::error_code error;
        for (fs::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error)) {
            const std::string name = os::fs::utf8(entry->path().filename());
            if (name.ends_with(".schema.xdef.json") || name.ends_with(".schema.xdef.ts")) names.push_back(name);
        }
        std::ranges::sort(names);
        std::vector<std::shared_ptr<const mlibs::schema::Schema>> out;
        for (const std::string& name : names) {
            // A data module and its snapshot side by side: the snapshot is what it evaluates to.
            if (name.ends_with(".ts") && std::ranges::contains(names, name.substr(0, name.size() - 3) + ".json")) continue;
            auto read = os::fs::read(directory / os::fs::from_utf8(name));
            if (!read) continue;
            SchemaFile& kept = schema_files[name];
            if (kept.text != *read || (!kept.schema && kept.problems.empty())) {
                kept = {std::string(*read), nullptr, {}};
                std::optional<std::string> snapshot = kept.text;
                if (name.ends_with(".ts")) {
                    constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"schema", 1}};
                    auto data = mlibs::ts::evaluate_source(kept.text, name, {.modules = {{"mlibs/define", mlibs::ts::define_module(kinds)}}});
                    if (data) snapshot = data->snapshot();
                    else kept.problems.push_back(std::format("{}: {}", name, data.error().text())), snapshot.reset();
                }
                if (snapshot) {
                    auto schema = mlibs::schema::Schema::read(*snapshot, name);
                    if (schema) kept.schema = std::make_shared<const mlibs::schema::Schema>(std::move(*schema));
                    else
                        for (const std::string& problem : schema.error()) kept.problems.push_back(std::format("{}: {}", name, problem));
                }
            }
            if (kept.schema) out.push_back(kept.schema);
            if (problems) std::ranges::copy(kept.problems, std::back_inserter(*problems));
        }
        return out;
    }
    static const mlibs::schema::ComponentInfo* declared(std::span<const std::shared_ptr<const mlibs::schema::Schema>> schemas, std::string_view component) {
        for (const auto& schema : schemas)
            if (const auto* found = schema->find(component)) return found;
        return nullptr;
    }
    mutable std::map<std::string, SchemaFile> schema_files;

    // A document whose value is an entity another world instances (`$from`), not a world: no `settings` or `entities`.
    bool part(std::string_view file) const {
        const auto text = text_of(file);
        const auto snapshot = text ? snapshot_of(file, *text) : std::nullopt;
        if (!snapshot) return false;
        const auto read = mlibs::json::Document::parse(*snapshot, std::string(file));
        if (!read) return false;
        const auto value = read->root()["world"];
        return value.is_object() && value.size() > 0 && !value["settings"] && !value["entities"] && !value["$layers"] && !value["$from"];
    }
    std::optional<std::string> file_of(std::string_view world) const {
        for (const std::string& file : files())
            if (stem_of(file) == world) return file;
        return std::nullopt;
    }
    // A file's JSON: a data module's snapshot (its define call evaluated), a JSON text as it is.
    static std::optional<std::string> snapshot_of(std::string_view file, const std::string& text) {
        if (!file.ends_with(ts_suffix)) return text;
        constexpr std::array<mlibs::ts::DefinedKind, 2> kinds{mlibs::ts::DefinedKind{"world", 2}, mlibs::ts::DefinedKind{"system", 1}};
        auto data = mlibs::ts::evaluate_source(text, file, {.modules = {{"meng/define", mlibs::ts::define_module(kinds)}}});
        if (!data) return std::nullopt;
        return data->snapshot();
    }

    // ── a world composed and read ──
    struct Loaded {
        std::string file, text;
        std::optional<compose::Composed> composed;
        std::optional<WorldSpec> spec;
        std::vector<std::string> problems;
    };
    Loaded load(std::string_view world, const std::map<std::string, std::string>& drafts = {}) const {
        Loaded out;
        const auto file = file_of(world);
        if (!file) {
            out.problems.push_back(std::format("no world `{}` here (its file: {}{})", world, world, json_suffix));
            return out;
        }
        out.file = *file;
        const auto text_now = [&](std::string_view name) -> std::optional<std::string> {
            if (const auto drafted = drafts.find(std::string(name)); drafted != drafts.end()) return drafted->second;
            return text_of(name);
        };
        out.text = text_now(out.file).value_or("");
        auto composed = compose::Composed::of(out.file, {.read = [&](std::string_view name) -> std::optional<std::string> {
                                                             const auto text = text_now(name);
                                                             return text ? snapshot_of(name, *text) : std::nullopt;
                                                         }});
        if (!composed) {
            out.problems.push_back(composed.error());
            return out;
        }
        auto document = mlibs::json::Document::parse(composed->json(), out.file);
        if (!document) {
            out.problems.push_back(document.error().text());
            return out;
        }
        const auto format = document->root()["$format"].text();
        if (const auto problem = mlibs::xdef::format_problem(format, "world", 2)) {
            out.problems.push_back(std::format("{}: {}", out.file, *problem));
            return out;
        }
        auto spec = read_world(document->root()["world"]);
        if (!spec) {
            for (const std::string& problem : spec.error()) out.problems.push_back(std::format("{}: /world{}", out.file, problem.starts_with("/:") ? problem.substr(1) : problem));
            return out;
        }
        // Each component a schema declares, checked against its table: an entity's, and the world's own.
        std::vector<std::string> problems;
        const auto tables = schemas(&problems);
        const auto check = [&](const std::string& components, const std::string& at) {
            if (tables.empty() || components == "{}") return;
            const auto parsed = mlibs::json::Document::parse(components, out.file);
            if (!parsed) return;
            for (const auto& [name, value] : parsed->root().members()) {
                const auto* table = declared(tables, name);
                if (!table) continue;
                std::vector<std::byte> bytes(table->size);
                mlibs::schema::fill_defaults(*table, bytes);
                if (const auto problem = mlibs::schema::from_json(*table, value, bytes, std::format("{}/{}", at, name)))
                    problems.push_back(std::format("{}: {}: {}", out.file, problem->pointer, problem->text));
            }
        };
        for (std::size_t index = 0; index < spec->entities.size(); ++index) check(spec->entities[index].components, std::format("/world/entities/{}/components", index));
        check(spec->components, "/world/components");
        if (!problems.empty()) {
            out.problems = std::move(problems);
            return out;
        }
        out.composed = std::move(*composed);
        out.spec = std::move(*spec);
        return out;
    }
    std::expected<Loaded, std::string> loaded(std::string_view world, const std::map<std::string, std::string>& drafts = {}) const {
        Loaded out = load(world, drafts);
        if (!out.problems.empty()) {
            std::string joined;
            for (const std::string& problem : out.problems) joined += (joined.empty() ? "" : "; ") + problem;
            return std::unexpected(joined);
        }
        return out;
    }

    // ── runs: a world's future, kept by what it is composed of ──
    std::map<std::string, std::pair<std::uint64_t, Run>> runs;
    std::expected<Run, std::string> run_of(std::string_view world, const Loaded& loaded, std::uint64_t steps, std::optional<std::chrono::milliseconds> budget) {
        const std::uint64_t hash = mlibs::hash::fnv1a(std::string_view(loaded.composed->json()));
        auto& kept = runs[std::string(world)];
        const Run* before = nullptr;
        if (kept.first == hash) {
            if (kept.second.complete && kept.second.steps >= steps) return kept.second;
            if (!kept.second.complete) before = &kept.second;
        }
        auto made = run(*loaded.spec, steps, 1, budget, before);
        if (!made) return made;
        kept = {hash, *made};
        return made;
    }

    // ── writes ──
    // A draft of one world's file: each edit worked out on what the ones before it left.
    struct Draft {
        std::string world, file, text;
        std::vector<std::string> undos;
        std::vector<std::tuple<std::string, std::string, std::string, std::string>> changed;  // address, property, kind, value
    };
    std::expected<Draft, std::string> draft(std::string_view world) const {
        const auto file = file_of(world);
        if (!file) return std::unexpected(std::format("no world `{}` here", world));
        return Draft{std::string(world), *file, text_of(*file).value_or(""), {}, {}};
    }
    std::expected<Loaded, std::string> after(const Draft& draft) const { return loaded(draft.world, {{draft.file, draft.text}}); }

    // The index of an entity in the composed world, and where its object is written.
    struct Found {
        std::size_t index = 0;
        compose::Origin origin;
    };
    std::expected<Found, std::string> entity(const Loaded& world, std::string_view id) const {
        const auto& entities = world.spec->entities;
        const auto at = std::ranges::find(entities, id, &Entity::id);
        if (at == entities.end()) return std::unexpected(std::format("`{}` has no entity `{}`", stem_of(world.file), id));
        const std::size_t index = static_cast<std::size_t>(at - entities.begin());
        const auto origin = world.composed->origin(std::format("/entities/{}", index));
        if (!origin) return std::unexpected(std::format("entity `{}` has no place written", id));
        return Found{index, *origin};
    }

    // `value` (JSON; null: taken out) at `path` (words joined by `.`) of the object at `pointer` of the draft's text.
    // Whether it wrote the member's object too (its undo takes that object out).
    std::expected<bool, std::string> assign(Draft& draft, const std::string& pointer, std::string_view path, std::string_view value) const {
        std::string at = pointer;
        for (const auto word : std::views::split(path, '.')) at += "/" + escape(std::string_view(word.begin(), word.end()));
        const std::string written = in_text(draft.file, at);
        std::expected<std::string, std::string> changed = std::unexpected(std::string());
        bool made_parent = false;
        if (value == "null") {
            if (!source::value_at(draft.text, written)) return false;  // absent, and to be absent
            changed = source::remove(draft.text, written);
        } else {
            // A member of a nested object (`material.density`) whose object is not written yet: the object written.
            std::string parent = written.substr(0, written.rfind('/'));
            if (parent != in_text(draft.file, pointer) && !source::value_at(draft.text, parent)) {
                const std::string leaf = written.substr(written.rfind('/') + 1);
                changed = source::set(draft.text, parent, std::format("{{{}: {}}}", json_text(leaf), value));
                made_parent = true;
            } else {
                changed = source::set(draft.text, written, value);
            }
        }
        if (!changed) return std::unexpected(changed.error());
        draft.text = std::move(*changed);
        return made_parent;
    }

    // One edit into the draft: its undo and what it changed. `world.edit`'s parts and each single write go through here.
    std::expected<void, std::string> edit(Draft& draft, const mlibs::json::Node& request, std::string_view op) {
        const std::string node = request["node"].text().value_or("");
        const Address address = split(node);
        if (address.world != draft.world) return std::unexpected(std::format("`{}` is not of the world `{}`: one edit changes one world", node, draft.world));
        auto now = after(draft);
        if (!now) return std::unexpected(now.error());
        const std::string root_entities = in_text(draft.file, "/world/entities");
        if (op == "world.set") {
            const std::string property = request["property"].text().value_or("");
            const auto value = request["value"];
            if (property.empty() || !value) return std::unexpected(std::string("`world.set` names `property` and gives `value` (null: an optional one taken out)"));
            std::string pointer;  // the object written in the draft
            std::string before = "null";
            if (address.kind == "settings") {
                const auto origin = now->composed->origin("/settings");
                if (origin && origin->file == draft.file) pointer = origin->pointer;
                else pointer = "/world/settings";
                if (!source::value_at(draft.text, in_text(draft.file, pointer))) {
                    // The world's own text has no settings: written, with this one in it.
                    auto made = source::set(draft.text, in_text(draft.file, "/world/settings"), std::format("{{{}: {}}}", json_text(property), value.dump()));
                    if (!made) return std::unexpected(made.error());
                    draft.text = std::move(*made);
                    draft.undos.push_back(std::format(R"({{"op":"world.set","node":{},"property":{},"value":null}})", json_text(node), json_text(property)));
                    draft.changed.emplace_back(node, property, "set", value.dump());
                    return {};
                }
                std::string composed_pointer = "/settings";
                for (const auto word : std::views::split(property, '.')) composed_pointer += "/" + escape(std::string_view(word.begin(), word.end()));
                if (const auto was = mlibs::json::Document::parse(now->composed->json(), "now"); was && was->root()["world"].at(composed_pointer))
                    before = was->root()["world"].at(composed_pointer).dump();
            } else if (address.kind == "entity") {
                auto found = entity(*now, address.id);
                if (!found) return std::unexpected(found.error());
                std::string composed_pointer = std::format("/entities/{}", found->index);
                for (const auto word : std::views::split(property, '.')) composed_pointer += "/" + escape(std::string_view(word.begin(), word.end()));
                if (const auto was = mlibs::json::Document::parse(now->composed->json(), "now"); was && was->root()["world"].at(composed_pointer))
                    before = was->root()["world"].at(composed_pointer).dump();
                if (found->origin.file == draft.file) {
                    pointer = found->origin.pointer;  // the world's own object (an instance's members over what it takes)
                } else {
                    // Another document gives the whole entity: an override with its id in the world's own text.
                    std::string fields = std::format("{{\"id\": {}", json_text(address.id));
                    std::string nested = value.dump();
                    std::vector<std::string> words;
                    for (const auto word : std::views::split(property, '.')) words.emplace_back(word.begin(), word.end());
                    for (std::size_t index = words.size(); index-- > 1;) nested = std::format("{{{}: {}}}", json_text(words[index]), nested);
                    fields += std::format(", {}: {}}}", json_text(words.front()), nested);
                    const std::string overrides = in_text(draft.file, "/world/$override");
                    auto made = source::value_at(draft.text, overrides) ? source::insert(draft.text, overrides, std::numeric_limits<std::size_t>::max(), fields)
                                                                       : source::set(draft.text, in_text(draft.file, "/world/$override"), "[" + fields + "]");
                    if (!made) return std::unexpected(made.error());
                    draft.text = std::move(*made);
                    draft.undos.push_back(std::format(R"({{"op":"world.set","node":{},"property":{},"value":{}}})", json_text(node), json_text(property), before));
                    draft.changed.emplace_back(node, property, "set", value.dump());
                    return {};
                }
            } else {
                return std::unexpected(std::format("`{}` has no properties written by world.set: name `<world>/settings` or `<world>/entities/<id>`", node));
            }
            // What the world's own text has there (its snapshot's JSON): the undo puts that back, or takes it out.
            before = "null";
            if (const auto snapshot = snapshot_of(draft.file, draft.text)) {
                std::string at = pointer;
                for (const auto word : std::views::split(property, '.')) at += "/" + escape(std::string_view(word.begin(), word.end()));
                if (const auto read = mlibs::json::Document::parse(*snapshot, draft.file); read && read->root().at(at)) before = read->root().at(at).dump();
            }
            const std::string key = std::format("{}#{}/{}", draft.file, pointer, property);
            std::string written = value.dump();
            if (const auto kept = replaced.find(key); kept != replaced.end())
                if (const auto old = mlibs::json::Document::parse(kept->second, "kept"); old && old->root().dump() == written) written = kept->second;
            {
                std::string at = in_text(draft.file, pointer);
                for (const auto word : std::views::split(property, '.')) at += "/" + escape(std::string_view(word.begin(), word.end()));
                if (const auto was = source::value_at(draft.text, at)) replaced[key] = std::string(*was);
            }
            auto done = assign(draft, pointer, property, written);
            if (!done) return std::unexpected(done.error());
            // A member whose object it wrote: the undo takes the object out, as it was not there.
            const std::string undone = *done ? property.substr(0, property.rfind('.')) : property;
            draft.undos.push_back(std::format(R"({{"op":"world.set","node":{},"property":{},"value":{}}})", json_text(node), json_text(undone), *done ? std::string("null") : before));
            draft.changed.emplace_back(node, property, "set", value.dump());
            return {};
        }
        if (op == "world.add") {
            const auto given = request["entity"];
            if (!given.is_object()) return std::unexpected(std::string("`world.add` gives `entity`: an object with an `id`"));
            std::string wanted = given["id"].text().value_or("entity");
            std::string id = wanted;
            for (int counter = 2; std::ranges::find(now->spec->entities, id, &Entity::id) != now->spec->entities.end(); ++counter) id = std::format("{}-{}", wanted, counter);
            std::string text = given.dump();
            if (id != wanted || !given["id"]) text = source::set(text, "/id", json_text(id)).value_or(text);
            if (const auto kept = replaced.find(std::format("{}#entity:{}", draft.file, id)); kept != replaced.end())
                if (const auto old = mlibs::json::Document::parse(kept->second, "kept"); old && old->root().dump() == mlibs::json::Document::parse(text, "new")->root().dump())
                    text = kept->second;
            const auto own = source::value_at(draft.text, root_entities);
            std::expected<std::string, std::string> made = std::unexpected(std::string());
            if (!own) {
                made = source::set(draft.text, in_text(draft.file, "/world/entities"), "[" + text + "]");
            } else {
                const auto index = request["index"].integer();
                made = source::insert(draft.text, root_entities, index && *index >= 0 ? static_cast<std::size_t>(*index) : std::numeric_limits<std::size_t>::max(), text);
            }
            if (!made) return std::unexpected(made.error());
            draft.text = std::move(*made);
            const std::string added = std::format("{}/entities/{}", draft.world, id);
            draft.undos.push_back(std::format(R"({{"op":"world.remove","node":{}}})", json_text(added)));
            draft.changed.emplace_back(added, "", "added", "");
            return {};
        }
        if (op == "world.remove" || op == "world.move") {
            if (address.kind != "entity") return std::unexpected(std::format("`{}` names an entity: `<world>/entities/<id>`", node));
            auto found = entity(*now, address.id);
            if (!found) return std::unexpected(found.error());
            const bool own = found->origin.file == draft.file && found->origin.pointer.starts_with("/world/entities/");
            const std::string written = in_text(draft.file, found->origin.pointer);
            const auto own_index = [&]() -> std::size_t {
                std::size_t index = 0;
                const std::string last = found->origin.pointer.substr(found->origin.pointer.rfind('/') + 1);
                std::from_chars(last.data(), last.data() + last.size(), index);
                return index;
            }();
            if (op == "world.move") {
                if (!own) return std::unexpected(std::format("`{}` is given by {}: move it there, or among this world's own entities", address.id, found->origin.file));
                const auto index = request["index"].integer();
                if (!index || *index < 0) return std::unexpected(std::string("`world.move` gives `index`, 0 or more"));
                auto made = source::move(draft.text, written, root_entities, static_cast<std::size_t>(*index));
                if (!made) return std::unexpected(made.error());
                draft.text = std::move(*made);
                // Where it is now, and the index (as the array is before the undo's move) that puts it back.
                const std::size_t asked = static_cast<std::size_t>(*index);
                const std::size_t now_at = asked > own_index ? asked - 1 : asked;
                const std::size_t back = own_index < now_at ? own_index : own_index + 1;
                draft.undos.push_back(std::format(R"({{"op":"world.move","node":{},"index":{}}})", json_text(node), back));
                draft.changed.emplace_back(node, "", "moved", "");
                return {};
            }
            const auto composed = mlibs::json::Document::parse(now->composed->json(), "now");
            const std::string as_was = composed ? composed->root()["world"]["entities"][found->index].dump() : std::string("{}");
            std::expected<std::string, std::string> made = std::unexpected(std::string());
            if (own) {
                if (const auto text = source::value_at(draft.text, written)) replaced[std::format("{}#entity:{}", draft.file, address.id)] = std::string(*text);
                // The entity as this file writes it (an instance's `$from` kept), not as it composes.
                std::string own_json = as_was;
                if (const auto snapshot = snapshot_of(draft.file, draft.text))
                    if (const auto read = mlibs::json::Document::parse(*snapshot, draft.file); read && read->root().at(found->origin.pointer))
                        own_json = read->root().at(found->origin.pointer).dump();
                made = source::remove(draft.text, written);
                draft.undos.push_back(std::format(R"({{"op":"world.add","node":{},"entity":{},"index":{}}})", json_text(draft.world), own_json, own_index));
            } else {
                // Given by another document: taken out here by an entry `$remove` with its id.
                const std::string entry = std::format("{{\"id\": {}, \"$remove\": true}}", json_text(address.id));
                made = source::value_at(draft.text, root_entities) ? source::insert(draft.text, root_entities, std::numeric_limits<std::size_t>::max(), entry)
                                                                   : source::set(draft.text, in_text(draft.file, "/world/entities"), "[" + entry + "]");
                draft.undos.push_back(std::format(R"({{"op":"world.restore","node":{}}})", json_text(node)));
            }
            if (!made) return std::unexpected(made.error());
            draft.text = std::move(*made);
            draft.changed.emplace_back(node, "", "removed", "");
            return {};
        }
        return std::unexpected(std::format("`{}` is not one of world.set, world.add, world.remove, world.move", op));
    }

    // A draft kept: the world built first; what does not build is refused and nothing is written.
    std::expected<void, std::string> keep(const Draft& draft) {
        auto built_on = after(draft);
        if (!built_on) return std::unexpected(std::format("the change leaves the world unread: {}", built_on.error()));
        if (auto built = build(*built_on->spec); !built) return std::unexpected(std::format("the change leaves the world unbuilt: {}", built.error()));
        if (overlay) {
            (*overlay)[draft.file] = draft.text;
            return {};
        }
        if (auto written = os::fs::write_atomic(directory / os::fs::from_utf8(draft.file), draft.text); !written)
            return std::unexpected(std::format("{} not written", draft.file));
        return {};
    }
};

Worlds::Worlds(fs::path directory) : impl_(std::make_unique<Impl>()) { impl_->directory = std::move(directory); }
Worlds::Worlds(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Worlds::~Worlds() = default;

agent::Capabilities Worlds::capabilities() const noexcept { return {.observation = true, .control = true, .time = true, .provenance = true}; }

std::uint64_t Worlds::state_hash() const {
    std::string all;
    for (const std::string& file : impl_->files()) all += file + "\n" + impl_->text_of(file).value_or("") + "\n";
    return mlibs::hash::fnv1a(std::string_view(all));
}

std::expected<Behavior, std::vector<std::string>> Worlds::behavior(std::string_view name) {
    for (const std::string_view suffix : {std::string_view(".system.xdef.json"), std::string_view(".system.xdef.ts")}) {
        const std::string file = std::format("{}{}", name, suffix);
        std::optional<std::string> text;
        if (impl_->overlay) {
            if (const auto found = impl_->overlay->find(file); found != impl_->overlay->end()) text = found->second;
        } else if (auto read = mcpplibs::os::fs::read(impl_->directory / file)) {
            text = std::move(*read);
        }
        if (!text) continue;
        std::optional<std::string> json = *text;
        if (suffix.ends_with(".ts")) {
            constexpr std::array<mlibs::ts::DefinedKind, 2> kinds{mlibs::ts::DefinedKind{"world", 2}, mlibs::ts::DefinedKind{"system", 1}};
            auto data = mlibs::ts::evaluate_source(*text, file, {.modules = {{"meng/define", mlibs::ts::define_module(kinds)}}});
            if (!data) return std::unexpected(std::vector<std::string>{std::format("{}: {}", file, data.error().text())});
            json = data->snapshot();
        }
        auto document = mlibs::json::Document::parse(*json, file);
        if (!document) return std::unexpected(std::vector<std::string>{document.error().text()});
        if (const auto wrong = mlibs::xdef::format_problem(document->root()["$format"].text(), "system", 1)) return std::unexpected(std::vector<std::string>{std::format("{}: {}", file, *wrong)});
        auto read = read_behavior(document->root()["system"]);
        if (!read) {
            for (std::string& problem : read.error()) problem = std::format("{}: {}", file, problem);
            return std::unexpected(std::move(read.error()));
        }
        if (read->name != name) return std::unexpected(std::vector<std::string>{std::format("{}: its `name` is `{}`, not the file's `{}`", file, read->name, name)});
        return read;
    }
    return std::unexpected(std::vector<std::string>{std::format("no behaviour `{}` here (`{}.system.xdef.json` or `.ts`)", name, name)});
}

std::expected<WorldSpec, std::vector<std::string>> Worlds::world(std::string_view name) {
    auto loaded = impl_->load(name);
    if (!loaded.problems.empty()) return std::unexpected(loaded.problems);
    return *loaded.spec;
}

void Worlds::operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    Impl& impl = *impl_;
    const std::string node = request["node"].text().value_or("");
    const Address address = split(node);
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    if (operation == "world.check") {
        const auto loaded = impl.load(address.world);
        std::string out = std::format("{{\"world\":{}", json_text(address.world));
        if (!loaded.problems.empty()) {
            std::string problems;
            for (const std::string& problem : loaded.problems) problems += (problems.empty() ? "" : ",") + json_text(problem);
            answer.data(out + ",\"problems\":[" + problems + "]}");
            return answer.fail(openas::error_code::failed, std::format("`{}` does not read: {}", address.world, loaded.problems.front()));
        }
        auto built = build(*loaded.spec);
        if (!built) return answer.fail(openas::error_code::failed, std::format("`{}` does not build: {}", address.world, built.error()));
        answer.data(std::format("{},\"entities\":{},\"bodies\":{},\"characters\":{},\"hz\":{}}}", out, loaded.spec->entities.size(), built->bodies.size(),
                                built->characters.size(), loaded.spec->settings.hz));
        return answer.result();
    }
    if (operation == "world.get") {
        auto loaded = impl.loaded(address.world);
        if (!loaded) return answer.fail(openas::error_code::not_found, loaded.error());
        const auto document = mlibs::json::Document::parse(loaded->composed->json(), loaded->file);
        std::string pointer;
        if (address.kind == "entity") {
            auto found = impl.entity(*loaded, address.id);
            if (!found) return answer.fail(openas::error_code::not_found, found.error());
            pointer = std::format("/entities/{}", found->index);
        } else if (address.kind == "settings") {
            pointer = "/settings";
        }
        const auto value = document->root()["world"].at(pointer);
        // Each member with where it is written: its file, pointer, line and column, and how it came.
        std::string origins;
        for (const auto& [key, member] : value.members()) {
            const std::string at = pointer + "/" + escape(key);
            const auto origin = loaded->composed->origin(at);
            if (!origin) continue;
            std::string place;
            if (const auto text = impl.text_of(origin->file)) {
                if (const auto found = source::place(*text, in_text(origin->file, origin->pointer)))
                    place = std::format(R"(,"line":{},"column":{},"literal":{})", found->line, found->column, found->literal);
            }
            origins += std::format(R"({}{}:{{"file":{},"pointer":{},"how":{}{}}})", origins.empty() ? "" : ",", json_text(key), json_text(origin->file),
                                   json_text(origin->pointer), json_text(origin->how), place);
        }
        answer.data(std::format(R"({{"node":{},"value":{},"origins":{{{}}}}})", json_text(node), value.dump(), origins));
        return answer.result();
    }
    if (operation == "world.consequences" || operation == "world.why") {
        auto loaded = impl.loaded(address.world);
        if (!loaded) return answer.fail(openas::error_code::not_found, loaded.error());
        const WorldSpec& spec = *loaded->spec;
        const double until = request["until"].number().value_or(spec.settings.duration);
        if (!(until >= 0) || until > 3600) return wrong("`until` is seconds, 0 … 3600");
        const auto steps = static_cast<std::uint64_t>(std::llround(until * spec.settings.hz));
        const auto budget = request["budget"].integer();
        // Inputs (a playtest's actions, in the kernel's words): a run of its own, whole, kept by no one.
        auto inputs = read_inputs(request["inputs"]);
        if (!inputs) return answer.fail(openas::error_code::invalid_argument, inputs.error().front());
        auto ran = inputs->empty() ? impl.run_of(address.world, *loaded, steps, budget ? std::optional(std::chrono::milliseconds(std::max<std::int64_t>(*budget, 1))) : std::nullopt)
                                   : run(spec, steps, 1, std::nullopt, nullptr, *inputs);
        if (!ran) return answer.fail(openas::error_code::failed, ran.error());
        const auto mark_json = [](const Mark& mark) {
            return std::format(R"({{"step":{},"time":{},"kind":{},"one":{},"other":{},"speed":{},"point":[{},{},{}]}})", mark.step, static_cast<float>(mark.time),
                               json_text(mark.kind), json_text(mark.one), json_text(mark.other), static_cast<float>(mark.speed), static_cast<float>(mark.point[0]),
                               static_cast<float>(mark.point[1]), static_cast<float>(mark.point[2]));
        };
        if (operation == "world.why") {
            const auto mark = request["mark"].integer();
            if (!mark || *mark < 0 || static_cast<std::size_t>(*mark) >= ran->marks.size())
                return answer.fail(openas::error_code::not_found, std::format("`{}` has {} events: `mark` is one's index", address.world, ran->marks.size()));
            std::string because;
            for (const Mark& earlier : why(*ran, static_cast<std::size_t>(*mark))) because += (because.empty() ? "" : ",") + mark_json(earlier);
            answer.data(std::format(R"({{"world":{},"mark":{},"because":[{}]}})", json_text(address.world), mark_json(ran->marks[static_cast<std::size_t>(*mark)]), because));
            return answer.result();
        }
        std::string marks;
        const std::size_t shown = std::min<std::size_t>(ran->marks.size(), 200);
        for (std::size_t index = 0; index < shown; ++index) marks += (index ? "," : "") + mark_json(ran->marks[index]);
        std::string verdicts;
        const auto document = mlibs::json::Document::parse(loaded->composed->json(), loaded->file);
        auto expectations = read_expectations(document->root()["world"]);
        if (!expectations) return answer.fail(openas::error_code::invalid_argument, expectations.error().front());
        for (const Verdict& verdict : check(*ran, spec, *expectations))
            verdicts += std::format(R"({}{{"id":{},"held":{},"actual":{},"why":{}{}}})", verdicts.empty() ? "" : ",", json_text(verdict.id), verdict.held,
                                    json_text(verdict.actual), json_text(verdict.why), verdict.owner.empty() ? std::string() : std::format(R"(,"owner":{})", json_text(verdict.owner)));
        std::string difference;
        if (const auto against = request["against"]) {
            std::map<std::string, std::string> texts;
            for (const auto& [file, text] : against.members()) texts[file] = text.text().value_or("");
            auto other = version(texts);
            if (!other) return answer.fail(openas::error_code::invalid_argument, other.error());
            auto& versioned = static_cast<Worlds&>(**other);
            auto other_loaded = versioned.impl_->loaded(address.world);
            if (!other_loaded) return answer.fail(openas::error_code::invalid_argument, other_loaded.error());
            auto other_run = run(*other_loaded->spec, ran->steps, 1, std::nullopt, nullptr, *inputs);
            if (!other_run) return answer.fail(openas::error_code::failed, other_run.error());
            const Difference compared = compare(*ran, *other_run);
            std::string moved, only_before, only_after;
            for (const auto& [id, distance] : compared.moved) moved += std::format(R"({}{{"id":{},"by":{}}})", moved.empty() ? "" : ",", json_text(id), static_cast<float>(distance));
            for (const Mark& mark : compared.only_before) only_before += (only_before.empty() ? "" : ",") + mark_json(mark);
            for (const Mark& mark : compared.only_after) only_after += (only_after.empty() ? "" : ",") + mark_json(mark);
            difference = std::format(R"(,"difference":{{"parted":{},"moved":[{}],"only_before":[{}],"only_after":[{}]}})",
                                     compared.parted ? std::format("{}", *compared.parted) : std::string("null"), moved, only_before, only_after);
        }
        answer.data(std::format(R"({{"world":{},"steps":{},"complete":{},"marks":[{}],"more":{},"expectations":[{}]{}}})", json_text(address.world), ran->steps,
                                ran->complete, marks, ran->marks.size() - shown, verdicts, difference));
        return answer.result();
    }
    if (operation == "world.restore") {
        // An entry `$remove` of the world's own text taken out again (the undo of removing an entity another gives).
        auto draft = impl.draft(address.world);
        if (!draft) return answer.fail(openas::error_code::not_found, draft.error());
        const auto document = mlibs::json::Document::parse(mlibs::ts::source::value_at(draft->text, in_text(draft->file, "/world/entities")).value_or("[]"), "entities");
        std::optional<std::size_t> at;
        if (document)
            for (std::size_t index = 0; index < document->root().size(); ++index)
                if (document->root()[index]["id"].text() == address.id && document->root()[index]["$remove"].boolean().value_or(false)) at = index;
        if (!at) return answer.fail(openas::error_code::not_found, std::format("`{}` is not taken out by this world", address.id));
        auto made = source::remove(draft->text, std::format("{}/{}", in_text(draft->file, "/world/entities"), *at));
        if (!made) return answer.fail(openas::error_code::failed, made.error());
        draft->text = std::move(*made);
        if (auto kept = impl.keep(*draft); !kept) return answer.fail(openas::error_code::failed, kept.error());
        answer.changed(node, "", "added", "");
        answer.undo(std::format(R"({{"op":"world.remove","node":{}}})", json_text(node)));
        answer.data(std::format(R"({{"node":{}}})", json_text(node)));
        return answer.result();
    }
    if (operation == "world.set" || operation == "world.add" || operation == "world.remove" || operation == "world.move" || operation == "world.edit") {
        std::vector<std::pair<std::string, const mlibs::json::Node*>> parts;
        std::vector<mlibs::json::Node> edits;
        if (operation == "world.edit") {
            for (const auto& one : request["edits"].items()) edits.push_back(one);
            if (edits.empty()) return wrong("`world.edit` gives `edits`: the requests, in order, each as it would be sent alone");
        }
        const std::string world = operation == "world.edit" ? split(edits.front()["node"].text().value_or("")).world : address.world;
        auto draft = impl.draft(world);
        if (!draft) return answer.fail(openas::error_code::not_found, draft.error());
        if (operation == "world.edit") {
            for (const auto& one : edits) {
                const std::string op = one["op"].text().value_or("");
                if (auto done = impl.edit(*draft, one, op); !done) return wrong(std::format("{}: {}", op, done.error()));
            }
        } else {
            if (auto done = impl.edit(*draft, request.document->root(), operation); !done) return wrong(done.error());
        }
        if (auto kept = impl.keep(*draft); !kept) return answer.fail(openas::error_code::failed, kept.error());
        for (const auto& [changed_node, property, kind, value] : draft->changed) answer.changed(changed_node, property, kind, value);
        if (draft->undos.size() == 1) {
            answer.undo(draft->undos.front());
        } else {
            std::string reversed;
            for (auto undo = draft->undos.rbegin(); undo != draft->undos.rend(); ++undo) reversed += (reversed.empty() ? "" : ",") + *undo;
            answer.undo(std::format(R"({{"op":"world.edit","edits":[{}]}})", reversed));
        }
        answer.data(std::format(R"({{"world":{},"file":{},"edits":{}}})", json_text(world), json_text(draft->file), draft->changed.size()));
        return answer.result();
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the world's operations", operation));
}

// ── its design ───────────────────────────────────────────────────────────────

agent::Facets Worlds::facets() const noexcept {
    return {.sources = true, .operations = true, .structure = true, .properties = true, .time = true, .diff = true, .assets = true, .world = true};
}

std::expected<std::vector<agent::DesignAsset>, std::string> Worlds::assets() {
    std::vector<agent::DesignAsset> out;
    for (const std::string& file : impl_->files()) {
        if (impl_->part(file)) continue;
        const std::string world = stem_of(file);
        auto loaded = impl_->loaded(world);
        if (!loaded) continue;  // a world that does not read uses nothing yet
        for (const Entity& entity : loaded->spec->entities) {
            if (!entity.look) continue;
            auto found = std::ranges::find(out, entity.look->hash, &agent::DesignAsset::hash);
            if (found == out.end()) found = out.insert(out.end(), agent::DesignAsset{.id = entity.look->hash, .kind = entity.look->kind, .label = {}, .hash = entity.look->hash,
                                                                                      .origin = {}, .license = {}, .uses = {}, .used_by = {}});
            found->used_by.push_back(std::format("{}/entities/{}", world, entity.id));
        }
    }
    return out;
}

std::optional<agent::Design::Place> Worlds::place_of(const agent::Request& request) const {
    if (request.op != "world.set" && request.op != "world.remove" && request.op != "world.move") return std::nullopt;
    return Place{request["node"].text().value_or(""), request["property"].text().value_or(""), {}};
}

std::expected<std::vector<agent::DesignNode>, std::string> Worlds::children(std::string_view address) {
    std::vector<agent::DesignNode> out;
    if (address.empty()) {
        for (const std::string& file : impl_->files())
            out.push_back({stem_of(file), impl_->part(file) ? "part" : "world", stem_of(file), impl_->part(file) ? std::size_t{0} : std::size_t{2}});
        return out;
    }
    if (const auto file = impl_->file_of(address); file && impl_->part(*file)) return out;  // a part another world instances
    const Address split_address = split(address);
    auto loaded = impl_->loaded(split_address.world);
    if (!loaded) return std::unexpected(loaded.error());
    if (split_address.kind.empty()) {
        out.push_back({std::format("{}/settings", split_address.world), "settings", "settings", 0});
        out.push_back({std::format("{}/entities", split_address.world), "entities", "entities", loaded->spec->entities.size()});
        return out;
    }
    if (split_address.kind == "entities") {
        for (const Entity& entity : loaded->spec->entities)
            out.push_back({std::format("{}/entities/{}", split_address.world, entity.id), "entity", entity.label.empty() ? entity.id : entity.label, 0});
        return out;
    }
    if (split_address.kind == "settings") return out;
    if (split_address.kind == "entity" && std::ranges::find(loaded->spec->entities, split_address.id, &Entity::id) != loaded->spec->entities.end()) return out;
    return std::unexpected(std::format("no node `{}`", address));
}

std::vector<agent::NodeKind> Worlds::kinds() const {
    return {{"entity", "a body or a character of the world, by its id",
             R"({"op":"world.add","node":{"$parent":{}},"entity":{"id":"entity","shape":{"box":[0.5,0.5,0.5]}},"index":{"$index":{}}})",
             R"({"op":"world.remove","node":{"$address":{}}})", R"({"op":"world.move","node":{"$address":{}},"index":{"$index":{}}})"}};
}

std::expected<std::vector<agent::DesignProperty>, std::string> Worlds::properties(std::string_view address) {
    using agent::ValueType;
    const Address split_address = split(address);
    std::vector<agent::DesignProperty> out;
    if (const auto file = impl_->file_of(split_address.world); file && split_address.kind.empty() && impl_->part(*file)) return out;  // a part
    auto loaded = impl_->loaded(split_address.world);
    if (!loaded) return std::unexpected(loaded.error());
    if (split_address.kind == "settings") {
        const Settings& settings = loaded->spec->settings;
        out.push_back({.name = "hz", .type = ValueType::integer, .value = std::format("{}", settings.hz), .unit = "steps/s", .minimum = 1, .maximum = 1000,
                       .write = set_request(address, "hz")});
        out.push_back({.name = "gravity", .type = ValueType::vector, .value = vector_text(settings.gravity), .unit = "m/s²", .write = set_request(address, "gravity")});
        out.push_back({.name = "duration", .type = ValueType::duration, .value = std::format("{}", settings.duration), .unit = "s", .minimum = 0.001,
                       .write = set_request(address, "duration")});
        return out;
    }
    if (split_address.kind.empty() || split_address.kind == "entities") return out;  // a world and its list of entities: no values of their own
    if (split_address.kind != "entity") return std::unexpected(std::format("no node `{}`", address));
    const auto found = std::ranges::find(loaded->spec->entities, split_address.id, &Entity::id);
    if (found == loaded->spec->entities.end()) return std::unexpected(std::format("no node `{}`", address));
    const Entity& entity = *found;
    const auto document = mlibs::json::Document::parse(loaded->composed->json(), loaded->file);
    const auto written = document->root()["world"]["entities"][static_cast<std::size_t>(found - loaded->spec->entities.begin())];
    out.push_back({.name = "label", .type = ValueType::text, .value = json_text(entity.label), .optional = true, .write = set_request(address, "label")});
    if (entity.character) {
        out.push_back({.name = "character", .type = ValueType::json, .value = written["character"].dump(), .write = set_request(address, "character")});
    } else {
        out.push_back({.name = "body", .type = ValueType::choice, .value = json_text(name_of(entity.body)), .values = "moving fixed kinematic", .optional = true,
                       .write = set_request(address, "body")});
        out.push_back({.name = "shape", .type = ValueType::json, .value = written["shape"] ? written["shape"].dump() : std::string(R"({"box":[0.5,0.5,0.5]})"),
                       .optional = true, .write = set_request(address, "shape")});
    }
    out.push_back({.name = "at", .type = ValueType::vector, .value = vector_text(entity.at), .unit = "m", .optional = true, .write = set_request(address, "at")});
    out.push_back({.name = "turn", .type = ValueType::rotation, .value = vector_text(entity.turn), .optional = true, .write = set_request(address, "turn")});
    out.push_back({.name = "scale", .type = ValueType::vector, .value = vector_text(entity.scale), .optional = true, .write = set_request(address, "scale")});
    out.push_back({.name = "velocity", .type = ValueType::vector, .value = vector_text(entity.velocity), .unit = "m/s", .optional = true, .write = set_request(address, "velocity")});
    out.push_back({.name = "spin", .type = ValueType::vector, .value = vector_text(entity.spin), .unit = "rad/s", .optional = true, .write = set_request(address, "spin")});
    if (!entity.character) {
        out.push_back({.name = "material.density", .type = ValueType::number, .value = std::format("{}", entity.material.density), .unit = "kg/m³", .minimum = 1,
                       .maximum = 1e6, .optional = true, .write = set_request(address, "material.density")});
        out.push_back({.name = "material.friction", .type = ValueType::number, .value = std::format("{}", entity.material.friction), .minimum = 0, .maximum = 10,
                       .optional = true, .write = set_request(address, "material.friction")});
        out.push_back({.name = "material.restitution", .type = ValueType::number, .value = std::format("{}", entity.material.restitution), .minimum = 0, .maximum = 1,
                       .optional = true, .write = set_request(address, "material.restitution")});
    }
    out.push_back({.name = "components", .type = ValueType::json, .value = entity.components, .optional = true, .write = set_request(address, "components")});
    // A component a schema declares: each of its fields a typed property (`components.Health.current`), its unit and
    // range the table's, its value the written one or the default.
    if (const auto tables = impl_->schemas(); !tables.empty())
        if (const auto parsed = mlibs::json::Document::parse(entity.components, "components"))
            for (const auto& [name, value] : parsed->root().members()) {
                const auto* table = Impl::declared(tables, name);
                if (!table) continue;
                std::vector<std::byte> bytes(table->size);
                mlibs::schema::fill_defaults(*table, bytes);
                (void)mlibs::schema::from_json(*table, value, bytes);
                const auto whole = mlibs::json::Document::parse(mlibs::schema::to_json(*table, bytes), "component");
                for (const mlibs::schema::FieldInfo& field : table->fields) {
                    const std::string property = std::format("components.{}.{}", name, field.name);
                    agent::DesignProperty typed{.name = property, .value = whole ? whole->root()[field.name].dump() : std::string("null"), .unit = std::string(field.unit),
                                                .optional = true, .write = set_request(address, property)};
                    using mlibs::schema::Type;
                    switch (field.type) {
                        case Type::boolean: typed.type = ValueType::boolean; break;
                        case Type::f32:
                        case Type::f64: typed.type = ValueType::number; break;
                        case Type::vec2:
                        case Type::vec3:
                        case Type::vec4: typed.type = ValueType::vector; break;
                        case Type::quat: typed.type = ValueType::rotation; break;
                        case Type::choice:
                            typed.type = ValueType::choice;
                            for (const std::string_view word : field.choices) typed.values += std::format("{}{}", typed.values.empty() ? "" : " ", word);
                            break;
                        default: typed.type = ValueType::integer; break;
                    }
                    if (std::isfinite(field.minimum)) typed.minimum = field.minimum;
                    if (std::isfinite(field.maximum)) typed.maximum = field.maximum;
                    out.push_back(std::move(typed));
                }
            }
    out.push_back({.name = "behavior", .type = ValueType::text, .value = json_text(entity.behavior), .optional = true, .write = set_request(address, "behavior")});
    out.push_back({.name = "look", .type = ValueType::json, .value = written["look"] ? written["look"].dump() : std::string("null"), .optional = true,
                   .write = set_request(address, "look")});
    return out;
}

std::expected<agent::DesignTime, std::string> Worlds::time(std::string_view at) {
    if (at.empty()) {
        // The directory's own: as long as its longest world, at its finest rate.
        agent::DesignTime out{.duration = 0, .rate = 0, .markers = {}, .spans = {}};
        for (const std::string& file : impl_->files()) {
            if (impl_->part(file)) continue;
            const auto loaded = impl_->load(stem_of(file));
            if (!loaded.spec) continue;
            out.duration = std::max(out.duration, loaded.spec->settings.duration);
            out.rate = std::max(out.rate, static_cast<double>(loaded.spec->settings.hz));
        }
        if (out.rate == 0) out.rate = 60;
        return out;
    }
    const std::string world = split(at).world;
    auto loaded = impl_->loaded(world);
    if (!loaded) return std::unexpected(loaded.error());
    agent::DesignTime out{.duration = loaded->spec->settings.duration, .rate = static_cast<double>(loaded->spec->settings.hz), .markers = {}, .spans = {}};
    // Its events as markers: where each pair begins to touch (the consequences' marks), within a call's budget.
    const auto steps = static_cast<std::uint64_t>(std::llround(loaded->spec->settings.duration * loaded->spec->settings.hz));
    if (auto ran = impl_->run_of(world, *loaded, steps, std::chrono::milliseconds(40)))
        for (const Mark& mark : ran->marks)
            if (mark.kind == "touch") out.markers.push_back({std::format("{} touches {}", mark.one, mark.other), mark.time});
    return out;
}

std::expected<std::vector<agent::DesignPlacement>, std::string> Worlds::placements(std::string_view of, double time) {
    const Address split_address = split(of);
    auto loaded = impl_->loaded(split_address.world);
    if (!loaded) return std::unexpected(loaded.error());
    const WorldSpec& spec = *loaded->spec;
    if (!(time >= 0)) return std::unexpected(std::string("a moment is 0 seconds or later"));
    const auto steps = static_cast<std::uint64_t>(std::llround(time * spec.settings.hz));
    if (steps > static_cast<std::uint64_t>(std::max(spec.settings.duration, 120.0) * spec.settings.hz))
        return std::unexpected(std::format("{} s is past what a design looks at ({} s): set the world's `duration`", time, std::max(spec.settings.duration, 120.0)));
    auto built = build(spec);
    if (!built) return std::unexpected(built.error());
    for (std::uint64_t step = 0; step < steps; ++step) built->world.step();
    // A pose is in floats: each number as the float's shortest decimal.
    const auto shortest = [](double value) {
        const std::string text = std::format("{}", static_cast<float>(value));
        double out = value;
        std::from_chars(text.data(), text.data() + text.size(), out);
        return out;
    };
    std::vector<agent::DesignPlacement> out;
    for (const Entity& entity : spec.entities) {
        const auto [shape, size] = extent_of(entity);
        rigid3::Vec at{};
        rigid3::Turn turn{};
        if (entity.character) {
            const auto made = std::ranges::find(built->characters, entity.id, &std::pair<std::string, rigid3::CharacterId>::first);
            if (made == built->characters.end()) continue;
            const auto state = built->world.character(made->second);
            if (!state) continue;
            at = state->at;
        } else {
            const auto made = std::ranges::find(built->bodies, entity.id, &std::pair<std::string, rigid3::BodyId>::first);
            if (made == built->bodies.end()) continue;
            const auto pose = built->world.pose(made->second);
            if (!pose) continue;
            at = pose->at, turn = pose->turn;
        }
        out.push_back({.address = std::format("{}/entities/{}", split_address.world, entity.id),
                       .label = entity.label.empty() ? entity.id : entity.label,
                       .shape = shape,
                       .position = {shortest(at.x), shortest(at.y), shortest(at.z)},
                       .size = {shortest(size[0]), shortest(size[1]), shortest(size[2])},
                       .rotation = {shortest(turn.x), shortest(turn.y), shortest(turn.z), shortest(turn.w)},
                       .colour = std::nullopt,
                       .moves = "at",
                       .turns = "turn",
                       .sizes = "scale"});
    }
    return out;
}

std::expected<std::unique_ptr<agent::Design>, std::string> Worlds::version(const std::map<std::string, std::string>& texts) {
    auto impl = std::make_unique<Impl>();
    impl->directory = impl_->directory;
    impl->overlay = texts;
    for (const auto& [file, text] : texts) {
        if (stem_of(file).empty()) return std::unexpected(std::format("`{}` is no world file (`<name>.world.xdef.json` or `.ts`)", file));
        if (impl->part(file)) continue;
        if (const auto loaded = impl->load(stem_of(file)); !loaded.problems.empty()) return std::unexpected(loaded.problems.front());
    }
    return std::unique_ptr<agent::Design>(new Worlds(std::move(impl)));
}

// ── its sources ──────────────────────────────────────────────────────────────

std::map<std::string, std::string> Worlds::texts() {
    std::map<std::string, std::string> out;
    for (const std::string& file : impl_->files()) out[file] = impl_->text_of(file).value_or("");
    return out;
}

std::expected<std::string, std::string> Worlds::apply(const std::map<std::string, std::string>& texts, Reason reason) {
    (void)reason;
    if (impl_->overlay) {
        impl_->overlay = texts;
        return state();
    }
    for (const std::string& file : impl_->files())
        if (!texts.contains(file)) {
            std::error_code error;
            fs::remove(impl_->directory / os::fs::from_utf8(file), error);
        }
    for (const auto& [file, text] : texts) {
        if (stem_of(file).empty()) continue;
        if (auto written = os::fs::write_atomic(impl_->directory / os::fs::from_utf8(file), text); !written) return std::unexpected(std::format("{} not written", file));
    }
    return state();
}

std::string Worlds::state() {
    std::string out = "{\"worlds\":[";
    bool comma = false;
    for (const std::string& file : impl_->files()) {
        out += std::format("{}{}", comma ? "," : "", json_text(stem_of(file)));
        comma = true;
    }
    return out + std::format("],\"hash\":\"{:016x}\"}}", state_hash());
}

}  // namespace meng::dynamics::design
