// mstudio.assets: the formats others own, dispatched (the plan 2026-12-21's AS1; the design 2026-12-20 §15.4). An SVG
// drawing is read by mlibs.svg and mapped by hanim.svg, a Lottie animation read by mlibs.lottie and mapped by
// hanim.lottie, a glTF scene read by mrender.asset. Each is kept in its working form — the drawing's text with its
// line ends made one, the animation as mlibs.lottie writes it, the scene's own bytes — so the same content is the same
// block however the file was saved; what the mapping did not take is listed in the asset's facts with where it is. Their
// pictures are drawn by the same owners.
module mstudio.assets;

import std;
import meng.agent;
import mlibs.json;
import hanim.svg;
import hanim.lottie;
import mrender.asset;
import mrender.raster;

namespace mstudio::assets {

namespace {

using meng::agent::json_text;

// What a refusal list says in facts: the first twenty, and how many there were.
constexpr std::size_t refusals_listed = 20;

std::string_view without_bom(std::string_view text) { return text.starts_with("\xef\xbb\xbf") ? text.substr(3) : text; }

std::string_view trimmed_front(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n')) text.remove_prefix(1);
    return text;
}

// A drawing's text in one form: no byte-order mark, every line ended by '\n'.
std::string drawing_text(std::string_view bytes) {
    const std::string_view text = without_bom(bytes);
    std::string out;
    out.reserve(text.size());
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] == '\r') {
            out += '\n';
            if (at + 1 < text.size() && text[at + 1] == '\n') ++at;
            continue;
        }
        out += text[at];
    }
    return out;
}

bool looks_like_svg(std::string_view bytes) {
    const std::string_view text = trimmed_front(without_bom(bytes));
    return text.starts_with('<') && text.substr(0, 4096).contains("<svg");
}

std::string number(double value) { return std::isfinite(value) ? std::format("{}", value) : std::string("null"); }

std::expected<Imported, std::string> import_drawing(std::string_view bytes) {
    std::string text = drawing_text(bytes);
    auto document = mlibs::svg::read(text, "drawing.svg");
    if (!document) {
        std::string said;
        for (std::size_t index = 0; index < document.error().size() && index < 3; ++index) said += std::format("{}{}", index ? "; " : "", document.error()[index].text());
        return std::unexpected(std::format("the drawing does not read: {}", said));
    }
    const hanim::svg::Imported mapped = hanim::svg::to_object(*document);
    std::string refused = "[";
    for (std::size_t index = 0; index < mapped.refused.size() && index < refusals_listed; ++index) {
        const auto& refusal = mapped.refused[index];
        refused += std::format("{}{{\"at\":\"{}:{}\",\"what\":{},\"instead\":{},\"left_out\":{}}}", index ? "," : "", refusal.where.line, refusal.where.column,
                               json_text(refusal.what), json_text(refusal.instead), refusal.left_out);
    }
    refused += "]";
    return Imported{.kind = "drawing",
                    .format = "image/svg+xml",
                    .bytes = std::move(text),
                    .facts = std::format(R"({{"width":{},"height":{},"parts":{},"refusals":{},"refused":{}}})", number(mapped.width), number(mapped.height),
                                         mapped.object.parts.size(), mapped.refused.size(), refused),
                    .importer = "hanim.svg@1"};
}

std::expected<Imported, std::string> import_animation(std::string_view bytes) {
    auto model = mlibs::lottie::read(without_bom(bytes), "animation.json");
    if (!model) {
        std::string said;
        for (std::size_t index = 0; index < model.error().size() && index < 3; ++index) said += std::format("{}{}", index ? "; " : "", model.error()[index].text());
        return std::unexpected(std::format("the animation does not read: {}", said));
    }
    const hanim::lottie::Scene scene = hanim::lottie::import(*model);
    std::string refused = "[";
    for (std::size_t index = 0; index < scene.refused.size() && index < refusals_listed; ++index) {
        const auto& refusal = scene.refused[index];
        refused += std::format("{}{{\"at\":{},\"what\":{},\"instead\":{},\"left_out\":{}}}", index ? "," : "", json_text(refusal.at), json_text(refusal.what),
                               json_text(refusal.instead), refusal.left_out);
    }
    refused += "]";
    return Imported{.kind = "animation",
                    .format = "video/lottie+json",
                    .bytes = mlibs::lottie::write(*model),
                    .facts = std::format(R"({{"width":{},"height":{},"frame_rate":{},"frames":{},"seconds":{},"layers":{},"refusals":{},"refused":{}}})", scene.width,
                                         scene.height, number(scene.frame_rate), number(scene.out_point - scene.in_point), number(scene.duration().count()),
                                         model->layers.size(), scene.refused.size(), refused),
                    .importer = "hanim.lottie@1"};
}

