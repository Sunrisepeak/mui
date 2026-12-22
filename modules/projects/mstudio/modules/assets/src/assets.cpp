// mstudio.assets (assets.cppm): descriptions, the store, the subject `asset`.
module mstudio.assets;

import std;
import openas;
import meng.agent;
import mlibs.hash;
import mlibs.image;
import mlibs.json;
import mcpplibs.os;

namespace mstudio::assets {

namespace {

// The history's operations, by the catalog's names (meng.agent's HistoryOperations runs them).
constexpr std::array<std::pair<std::string_view, std::string_view>, 7> history_operations{{{"asset.history", "history"},
                                                                                           {"asset.history.commit", "commit"},
                                                                                           {"asset.history.branch", "branch"},
                                                                                           {"asset.history.switch", "switch"},
                                                                                           {"asset.history.diff", "diff"},
                                                                                           {"asset.history.tag", "tag"},
                                                                                           {"asset.history.retention", "retention"}}};

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using meng::agent::json_text;

std::string compact(std::string_view json_text_in, std::string_view fallback = "{}") {
    auto parsed = mlibs::json::Document::parse(json_text_in, "json");
    return parsed ? parsed->root().dump() : std::string(fallback);
}

std::string strings_json(const std::vector<std::string>& items) {
    std::string out = "[";
    for (const std::string& item : items) out += std::format("{}{}", out.size() > 1 ? "," : "", json_text(item));
    return out + "]";
}

std::string read_text(const fs::path& file) { return os::fs::read(file).value_or(""); }

}  // namespace

bool valid_id(std::string_view id) noexcept {
    if (id.empty() || id.size() > 64) return false;
    return std::ranges::all_of(id, [](char at) { return std::isalnum(static_cast<unsigned char>(at)) || at == '-' || at == '_'; });
}

std::string write_description(const Description& description) {
    const Origin& origin = description.origin;
    std::string from = std::format(R"({{"by": {})", json_text(origin.by));
    if (origin.by == "import")
        from += std::format(R"(, "file": {}, "source_hash": {}, "importer": {}, "settings": {})", json_text(origin.file), json_text(origin.source_hash),
                            json_text(origin.importer), compact(origin.settings));
    if (origin.by == "generated")
        from += std::format(R"(, "agent": {}, "model": {}, "prompt": {}, "seed": {}, "request": {})", json_text(origin.agent), json_text(origin.model),
                            json_text(origin.prompt), origin.seed ? std::to_string(*origin.seed) : std::string("null"),
                            origin.request.empty() ? std::string("null") : compact(origin.request, "null"));
    from += "}";
    return std::format("{{\n  \"$format\": \"{}\",\n  \"asset\": {{\n"
                       "    \"id\": {},\n    \"kind\": {},\n    \"format\": {},\n    \"hash\": {},\n    \"bytes\": {},\n    \"label\": {},\n"
                       "    \"origin\": {},\n    \"license\": {},\n    \"author\": {},\n    \"rights\": {},\n    \"reviewed\": {},\n"
                       "    \"derived_from\": {},\n    \"facts\": {}\n  }}\n}}\n",
                       asset_format, json_text(description.id), json_text(description.kind), json_text(description.format), json_text(description.hash),
                       description.bytes, json_text(description.label), from, json_text(description.license), json_text(description.author),
                       json_text(description.rights), description.reviewed ? "true" : "false", strings_json(description.derived_from), compact(description.facts));
}

std::expected<Description, std::string> read_description(std::string_view text) {
    auto parsed = mlibs::json::Document::parse(text, "asset");
    if (!parsed) return std::unexpected(std::format("asset@1: {}", parsed.error().message));
    const auto root = parsed->root();
    if (root["$format"].text() != asset_format) return std::unexpected(std::format("/$format: `{}`, not asset@1", root["$format"].text().value_or("")));
    const auto asset = root["asset"];
    if (!asset.is_object()) return std::unexpected(std::string("/asset: an object"));
    Description out;
    out.id = asset["id"].text().value_or("");
    if (!valid_id(out.id)) return std::unexpected(std::format("/asset/id: `{}` is not an asset's id (1–64 of letters, digits, '-' and '_')", out.id));
    out.kind = asset["kind"].text().value_or("");
    out.format = asset["format"].text().value_or("");
    out.hash = asset["hash"].text().value_or("");
    if (!out.hash.starts_with("sha256:") || out.hash.size() != 7 + 64) return std::unexpected(std::string("/asset/hash: \"sha256:\" and 64 hexadecimal digits"));
    out.bytes = static_cast<std::uint64_t>(asset["bytes"].integer().value_or(0));
    out.label = asset["label"].text().value_or("");
    const auto origin = asset["origin"];
    out.origin.by = origin["by"].text().value_or("hand");
    if (out.origin.by != "hand" && out.origin.by != "import" && out.origin.by != "generated")
        return std::unexpected(std::format("/asset/origin/by: `{}`, not hand, import or generated", out.origin.by));
    out.origin.file = origin["file"].text().value_or("");
    out.origin.source_hash = origin["source_hash"].text().value_or("");
    out.origin.importer = origin["importer"].text().value_or("");
    out.origin.settings = origin["settings"] ? origin["settings"].dump() : std::string("{}");
    out.origin.agent = origin["agent"].text().value_or("");
    out.origin.model = origin["model"].text().value_or("");
    out.origin.prompt = origin["prompt"].text().value_or("");
    out.origin.request = origin["request"] && !origin["request"].is_null() ? origin["request"].dump() : std::string();
    if (const auto seed = origin["seed"].integer()) out.origin.seed = *seed;
    out.license = asset["license"].text().value_or("");
    out.author = asset["author"].text().value_or("");
    out.rights = asset["rights"].text().value_or("");
    out.reviewed = asset["reviewed"].boolean().value_or(false);
    for (const auto& item : asset["derived_from"].items()) out.derived_from.push_back(item.text().value_or(""));
    out.facts = asset["facts"] ? asset["facts"].dump() : std::string("{}");
    return out;
}

// ── the subject ──────────────────────────────────────────────────────────────

struct Assets::Impl {
    fs::path project;
    mlibs::delivery::Blocks store;
    // The descriptions' history, and its operations over the subject's sources (made with the subject).
    meng::agent::History history;
    std::unique_ptr<meng::agent::HistoryOperations> operations;
    std::vector<Importer> importers;
    explicit Impl(fs::path where) : project(std::move(where)), store(project / ".studio" / "blocks"), history(project / ".studio" / "history") {}

