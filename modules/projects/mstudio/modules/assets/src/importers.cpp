// mstudio.assets (assets.cppm): the importers built in, an image's picture, the descriptions as sources.
module mstudio.assets;

import std;
import meng.agent;
import mlibs.hash;
import mlibs.image;
import mlibs.json;
import mcpplibs.os;

namespace mstudio::assets {

namespace {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using meng::agent::json_text;

std::span<const std::uint8_t> bytes_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

std::uint32_t big16(std::string_view bytes, std::size_t at) {
    return at + 2 <= bytes.size() ? (static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[at])) << 8) | static_cast<std::uint8_t>(bytes[at + 1]) : 0;
}
std::uint32_t big32(std::string_view bytes, std::size_t at) { return at + 4 <= bytes.size() ? (big16(bytes, at) << 16) | big16(bytes, at + 2) : 0; }

// A name record's text: UTF-16 big-endian (Windows, Unicode) to UTF-8, or the bytes as they are (Macintosh Roman's
// ASCII half).
std::string name_text(std::string_view raw, bool wide) {
    if (!wide) return std::string(raw);
    std::string out;
    for (std::size_t at = 0; at + 1 < raw.size(); at += 2) {
        std::uint32_t point = big16(raw, at);
        if (point >= 0xd800 && point < 0xdc00 && at + 3 < raw.size()) {
            const std::uint32_t low = big16(raw, at + 2);
            if (low >= 0xdc00 && low < 0xe000) point = 0x10000 + ((point - 0xd800) << 10) + (low - 0xdc00), at += 2;
        }
        if (point < 0x80) out += static_cast<char>(point);
        else if (point < 0x800) out += static_cast<char>(0xc0 | (point >> 6)), out += static_cast<char>(0x80 | (point & 0x3f));
        else if (point < 0x10000)
            out += static_cast<char>(0xe0 | (point >> 12)), out += static_cast<char>(0x80 | ((point >> 6) & 0x3f)), out += static_cast<char>(0x80 | (point & 0x3f));
        else
            out += static_cast<char>(0xf0 | (point >> 18)), out += static_cast<char>(0x80 | ((point >> 12) & 0x3f)), out += static_cast<char>(0x80 | ((point >> 6) & 0x3f)),
                out += static_cast<char>(0x80 | (point & 0x3f));
    }
    return out;
}

// An OpenType font's names: its family, full name, licence text and the licence's address (the `name` table's 1, 4,
// 13 and 14), Windows' English names first. Error: not an OpenType font, or one whose tables do not read.
std::expected<std::map<int, std::string>, std::string> font_names(std::string_view bytes) {
    const std::uint32_t version = big32(bytes, 0);
    if (version != 0x00010000 && version != 0x4f54544f /* OTTO */ && version != 0x74727565 /* true */)
        return std::unexpected(std::string("not an OpenType font (its first four bytes are no sfnt version)"));
    const std::uint32_t tables = big16(bytes, 4);
    if (12 + static_cast<std::size_t>(tables) * 16 > bytes.size()) return std::unexpected(std::string("its table directory runs past its end"));
    std::size_t name_at = 0, name_length = 0;
    for (std::uint32_t index = 0; index < tables; ++index) {
        const std::size_t record = 12 + static_cast<std::size_t>(index) * 16;
        if (bytes.substr(record, 4) == "name") name_at = big32(bytes, record + 8), name_length = big32(bytes, record + 12);
    }
    if (name_at == 0 || name_at + name_length > bytes.size() || name_length < 6) return std::unexpected(std::string("it has no `name` table that reads"));
    const std::string_view table = bytes.substr(name_at, name_length);
    const std::uint32_t count = big16(table, 2), strings = big16(table, 4);
    std::map<int, std::pair<int, std::string>> best;  // id → (rank, text): Windows English 3, Windows any 2, Macintosh 1
    for (std::uint32_t index = 0; index < count; ++index) {
        const std::size_t record = 6 + static_cast<std::size_t>(index) * 12;
        if (record + 12 > table.size()) break;
        const std::uint32_t platform = big16(table, record), language = big16(table, record + 4), id = big16(table, record + 6);
        const std::uint32_t length = big16(table, record + 8), offset = big16(table, record + 10);
        if (id != 1 && id != 4 && id != 13 && id != 14) continue;
        if (strings + offset + length > table.size()) continue;
        const int rank = platform == 3 ? (language == 0x409 ? 3 : 2) : platform == 1 ? 1 : 0;
        if (rank == 0 || (best.contains(static_cast<int>(id)) && best[static_cast<int>(id)].first >= rank)) continue;
        best[static_cast<int>(id)] = {rank, name_text(table.substr(strings + offset, length), platform == 3)};
    }
    std::map<int, std::string> out;
    for (auto& [id, ranked] : best) out[id] = std::move(ranked.second);
    return out;
}

}  // namespace