std::span<const std::uint8_t> bytes_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

// A glTF document's files beside it (`uri` that is not a `data:` one): what its working form cannot hold.
std::vector<std::string> beside(const mlibs::json::Node& root) {
    std::vector<std::string> out;
    for (const std::string_view list : {"buffers", "images"})
        for (const auto& item : root[list].items())
            if (const auto uri = item["uri"].text(); uri && !uri->starts_with("data:")) out.push_back(*uri);
    return out;
}

std::expected<Imported, std::string> import_scene(std::string_view bytes, bool binary) {
    if (!binary) {
        auto parsed = mlibs::json::Document::parse(without_bom(bytes), "scene.gltf");
        if (!parsed) return std::unexpected(std::format("the scene does not read: {}", parsed.error().text()));
        if (const auto named = beside(parsed->root()); !named.empty())
            return std::unexpected(std::format("the scene names files beside it ({}{}): import it as one .glb, or with its buffers and pictures as data: URIs", named.front(),
                                               named.size() > 1 ? std::format(" and {} more", named.size() - 1) : std::string()));
    }
    auto scene = mrender::asset::gltf(bytes_of(bytes), {.optimise = false});
    if (!scene) return std::unexpected(std::format("the scene does not read: {}", scene.error()));
    const auto bounds = scene->bounds();
    std::string notes = "[";
    for (std::size_t index = 0; index < scene->notes.size() && index < refusals_listed; ++index)
        notes += std::format("{}{{\"at\":{},\"what\":{},\"instead\":{}}}", index ? "," : "", json_text(scene->notes[index].where), json_text(scene->notes[index].what),
                             json_text(scene->notes[index].instead));
    notes += "]";
    const std::string box = bounds.empty() ? std::string("null")
                                           : std::format("[{},{},{},{},{},{}]", number(bounds.low.x), number(bounds.low.y), number(bounds.low.z), number(bounds.high.x),
                                                         number(bounds.high.y), number(bounds.high.z));
    return Imported{.kind = "scene",
                    .format = binary ? "model/gltf-binary" : "model/gltf+json",
                    .bytes = binary ? std::string(bytes) : std::string(without_bom(bytes)),
                    .facts = std::format(R"({{"meshes":{},"materials":{},"triangles":{},"nodes":{},"animations":{},"lights":{},"skins":{},"bounds":{},"notes":{}}})",
                                         scene->meshes.size(), scene->materials.size(), scene->triangles(), scene->nodes.size(), scene->animations.size(),
                                         scene->lights.size(), scene->skins.size(), box, notes),
                    .importer = "mrender.asset@1"};
}

// A surface's premultiplied pixels as straight RGBA8, rows top to bottom.
std::string straight(const mrender::raster::Surface& surface) {
    const auto bytes = surface.bytes();
    std::string out(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    for (std::size_t at = 0; at + 3 < out.size(); at += 4) {
        const auto alpha = static_cast<std::uint8_t>(out[at + 3]);
        if (alpha == 0 || alpha == 255) continue;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const auto value = static_cast<std::uint32_t>(static_cast<std::uint8_t>(out[at + channel]));
            out[at + channel] = static_cast<char>(std::min<std::uint32_t>(255, (value * 255 + alpha / 2) / alpha));
        }
    }
    return out;
}

meng::agent::Picture picture(const mrender::raster::Surface& surface) {
    return {.format = std::string(meng::agent::rgba8), .width = static_cast<std::uint32_t>(surface.width()), .height = static_cast<std::uint32_t>(surface.height()),
            .bytes = straight(surface)};
}

int side(double length, double scale) { return std::clamp(static_cast<int>(std::ceil(length * scale)), 1, 4096); }

}  // namespace