    // What an asset's working form is made into for a platform: a product outside the history, by the hash of all it is
    // made from — the deriver and its version, the block, the platform and its settings — so the same inputs are
    // made once.
    [[nodiscard]] std::expected<Derived, std::string> derive(const Description& asset, std::string_view platform) {
        constexpr std::string_view deriver = "mstudio.derive@1";
        if (!std::ranges::contains(platforms, platform)) return std::unexpected(std::format("`{}` is not a platform (desktop, web, mobile)", platform));
        auto settings = mlibs::json::Document::parse(asset.origin.settings.empty() ? std::string_view("{}") : std::string_view(asset.origin.settings), "settings");
        if (!settings) return std::unexpected(std::string("the asset's settings do not read"));
        const auto chosen = settings->root()["platforms"][platform];
        const std::string written = chosen.is_object() ? chosen.dump() : std::string("{}");
        Derived out{.platform = std::string(platform), .format = asset.format, .hash = asset.hash, .bytes = asset.bytes, .file = {}, .cached = true, .same = true};
        // An image is made into WebP on the Web (a format said otherwise) and halved to a size said; every other kind, and
        // a PNG at its size, serves as it is.
        if (asset.kind != "image") return out;
        const std::string format = chosen["format"].text().value_or(platform == "web" ? "webp" : "png");
        const auto max_side = chosen["max_side"].integer();
        if (format == "png" && !max_side) return out;
        const std::string key = mlibs::hash::sha256_hex(std::format("{}\n{}\n{}\n{}", deriver, asset.hash, platform, written));
        out.same = false;
        out.format = format == "webp" ? "image/webp" : "image/png";
        out.file = project / ".studio" / "derived" / key.substr(0, 2) / std::format("{}.{}", key, format);
        if (auto kept = os::fs::read(out.file)) {
            out.hash = "sha256:" + mlibs::hash::sha256_hex(*kept);
            out.bytes = kept->size();
            return out;
        }
        auto block = store.get(asset.hash);
        if (!block) return std::unexpected(block.error());
        auto image = mlibs::image::decode_png(std::span(reinterpret_cast<const std::uint8_t*>(block->data()), block->size()));
        if (!image) return std::unexpected(std::format("`{}`'s block does not read: {}", asset.id, image.error()));
        if (max_side) *image = mlibs::image::reduced(mlibs::image::view(*image), static_cast<int>(*max_side));
        auto made = format == "webp" ? mlibs::image::encode_webp(mlibs::image::view(*image), {.quality = 100, .lossless = true, .method = 6})
                                     : mlibs::image::encode_png(mlibs::image::view(*image));
        if (!made) return std::unexpected(std::format("`{}` is not made into {}: {}", asset.id, format, made.error()));
        const std::string_view bytes(reinterpret_cast<const char*>(made->data()), made->size());
        std::error_code error;
        fs::create_directories(out.file.parent_path(), error);
        if (!os::fs::write_atomic(out.file, bytes)) return std::unexpected(std::format("{} not written", os::fs::utf8(out.file)));
        out.hash = "sha256:" + mlibs::hash::sha256_hex(bytes);
        out.bytes = bytes.size();
        out.cached = false;
        return out;
    }