namespace {

// The settings, checked for the kind of asset the bytes are: what is not a setting of it refused, naming what is. An
// image's `max_side`, if it has one.
std::expected<std::optional<int>, std::string> max_side_of(std::string_view settings, std::string_view kind) {
    auto parsed = mlibs::json::Document::parse(settings.empty() ? std::string_view("{}") : settings, "settings");
    if (!parsed || !parsed->root().is_object()) return std::unexpected(std::string("the settings are a JSON object"));
    const bool image = kind == "image";
    const auto side = [](const mlibs::json::Node& value, std::string_view where) -> std::expected<int, std::string> {
        const auto number = value.integer();
        if (!number || *number < 1 || *number > 16384) return std::unexpected(std::format("`{}` is a whole number of pixels, 1 … 16384", where));
        return static_cast<int>(*number);
    };
    std::optional<int> max_side;
    for (const auto& [key, value] : parsed->root().members()) {
        if (key == "max_side" && image) {
            auto read = side(value, "max_side");
            if (!read) return std::unexpected(read.error());
            max_side = *read;
        } else if (key == "platforms") {
            if (!value.is_object()) return std::unexpected(std::string("`platforms` is an object: a platform (desktop, web, mobile) and its settings"));
            for (const auto& [platform, chosen] : value.members()) {
                if (!std::ranges::contains(platforms, platform)) return std::unexpected(std::format("`platforms`: `{}` is not a platform (desktop, web, mobile)", platform));
                if (!chosen.is_object()) return std::unexpected(std::format("`platforms.{}` is an object", platform));
                for (const auto& [name, setting] : chosen.members()) {
                    if (image && name == "max_side") {
                        if (auto read = side(setting, std::format("platforms.{}.max_side", platform)); !read) return std::unexpected(read.error());
                    } else if (image && name == "format") {
                        if (setting.text() != "png" && setting.text() != "webp") return std::unexpected(std::format("`platforms.{}.format` is png or webp", platform));
                    } else {
                        return std::unexpected(std::format("`platforms.{}.{}` is not a setting of {} {} ({})", platform, name, image ? "an" : "a", kind,
                                                           image ? "it takes max_side and format" : "it takes none yet"));
                    }
                }
            }
        } else {
            return std::unexpected(std::format("`{}` is not a setting of {} {} (it takes {})", key, image ? "an" : "a", kind, image ? "max_side and platforms" : "platforms"));
        }
    }
    return max_side;
}

// The importers, the settings read where they change the content (an image's `max_side`).
std::expected<Imported, std::string> import_unchecked(std::string_view bytes, std::string_view settings, std::span<const Importer> more) {
    const bool png = bytes.starts_with("\x89PNG\r\n\x1a\n"), jpeg = bytes.starts_with("\xff\xd8\xff");
    const bool webp = bytes.size() > 12 && bytes.starts_with("RIFF") && bytes.substr(8, 4) == "WEBP";
    if (png || jpeg || webp) {
        // Decoded and written again: an image's bytes depend on its pixels alone, whatever wrote the file.
        auto image = mlibs::image::decode(bytes_of(bytes));
        if (!image) return std::unexpected(std::format("the image does not read: {}", image.error()));
        auto max_side = max_side_of(settings, "image");
        if (!max_side) return std::unexpected(std::format("settings: {}", max_side.error()));
        if (*max_side) *image = mlibs::image::reduced(mlibs::image::view(*image), **max_side);
        const mlibs::image::View view{.rgba = image->rgba.data(), .width = image->width, .height = image->height, .stride = image->width * 4, .alpha = image->alpha};
        auto encoded = mlibs::image::encode_png(view);
        if (!encoded) return std::unexpected(std::format("the image is not written as PNG: {}", encoded.error()));
        return Imported{.kind = "image", .format = "image/png", .bytes = std::string(encoded->begin(), encoded->end()),
                        .facts = std::format(R"({{"width":{},"height":{}}})", image->width, image->height), .importer = "mstudio.image@1"};
    }
    if (auto owned = import_owned(bytes)) return std::move(*owned);
    if (auto media = import_media(bytes)) return std::move(*media);
    std::string others;
    for (const Importer& importer : more) {
        if (auto read = importer.import(bytes)) return std::move(*read);
        others += ", " + importer.reads;
    }
    const std::uint32_t version = big32(bytes, 0);
    if (version != 0x00010000 && version != 0x4f54544f && version != 0x74727565)
        return std::unexpected(std::format("not a file imported here: an image (PNG, WebP, JPEG), an OpenType font (.otf, .ttf), an SVG drawing, a Lottie animation "
                                           "(.json), a glTF scene (.glb, .gltf), a sound (.wav){}; other sound files go through a conversion to WAV first", others));
    auto names = font_names(bytes);
    if (!names) return std::unexpected(std::format("the font does not read: {}", names.error()));
    const auto named = [&](int id) { return names->contains(id) ? names->at(id) : std::string(); };
    std::string license = named(13);
    if (license.size() > 300) license = license.substr(0, 300);
    return Imported{.kind = "font", .format = bytes.starts_with("OTTO") ? "font/otf" : "font/ttf", .bytes = std::string(bytes),
                    .facts = std::format(R"({{"family":{},"full_name":{},"license_text":{},"license_url":{}}})", json_text(named(1)), json_text(named(4)),
                                         json_text(license), json_text(named(14))),
                    .importer = "mstudio.font@1"};
}

}  // namespace

