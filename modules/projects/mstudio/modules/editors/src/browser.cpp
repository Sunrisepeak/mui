// mstudio.editors: the asset browser (editors.cppm; the design 2026-12-20 §15.6, the plan's R3). It reads the subject
// `asset` as an agent does — `asset.list`, the design service's `preview` for a thumbnail, and every designed subject's
// `assets` facet for where each is used (the plan 2026-12-21's AS3: the browser says what the facets say) — and changes
// nothing but by its requests: a person marks an asset reviewed with `asset.review`.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

std::optional<mlibs::json::Document> answer_of(const Studio::Reply& reply) {
    if (!reply.done || reply.data.empty()) return std::nullopt;
    auto parsed = mlibs::json::Document::parse(reply.data, "answer");
    return parsed ? std::optional<mlibs::json::Document>(std::move(*parsed)) : std::nullopt;
}

bool contains_folded(std::string_view text, std::string_view wanted) {
    const auto fold = [](std::string_view in) {
        std::string out(in);
        for (char& at : out) at = static_cast<char>(std::tolower(static_cast<unsigned char>(at)));
        return out;
    };
    return fold(text).contains(fold(wanted));
}

// An asset's thumbnail: its picture fitted to the box (the design service's `preview` of the subject `asset`: an image's
// own, a drawing's, an animation's and a scene's drawn by their formats' owners); a font's letters.
omui::Element thumbnail(Studio& studio, std::string id, std::string kind, std::string slot) {
    if (kind == "font")
        return omui::column({.width = 48, .height = 48, .justify = "center", .align = "center", .background = "surface_variant", .radius = 6},
                            {omui::text({.text = "Aa", .style = "label"})});
    return omui::painter({.id = std::move(slot),
                          .width = 48,
                          .height = 48,
                          .role = omui::Role::image,
                          .label = words("preview.picture", omui::Value{}.set("of", id)),
                          .paint = [&studio, id](omui::PaintContext& context) {
                              const auto shown = studio.shown(std::format("asset.{}", id), id, 0, 1, "asset");
                              if (!shown || !shown->surface) return;
                              const auto* picture = &shown->surface;
                              const omui::Rect box = context.content;
                              const double fit = std::min(box.width / (*picture)->width(), box.height / (*picture)->height());
                              const auto width = static_cast<float>((*picture)->width() * fit), height = static_cast<float>((*picture)->height() * fit);
                              const mrender::ImageRef image = studio.image(std::format("asset.{}", id), context.services.images(), *picture);
                              context.list.draw_image(image, {0, 0, static_cast<float>((*picture)->width()), static_cast<float>((*picture)->height())},
                                                      {box.x + (box.width - width) / 2, box.y + (box.height - height) / 2, width, height});
                          }});
}

// Where assets are used, as every designed subject with the facet `assets` answers it (a domain naming a file, an
// asset made from another): each entry's id, hash and how many of its nodes use it.
struct Use {
    std::string id, hash;
    std::size_t count = 0;
};
std::vector<Use> uses(Studio& studio) {
    std::vector<Use> out;
    for (meng::agent::Subject* subject : studio.subjects()) {
        meng::agent::Design* design = subject->design();
        if (!design || !design->facets().assets) continue;
        const auto answered = answer_of(studio.ask(std::format(R"({{"op":"assets","subject":{},"limit":2000}})", mlibs::quote::json(subject->name()))));
        if (!answered) continue;
        for (const auto& one : answered->root()["assets"].items())
            out.push_back({.id = one["id"].text().value_or(""), .hash = one["hash"].text().value_or(""), .count = one["used_by"].size()});
    }
    return out;
}

// What the assets are searched for: kept while its area is.
struct Wanted {
    omui::Signal<std::string> query = omui::signal<std::string>("");
};

}  // namespace

omui::Element assets(Studio& studio, const Area& area) {
    const std::string base = "assets." + id_of(area.id);
    const omui::Signal<std::string> wanted = studio.kept<Wanted>(area)->query;
    return omui::column(
        {.id = base, .padding = omui::Edges(8), .gap = 8, .grow = 1, .label = words("assets.label")},
        {omui::text_box({.id = base + ".search", .label = spoken("assets.search"), .placeholder = spoken("assets.placeholder"),
                         .text = wanted,
                         .on_changed = [wanted](std::string text) { wanted.set(std::move(text)); }}),
         omui::scroll({.id = base + ".list", .grow = 1}, {omui::column({.gap = 6}, {omui::dynamic([&studio, base, wanted] {
             (void)studio.domains.get();
             const std::string query = wanted.get();
             std::vector<omui::Element> out;
             const auto listed = answer_of(studio.ask(R"({"op":"asset.list"})"));
             if (!listed) {
                 out.push_back(omui::text({.id = base + ".none", .text = words("assets.none"),
                                           .style = "caption", .color = "text_muted"}));
                 return out;
             }
             const std::vector<Use> used_where = uses(studio);
             for (const auto& one : listed->root()["assets"].items()) {
                 const std::string id = one["id"].text().value_or(""), kind = one["kind"].text().value_or(""), license = one["license"].text().value_or("");
                 const std::string label = one["label"].text().value_or("").empty() ? id : one["label"].text().value_or("");
                 if (!query.empty() && !contains_folded(id, query) && !contains_folded(label, query) && !contains_folded(kind, query) && !contains_folded(license, query))
                     continue;
                 const std::string row = std::format("{}.{}", base, id_of(id));
                 // Where it is used, as the facets say: by its id, or by its content (its working form, or the file it came from).
                 const std::string hash = one["hash"].text().value_or(""), source = one["source_hash"].text().value_or("");
                 std::size_t used = 0;
                 for (const Use& use : used_where)
                     if (use.id == id || (!use.hash.empty() && (use.hash == hash || use.hash == source))) used += use.count;
                 std::vector<omui::Element> line{thumbnail(studio, id, kind, row + ".thumbnail"),
                                                 omui::column({.gap = 2, .grow = 1},
                                                              {omui::text({.text = label, .style = "label"}),
                                                               omui::text({.id = row + ".line",
                                                                           .text = words("assets.line", omui::Value{}.set("kind", kind).set("license", license).set("used", static_cast<std::int64_t>(used))),
                                                                           .style = "caption", .color = "text_muted"})})};
                 if (!one["reviewed"].boolean().value_or(false))
                     line.push_back(omui::button({.id = row + ".review", .text = words("common.review"), .variant = omui::ButtonVariant::secondary, .on_activated = [&studio, id] {
                                                      (void)studio.ask(std::format(R"({{"op":"asset.review","id":{}}})", mlibs::quote::json(id)));
                                                  }}));
                 out.push_back(omui::row({.id = row, .padding = omui::Edges(4), .gap = 8, .align = "center", .radius = 6}, std::move(line)));
             }
             if (out.empty()) out.push_back(omui::text({.id = base + ".unmatched", .text = words("assets.unmatched", omui::Value{}.set("query", query)), .style = "caption", .color = "text_muted"}));
             return out;
         })})})});
}

}  // namespace mstudio::editors