    [[nodiscard]] fs::path directory() const { return project / "assets"; }
    [[nodiscard]] fs::path file_of(std::string_view id) const { return directory() / std::format("{}.asset.xdef.json", id); }

    [[nodiscard]] std::vector<std::pair<std::string, std::string>> files() const {
        std::vector<std::pair<std::string, std::string>> out;
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(directory(), error)) {
            const std::string name = os::fs::utf8(entry.path().filename());
            if (!name.ends_with(".asset.xdef.json")) continue;
            out.emplace_back(name.substr(0, name.size() - std::string_view(".asset.xdef.json").size()), read_text(entry.path()));
        }
        std::ranges::sort(out);
        return out;
    }
    [[nodiscard]] std::optional<Description> find(std::string_view id) const {
        if (!valid_id(id)) return std::nullopt;
        const std::string text = read_text(file_of(id));
        if (text.empty()) return std::nullopt;
        auto read = read_description(text);
        return read ? std::optional<Description>(std::move(*read)) : std::nullopt;
    }
    std::expected<void, std::string> keep(const Description& description) {
        std::error_code error;
        fs::create_directories(directory(), error);
        if (!os::fs::write_atomic(file_of(description.id), write_description(description))) return std::unexpected(std::format("{} not written", description.id));
        return {};
    }
    // The blocks no retained history names (the plan 2026-12-21's AS5): those the descriptions now name, and those of
    // every commit the history's retention keeps, are kept — each description's block and the file it came from;
    // the rest are listed, and unless it is a dry run taken out, the collection one line of `.studio/collected.jsonl`.
    [[nodiscard]] std::expected<std::string, std::string> collect(const std::vector<Description>& now, bool dry_run, std::string_view by) {
        std::set<std::string> named;
        const auto name = [&](const Description& one) {
            named.insert(one.hash);
            if (!one.origin.source_hash.empty()) named.insert(one.origin.source_hash);
        };
        for (const Description& one : now) name(one);
        const double at = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        const std::vector<std::string> retained = history.retained(at);
        for (const std::string& commit : retained) {
            auto texts = history.texts_of(commit);
            if (!texts) return std::unexpected(std::format("commit {} does not read ({}): nothing is collected", commit, texts.error()));
            for (const auto& [path, text] : *texts) {
                if (!path.ends_with(".asset.xdef.json")) continue;
                auto read = read_description(text);
                if (!read) return std::unexpected(std::format("commit {}: {}: {}: nothing is collected", commit, path, read.error()));
                name(*read);
            }
        }
        std::string blocks;
        std::uint64_t bytes = 0;
        std::size_t count = 0;
        for (const auto& [hash, size] : store.blocks()) {
            if (named.contains(hash)) continue;
            if (!dry_run)
                if (auto dropped = store.drop(hash); !dropped) return std::unexpected(dropped.error());
            blocks += std::format("{}{}", blocks.empty() ? "" : ",", json_text(hash));
            bytes += size, ++count;
        }
        const std::string out = std::format(R"({{"dry_run":{},"blocks":[{}],"count":{},"bytes":{},"retained":{}}})", dry_run, blocks, count, bytes, retained.size());
        if (!dry_run && count > 0) {
            const fs::path log = project / ".studio" / "collected.jsonl";
            const std::string line = std::format(R"({{"at":{},"by":{},"blocks":[{}],"bytes":{},"retained":{}}})", at, json_text(by), blocks, bytes, retained.size()) + "\n";
            if (!os::fs::write_atomic(log, os::fs::read(log).value_or("") + line)) return std::unexpected(std::format("{} not written (the blocks are taken out)", os::fs::utf8(log)));
        }
        return out;
    }
};

Assets::Assets(fs::path project, std::vector<Importer> importers) : impl_(std::make_unique<Impl>(std::move(project))) {
    impl_->importers = std::move(importers);
    impl_->operations = std::make_unique<meng::agent::HistoryOperations>(
        impl_->history, *this, meng::agent::HistoryNames{.list = "asset.history", .commit = "asset.history.commit", .edit = "asset.put", .merge = "asset.history", .switch_to = "asset.history.switch"});
}
Assets::~Assets() = default;