std::expected<Imported, std::string> import_bytes(std::string_view bytes, std::string_view settings, std::span<const Importer> more) {
    auto imported = import_unchecked(bytes, settings, more);
    if (!imported) return imported;
    if (auto checked = max_side_of(settings, imported->kind); !checked) return std::unexpected(std::format("settings: {}", checked.error()));
    return imported;
}

std::expected<meng::agent::Picture, std::string> Assets::preview(const meng::agent::PreviewAsk& ask) {
    const std::string_view id = ask.asset.empty() ? ask.at : ask.asset;
    const auto found = find(id);
    if (!found) return std::unexpected(std::format("no asset `{}` (ask `tree`)", id));
    if (!ask.format.empty() && ask.format != meng::agent::rgba8) return std::unexpected(std::format("a picture is {} here", meng::agent::rgba8));
    auto block = store().get(found->hash);
    if (!block) return std::unexpected(block.error());
    if (const auto importer = std::ranges::find(importers(), found->kind, &Importer::kind); importer != importers().end())
        return importer->picture(*block, ask.time, ask.scale > 0 ? ask.scale : 1);
    if (found->kind != "image") return owned_picture(*found, *block, ask.time, ask.scale > 0 ? ask.scale : 1);
    auto image = mlibs::image::decode_png(bytes_of(*block));
    if (!image) return std::unexpected(std::format("`{}`'s block does not read: {}", id, image.error()));
    return meng::agent::Picture{.format = std::string(meng::agent::rgba8), .width = static_cast<std::uint32_t>(image->width),
                                .height = static_cast<std::uint32_t>(image->height), .bytes = std::string(image->rgba.begin(), image->rgba.end())};
}