std::optional<std::expected<Imported, std::string>> import_owned(std::string_view bytes) {
    if (bytes.starts_with("glTF")) return import_scene(bytes, true);
    const std::string_view text = trimmed_front(without_bom(bytes));
    if (text.starts_with('{')) {
        auto parsed = mlibs::json::Document::parse(text.substr(0, std::min<std::size_t>(text.size(), 64 * 1024 * 1024)), "asset.json");
        if (!parsed) return std::unexpected(std::format("a JSON file that does not read: {}", parsed.error().text()));
        const auto root = parsed->root();
        if (root["asset"].is_object() && root["asset"]["version"].text()) return import_scene(bytes, false);
        if (root["layers"].is_array() && root["fr"].number() && root["op"].number()) return import_animation(bytes);
        return std::unexpected(std::string("a JSON file that is neither a glTF scene (`asset.version`) nor a Lottie animation (`layers`, `fr`, `op`)"));
    }
    if (looks_like_svg(bytes)) return import_drawing(bytes);
    return std::nullopt;
}

std::expected<meng::agent::Picture, std::string> owned_picture(const Description& description, std::string_view block, double time, double scale) {
    mrender::CpuRenderer renderer;
    if (description.kind == "drawing") {
        auto document = mlibs::svg::read(block, description.id + ".svg");
        if (!document) return std::unexpected(std::format("`{}`'s block does not read", description.id));
        const hanim::svg::Imported mapped = hanim::svg::to_object(*document);
        mrender::DisplayList list;
        if (auto drawn = hanim::svg::draw(mapped, list); !drawn) return std::unexpected(drawn.error());
        mrender::raster::Surface surface(side(mapped.width, scale), side(mapped.height, scale));
        (void)renderer.render(list, surface, {}, {.scale = static_cast<float>(scale)});
        return picture(surface);
    }
    if (description.kind == "animation") {
        auto model = mlibs::lottie::read(block, description.id + ".json");
        if (!model) return std::unexpected(std::format("`{}`'s block does not read", description.id));
        const hanim::lottie::Scene scene = hanim::lottie::import(*model);
        // The moment asked for; at 0, half way through (an animation often begins with nothing drawn).
        mrender::DisplayList list;
        if (time > 0) scene.draw(hanim::seconds{time}, list);
        else scene.draw_frame((scene.in_point + scene.out_point) / 2, list);
        mrender::raster::Surface surface(side(scene.width, scale), side(scene.height, scale));
        (void)renderer.render(list, surface, {}, {.scale = static_cast<float>(scale)});
        return picture(surface);
    }
    if (description.kind == "scene") {
        auto scene = mrender::asset::gltf(bytes_of(block), {.optimise = false});
        if (!scene) return std::unexpected(std::format("`{}`'s block does not read: {}", description.id, scene.error()));
        const auto bounds = scene->bounds();
        if (bounds.empty()) return std::unexpected(std::format("`{}` has nothing to draw", description.id));
        // A product viewer's three-quarter view, the model filling the picture.
        const auto half = bounds.half();
        const float reach = std::max(1e-3f, std::sqrt(half.x * half.x + half.y * half.y + half.z * half.z));
        const mrender::asset::Orbit orbit{.theta = 0.6f, .phi = 1.15f, .radius = reach / std::sin(0.3926991f) * 1.05f, .target = bounds.centre(), .upright = 0.7853982f};
        const int length = side(256, scale);
        // Lit by a plain studio: a sky brighter above than below, the same all round.
        static const std::optional<mrender::mesh::Surroundings> studio = [] {
            constexpr int width = 16, height = 8;
            std::vector<float> rgb;
            for (int row = 0; row < height; ++row)
                for (int column = 0; column < width * 3; ++column) rgb.push_back(1.25f - 0.9f * static_cast<float>(row) / (height - 1));
            return mrender::mesh::Surroundings::made(rgb, width, height);
        }();
        auto looked = mrender::asset::looked(*scene, mrender::asset::view_of(orbit, bounds, 1.0f),
                                             {.width = length, .height = length, .samples = 1, .surroundings = studio ? &*studio : nullptr});
        if (!looked) return std::unexpected(looked.error());
        return meng::agent::Picture{.format = std::string(meng::agent::rgba8), .width = static_cast<std::uint32_t>(looked->width),
                                    .height = static_cast<std::uint32_t>(looked->height), .bytes = std::string(looked->rgba.begin(), looked->rgba.end())};
    }
    return std::unexpected(std::format("`{}` is a {}: no picture is drawn of it", description.id, description.kind));
}

}  // namespace mstudio::assets