std::span<const meng::agent::control::CatalogEntry> Assets::operations() const noexcept { return catalog::catalog; }
std::string_view Assets::listing() const noexcept { return catalog::listing; }
meng::agent::control::Guide Assets::guide() const noexcept { return catalog::guide; }
mlibs::delivery::Blocks& Assets::store() noexcept { return impl_->store; }
std::span<const Importer> Assets::importers() const noexcept { return impl_->importers; }
const fs::path& Assets::project() const noexcept { return impl_->project; }

std::uint64_t Assets::state_hash() const {
    std::string all;
    for (const auto& [id, text] : impl_->files()) all += id + '\n' + text;
    return mlibs::hash::fnv1a(all);
}

std::vector<Description> Assets::list() const {
    std::vector<Description> out;
    for (const auto& [id, text] : impl_->files())
        if (auto read = read_description(text)) out.push_back(std::move(*read));
    return out;
}

std::optional<Description> Assets::find(std::string_view id) const { return impl_->find(id); }

std::expected<Derived, std::string> Assets::derive(std::string_view id, std::string_view platform) {
    const auto found = impl_->find(id);
    if (!found) return std::unexpected(std::format("no asset `{}` in this project", id));
    return impl_->derive(*found, platform);
}

std::expected<std::string, std::string> Assets::load(const mlibs::delivery::AssetRef& reference, std::string_view platform) {
    if (const auto problem = mlibs::delivery::check(reference)) return std::unexpected(*problem);
    const auto all = list();
    const auto found = std::ranges::find_if(all, [&](const Description& one) { return one.hash == reference.hash && one.kind == reference.kind; });
    if (found == all.end()) return std::unexpected(std::format("the project has no {} {}", reference.kind, reference.hash));
    const auto made = impl_->derive(*found, platform);
    if (!made) return std::unexpected(made.error());
    if (made->same) return impl_->store.get(found->hash, true);
    auto read = os::fs::read(made->file);
    if (!read) return std::unexpected(std::format("{}'s {} form does not read", found->id, platform));
    return std::string(*read);
}

bool Assets::has(const mlibs::delivery::AssetRef& reference) const {
    if (mlibs::delivery::check(reference)) return false;
    const auto all = list();
    return impl_->store.has(reference.hash) &&
           std::ranges::any_of(all, [&](const Description& one) { return one.hash == reference.hash && one.kind == reference.kind; });
}