std::expected<std::vector<std::string>, std::string> Assets::at(std::string_view of, double x, double y, double time) {
    (void)time;  // an asset does not move
    const auto found = find(of);
    if (!found) return std::unexpected(std::format("no asset `{}` (ask `tree`)", of));
    auto facts = mlibs::json::Document::parse(found->facts, "facts");
    const double width = facts ? facts->root()["width"].number().value_or(0) : 0, height = facts ? facts->root()["height"].number().value_or(0) : 0;
    // An image is all its own: a pixel within it is the asset's.
    if (found->kind == "image" && x >= 0 && y >= 0 && x < width && y < height) return std::vector<std::string>{found->id};
    return std::vector<std::string>{};
}

std::map<std::string, std::string> Assets::texts() {
    std::map<std::string, std::string> out;
    for (const Description& one : list()) out.emplace(std::format("assets/{}.asset.xdef.json", one.id), write_description(one));
    return out;
}

std::map<std::string, std::string> Assets::files() {
    std::map<std::string, std::string> out;
    for (const Description& description : list())
        if (store().has(description.hash)) out.emplace(description.hash, description.hash);
    return out;
}
std::expected<std::string, std::string> Assets::file_bytes(std::string_view name) {
    if (!files().contains(std::string(name))) return std::unexpected(std::format("no asset's block is `{}`", name));
    return store().get(name);
}
std::expected<void, std::string> Assets::bring_file(std::string_view name, std::string_view bytes) {
    if (name != "sha256:" + mlibs::hash::sha256_hex(bytes)) return std::unexpected(std::format("`{}` is not the hash of the bytes given", name));
    if (auto kept = store().put(bytes); !kept) return std::unexpected(kept.error());
    return {};
}

std::expected<std::string, std::string> Assets::apply(const std::map<std::string, std::string>& texts, Reason reason) {
    (void)reason;
    // Each read first, its block in the store: nothing is written unless all are.
    std::map<std::string, Description> next;
    for (const auto& [path, text] : texts) {
        auto read = read_description(text);
        if (!read) return std::unexpected(std::format("{}: {}", path, read.error()));
        if (path != std::format("assets/{}.asset.xdef.json", read->id)) return std::unexpected(std::format("{} holds the asset `{}`", path, read->id));
        if (!store().has(read->hash))
            return std::unexpected(std::format("{}: the store has no block {} (collected: no retained history named it — asset.history.retention says what is kept; import the file again)", path, read->hash));
        next.emplace(read->id, std::move(*read));
    }
    std::string changed;
    const fs::path directory = project() / "assets";
    std::error_code error;
    fs::create_directories(directory, error);
    for (const Description& one : list())
        if (!next.contains(one.id)) {
            fs::remove(directory / std::format("{}.asset.xdef.json", one.id), error);
            changed += std::format("{}{{\"id\":{},\"kind\":\"remove\"}}", changed.empty() ? "" : ",", json_text(one.id));
        }
    for (const auto& [id, one] : next) {
        const fs::path file = directory / std::format("{}.asset.xdef.json", id);
        const std::string text = write_description(one);
        if (os::fs::read(file).value_or("") == text) continue;
        if (!os::fs::write_atomic(file, text)) return std::unexpected(std::format("{} not written", os::fs::utf8(file)));
        changed += std::format("{}{{\"id\":{},\"kind\":\"set\"}}", changed.empty() ? "" : ",", json_text(id));
    }
    return std::format(R"({{"assets":[{}]}})", changed);
}

std::string Assets::state() { return std::format("{:016x}", state_hash()); }

}  // namespace mstudio::assets