void Assets::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    Impl& impl = *impl_;
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    const std::string id = request["id"].text().value_or("");
    const auto missing = [&] {
        answer.fail(openas::error_code::not_found, std::format("no asset `{}` in this project", id), openas::exit_code::failed,
                    std::format("[{}]", meng::agent::way_out("the project's assets", R"({"op":"asset.list"})")));
    };
    if (operation == "asset.list") {
        std::string out = "{\"assets\":[";
        bool comma = false;
        for (const Description& one : list()) {
            out += std::format(R"({}{{"id":{},"kind":{},"hash":{},"source_hash":{},"license":{},"reviewed":{},"label":{}}})", comma ? "," : "", json_text(one.id),
                               json_text(one.kind), json_text(one.hash), one.origin.source_hash.empty() ? std::string("null") : json_text(one.origin.source_hash),
                               json_text(one.license), one.reviewed ? "true" : "false", json_text(one.label));
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (operation == "asset.get") {
        const auto found = impl.find(id);
        if (!found) return missing();
        answer.data(std::format(R"({{"description":{}}})", compact(write_description(*found))));
        return answer.result();
    }
    if (operation == "asset.import") {
        const std::string given = request["file"].text().value_or("");
        const std::string license = request["license"].text().value_or("");
        if (license.empty()) return wrong("`license`: its licence, an SPDX identifier (CC0-1.0, OFL-1.1, LicenseRef-…): every asset says what it may be used for");
        fs::path file = os::fs::from_utf8(given);
        if (file.is_relative()) file = impl.project / file;
        const auto bytes = os::fs::read(file);
        if (!bytes) return answer.fail(openas::error_code::not_found, std::format("`{}` does not read (a path is the project's, or whole)", given));
        const std::string settings = request["settings"] ? compact(request["settings"].dump()) : std::string("{}");
        auto imported = import_bytes(*bytes, settings, impl.importers);
        if (!imported) return wrong(std::format("`{}`: {}", given, imported.error()));
        std::string named = id.empty() ? os::fs::utf8(file.stem()) : id;
        if (!valid_id(named)) return wrong(std::format("`{}` is not an asset's id (1–64 of letters, digits, '-' and '_'): give `id`", named));
        auto hash = impl.store.put(imported->bytes);
        if (!hash) return answer.fail(openas::error_code::failed, hash.error());
        // The file as it came, kept too: its settings changed later, it is imported again from here.
        if (auto source = impl.store.put(*bytes); !source) return answer.fail(openas::error_code::failed, source.error());
        Description description{.id = named, .kind = imported->kind, .format = imported->format, .hash = *hash, .bytes = imported->bytes.size(), .label = {},
                                .origin = {}, .license = license, .author = request["author"].text().value_or(""), .rights = {}, .reviewed = false,
                                .derived_from = {}, .facts = imported->facts};
        description.origin = {.by = "import", .file = os::fs::utf8(file.filename()), .source_hash = "sha256:" + mlibs::hash::sha256_hex(*bytes),
                              .importer = imported->importer, .settings = settings, .agent = {}, .model = {}, .prompt = {}, .request = {}, .seed = {}};
        // A generator's output: where it came from is the generator's model, prompt, seed and request, and who asked.
        if (const auto generated = request["generated"]) {
            if (!generated.is_object()) return wrong("`generated`: {model, prompt, seed, request} — what made it");
            for (const auto& [key, value] : generated.members())
                if (key != "model" && key != "prompt" && key != "seed" && key != "request")
                    return wrong(std::format("`generated` has no `{}` (it has model, prompt, seed, request)", key));
            if ((generated["model"] && !generated["model"].is_string()) || (generated["prompt"] && !generated["prompt"].is_string()) ||
                (generated["seed"] && !generated["seed"].integer()))
                return wrong("`generated`: `model` and `prompt` are words, `seed` a whole number");
            description.origin = {.by = "generated", .file = {}, .source_hash = {}, .importer = {}, .settings = {},
                                  .agent = request.actor.kind == openas::Kind::agent ? openas::format(request.actor) : std::string(),
                                  .model = std::string(generated["model"].text().value_or("")), .prompt = std::string(generated["prompt"].text().value_or("")),
                                  .request = generated["request"] ? generated["request"].dump() : std::string(), .seed = generated["seed"].integer()};
        }
        if (const auto there = impl.find(named)) {
            // The same import again: the same asset, nothing changed. Another under its id: said, with the ways on.
            if (write_description(*there) == write_description(description)) {
                answer.data(std::format(R"({{"id":{},"hash":{},"unchanged":true}})", json_text(named), json_text(description.hash)));
                return answer.result();
            }
            return answer.fail(openas::error_code::refused, std::format("an asset `{}` is here already, with other content or another origin", named),
                               openas::exit_code::failed,
                               std::format("[{},{}]", meng::agent::way_out("the one here", std::format(R"({{"op":"asset.get","id":{}}})", json_text(named))),
                                           meng::agent::way_out("import it under another id", std::format(R"({{"op":"asset.import","file":{},"license":{},"id":"{}-2"}})",
                                                                                                          json_text(given), json_text(license), named))));
        }
        if (auto kept = impl.keep(description); !kept) return answer.fail(openas::error_code::failed, kept.error());
        const std::string undo = std::format(R"({{"op":"asset.remove","id":{}}})", json_text(named));
        answer.changed(named, "", "insert");
        answer.undo(undo);
        answer.data(std::format(R"({{"id":{},"hash":{},"kind":{},"description":{},"undo":{}}})", json_text(named), json_text(description.hash), json_text(description.kind),
                                compact(write_description(description)), undo));
        return answer.result();
    }
    if (operation == "asset.settings") {
        auto found = impl.find(id);
        if (!found) return missing();
        if (found->origin.by != "import") return wrong(std::format("`{}` was not imported: only an import has settings", id));
        if (!request["settings"].is_object()) return wrong("`settings`: an object — an image's `max_side`, and `platforms`, each platform's `max_side` and `format`");
        const std::string settings = compact(request["settings"].dump());
        auto source = impl.store.get(found->origin.source_hash);
        if (!source)
            return answer.fail(openas::error_code::not_found, std::format("the file `{}` was imported from is not kept here: import it again with these settings", id),
                               openas::exit_code::failed,
                               std::format("[{}]", meng::agent::way_out("import it again", std::format(R"({{"op":"asset.import","file":{},"license":{},"id":{},"settings":{}}})",
                                                                                                        json_text(found->origin.file), json_text(found->license),
                                                                                                        json_text(id), settings))));
        auto imported = import_bytes(*source, settings, impl.importers);
        if (!imported) return wrong(std::format("`{}`: {}", id, imported.error()));
        auto hash = impl.store.put(imported->bytes);
        if (!hash) return answer.fail(openas::error_code::failed, hash.error());
        const std::string before = compact(found->origin.settings);
        found->hash = *hash;
        found->bytes = imported->bytes.size();
        found->format = imported->format;
        found->facts = imported->facts;
        found->origin.importer = imported->importer;
        found->origin.settings = settings;
        if (auto kept = impl.keep(*found); !kept) return answer.fail(openas::error_code::failed, kept.error());
        const std::string undo = std::format(R"({{"op":"asset.settings","id":{},"settings":{}}})", json_text(id), before);
        answer.changed(id, "settings", "set", settings);
        answer.undo(undo);
        answer.data(std::format(R"({{"id":{},"settings":{},"hash":{},"facts":{},"undo":{}}})", json_text(id), settings, json_text(*hash), compact(found->facts), undo));
        return answer.result();
    }
    if (operation == "asset.derive") {
        const auto found = impl.find(id);
        if (!found) return missing();
        const std::string platform = request["platform"].text().value_or("");
        auto derived = impl.derive(*found, platform);
        if (!derived) return wrong(std::format("`{}` for `{}`: {}", id, platform, derived.error()));
        std::error_code error;
        const std::string file = derived->same ? std::string("null") : json_text(os::fs::generic_utf8(fs::relative(derived->file, impl.project, error)));
        answer.data(std::format(R"({{"id":{},"platform":{},"format":{},"hash":{},"bytes":{},"file":{},"same":{},"cached":{}}})", json_text(id), json_text(platform),
                                json_text(derived->format), json_text(derived->hash), derived->bytes, file, derived->same, derived->cached));
        return answer.result();
    }
    if (operation == "asset.set" || operation == "asset.review") {
        auto found = impl.find(id);
        if (!found) return missing();
        const bool review = operation == "asset.review";
        if (review && request.actor.kind != openas::Kind::person)
            return answer.fail(openas::error_code::refused, "a review is a person's: an agent's or a generator's work is looked at by a person (the design's §15.2)");
        const std::string property = review ? std::string("reviewed") : request["property"].text().value_or("");
        std::string* field = property == "license" ? &found->license : property == "author" ? &found->author : property == "rights" ? &found->rights
                             : property == "label"  ? &found->label   : nullptr;
        std::string before, value;
        if (review) {
            before = found->reviewed ? "true" : "false";
            found->reviewed = request["reviewed"].boolean().value_or(true);
            value = found->reviewed ? "true" : "false";
        } else {
            if (!field) return wrong("`property` is license, author, rights or label");
            if (property == "license" && request["value"].text().value_or("").empty()) return wrong("an asset's licence is never empty");
            before = json_text(*field);
            *field = request["value"].text().value_or("");
            value = json_text(*field);
        }
        if (auto kept = impl.keep(*found); !kept) return answer.fail(openas::error_code::failed, kept.error());
        const std::string undo = review ? std::format(R"({{"op":"asset.review","id":{},"reviewed":{}}})", json_text(id), before)
                                        : std::format(R"({{"op":"asset.set","id":{},"property":{},"value":{}}})", json_text(id), json_text(property), before);
        answer.changed(id, property, "set", value);
        answer.undo(undo);
        answer.data(std::format(R"({{"id":{},"property":{},"value":{},"undo":{}}})", json_text(id), json_text(property), value, undo));
        return answer.result();
    }
    if (operation == "asset.remove") {
        const auto found = impl.find(id);
        if (!found) return missing();
        std::error_code error;
        fs::remove(impl.file_of(id), error);
        if (error) return answer.fail(openas::error_code::failed, std::format("`{}` was not taken out: {}", id, error.message()));
        const std::string undo = std::format(R"({{"op":"asset.put","description":{}}})", compact(write_description(*found)));
        answer.changed(id, "", "remove");
        answer.undo(undo);
        answer.data(std::format(R"({{"id":{},"kept":{},"undo":{}}})", json_text(id), json_text(found->hash), undo));
        return answer.result();
    }
    if (operation == "asset.put") {
        auto read = read_description(request["description"].dump());
        if (!read) return wrong(read.error());
        if (!impl.store.has(read->hash)) return answer.fail(openas::error_code::not_found, std::format("the store has no block {}: import the file again", read->hash));
        if (impl.find(read->id)) return answer.fail(openas::error_code::refused, std::format("an asset `{}` is here already", read->id));
        if (auto kept = impl.keep(*read); !kept) return answer.fail(openas::error_code::failed, kept.error());
        const std::string undo = std::format(R"({{"op":"asset.remove","id":{}}})", json_text(read->id));
        answer.changed(read->id, "", "insert");
        answer.undo(undo);
        answer.data(std::format(R"({{"id":{},"undo":{}}})", json_text(read->id), undo));
        return answer.result();
    }
    if (operation == "asset.references") {
        if (!impl.find(id)) return missing();
        // The project's texts that name it as a value: "<id>" in a document, a layout, a theme.
        const std::string quoted = std::format("\"{}\"", id);
        std::string out = "{\"references\":[";
        bool comma = false;
        std::error_code error;
        for (auto entry = fs::recursive_directory_iterator(impl.project, fs::directory_options::skip_permission_denied, error); entry != fs::recursive_directory_iterator();
             entry.increment(error)) {
            if (error) break;
            const std::string name = os::fs::utf8(entry->path().filename());
            if (entry->is_directory() && (name.starts_with(".") || entry->path() == impl.directory())) {
                entry.disable_recursion_pending();
                continue;
            }
            if (!entry->is_regular_file() || entry->file_size(error) > 4 * 1024 * 1024) continue;
            if (!name.ends_with(".json") && !name.ends_with(".ts") && !name.ends_with(".md") && !name.ends_with(".toml")) continue;
            const std::string text = read_text(entry->path());
            std::size_t line = 1, at = 0;
            for (std::size_t found = text.find(quoted); found != std::string::npos; found = text.find(quoted, found + 1)) {
                line += static_cast<std::size_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(at), text.begin() + static_cast<std::ptrdiff_t>(found), '\n'));
                at = found;
                out += std::format(R"({}{{"file":{},"line":{}}})", comma ? "," : "", json_text(os::fs::generic_utf8(fs::relative(entry->path(), impl.project, error))), line);
                comma = true;
            }
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (operation == "asset.collect") {
        auto collected = impl.collect(list(), request["dry_run"].boolean().value_or(false), openas::format(request.actor));
        if (!collected) return answer.fail(openas::error_code::failed, collected.error());
        answer.data(*collected);
        return answer.result();
    }
    if (const auto named = std::ranges::find(history_operations, operation, &std::pair<std::string_view, std::string_view>::first); named != history_operations.end()) {
        const auto before = list();
        std::string retention_before = meng::agent::write_retention(impl.history.retention());
        while (retention_before.ends_with('\n')) retention_before.pop_back();
        auto done = impl.operations->run(named->second, request.document->root(), openas::format(request.actor));
        if (!done) {
            const std::string_view code = impl.operations->refused_as.empty() ? std::string_view(openas::error_code::failed) : impl.operations->refused_as;
            return answer.fail(code, done.error(), openas::exit_code::failed,
                               impl.operations->refused_next.empty() ? std::format("[{}]", meng::agent::way_out("the history as it is", R"({"op":"asset.history"})"))
                                                                     : impl.operations->refused_next);
        }
        // A switch, a revert or a merge puts other descriptions in: each asset that differs is a change.
        if (!impl.operations->undo.empty()) {
            const auto after = list();
            for (const Description& was : before)
                if (const auto now = std::ranges::find(after, was.id, &Description::id); now == after.end()) answer.changed(was.id, "", "remove");
                else if (write_description(*now) != write_description(was)) answer.changed(was.id, "", "set");
            for (const Description& now : after)
                if (std::ranges::find(before, now.id, &Description::id) == before.end()) answer.changed(now.id, "", "insert");
            answer.undo(impl.operations->undo);
        }
        // A policy written is a change of the assets as a whole (no node's), undone by the policy before.
        if (named->second == "retention" && request["keep"] && !request["keep"].is_null()) {
            answer.changed("", "retention", "set", request["keep"].dump());
            answer.undo(std::format(R"({{"op":"asset.history.retention","keep":{}}})", mlibs::json::Document::parse(retention_before, "retention")->root()["keep"].dump()));
        }
        answer.data(*done);
        return answer.result();
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the assets' operations", operation));
}

std::optional<meng::agent::Design::Place> Assets::place_of(const meng::agent::Request& request) const {
    const std::string id = request["id"].text().value_or("");
    if (id.empty() || request.op == "asset.list" || request.op == "asset.get" || request.op == "asset.references" || request.op == "asset.derive") return std::nullopt;
    const std::string property = request.op == "asset.review" ? std::string("reviewed") : request.op == "asset.settings" ? std::string("settings") : request["property"].text().value_or("");
    return Place{.address = id, .property = property};
}

std::expected<std::vector<meng::agent::DesignNode>, std::string> Assets::children(std::string_view address) {
    if (!address.empty()) {
        if (impl_->find(address)) return std::vector<meng::agent::DesignNode>{};
        return std::unexpected(std::format("no asset `{}` (ask `tree`)", address));
    }
    std::vector<meng::agent::DesignNode> out;
    for (const Description& one : list()) out.push_back({.address = one.id, .kind = one.kind, .label = one.label.empty() ? one.id : one.label, .children = 0});
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> Assets::properties(std::string_view address) {
    const auto found = impl_->find(address);
    if (!found) return std::unexpected(std::format("no asset `{}` (ask `tree`)", address));
    using meng::agent::ValueType;
    auto parsed = mlibs::json::Document::parse(write_description(*found), "asset");
    const std::string origin = parsed ? parsed->root()["asset"]["origin"].dump() : std::string("{}");
    const auto set = [&](std::string_view property) {
        return std::format(R"({{"op":"asset.set","id":{},"property":"{}","value":{{"$value":{{}}}}}})", json_text(found->id), property);
    };
    return std::vector<meng::agent::DesignProperty>{
        {.name = "label", .type = ValueType::text, .value = json_text(found->label), .write = set("label")},
        {.name = "kind", .type = ValueType::text, .value = json_text(found->kind)},
        {.name = "format", .type = ValueType::text, .value = json_text(found->format)},
        {.name = "hash", .type = ValueType::text, .value = json_text(found->hash)},
        {.name = "bytes", .type = ValueType::integer, .value = std::to_string(found->bytes), .unit = "B"},
        {.name = "license", .type = ValueType::text, .value = json_text(found->license), .write = set("license")},
        {.name = "author", .type = ValueType::text, .value = json_text(found->author), .write = set("author")},
        {.name = "rights", .type = ValueType::text, .value = json_text(found->rights), .write = set("rights")},
        {.name = "reviewed", .type = ValueType::boolean, .value = found->reviewed ? "true" : "false",
         .write = std::format(R"({{"op":"asset.review","id":{},"reviewed":{{"$value":{{}}}}}})", json_text(found->id))},
        {.name = "origin", .type = ValueType::json, .value = origin},
        {.name = "settings",
         .type = ValueType::json,
         .value = compact(found->origin.settings),
         .write = found->origin.by == "import" ? std::format(R"({{"op":"asset.settings","id":{},"settings":{{"$value":{{}}}}}})", json_text(found->id)) : std::string()},
        {.name = "facts", .type = ValueType::json, .value = compact(found->facts)},
    };
}

std::vector<std::string> Assets::formats() const { return {std::string(meng::agent::rgba8)}; }

std::expected<meng::agent::DesignTime, std::string> Assets::time(std::string_view at) {
    // The project's: as long as its longest sound or video.
    if (at.empty()) {
        meng::agent::DesignTime whole{.duration = 0, .rate = 60, .markers = {}, .spans = {}};
        for (const Description& one : list())
            if (auto timed = media_time(one)) whole.duration = std::max(whole.duration, timed->duration);
        return whole;
    }
    const auto found = impl_->find(at);
    if (!found) return std::unexpected(std::format("no asset `{}` (ask `tree`)", at));
    return media_time(*found);
}

std::expected<std::vector<meng::agent::DesignAsset>, std::string> Assets::assets() {
    const std::vector<Description> all = list();
    std::vector<meng::agent::DesignAsset> out;
    for (const Description& one : all) {
        const Origin& origin = one.origin;
        const std::string from = origin.by == "import"      ? std::format("imported from {} by {}", origin.file, origin.importer)
                                 : origin.by == "generated" ? std::format("generated by {}{}", origin.agent, origin.model.empty() ? std::string() : " with " + origin.model)
                                                            : std::string("made by hand");
        meng::agent::DesignAsset asset{.id = one.id, .kind = one.kind, .label = one.label.empty() ? one.id : one.label, .hash = one.hash, .origin = from,
                                       .license = one.license, .uses = one.derived_from, .used_by = {}};
        for (const Description& other : all)
            if (std::ranges::contains(other.derived_from, one.id)) asset.used_by.push_back(other.id);
        out.push_back(std::move(asset));
    }
    return out;
}

// The rest — the importers, the preview and the sources — in importers.cpp.

}  // namespace mstudio::assets
