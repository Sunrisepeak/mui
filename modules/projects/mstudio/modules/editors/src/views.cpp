// mstudio.editors: the generic editors' views — the outline and the preview (editors.cppm); the properties are
// properties.cpp's.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import mrender.raster;
import mlibs.rhi;
import openas;

namespace mstudio::editors {

namespace {

// A line saying why a view has nothing to show, and what to do.
omui::Element note(std::string what, std::string id) {
    return omui::text({.id = std::move(id), .text = std::move(what), .style = "caption", .color = "text_muted"});
}

// The moment an area's editor shows: its state's `time` (seconds; 0 when none).
double time_of(const Area& area) {
    if (area.state.empty()) return 0;
    auto state = mlibs::json::Document::parse(area.state, "state");
    return state ? state->root()["time"].number().value_or(0) : 0;
}

struct Row {
    std::string address, label, kind;
    std::size_t depth = 1;
};

}  // namespace

omui::Element outline(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    // What an agent asks: the nodes under `of`, four levels down — read again when the domain's state moves, its rows
    // made again only when the answer differs (a value set leaves the tree as it was).
    struct Read {
        std::string domain, data, error;
        bool done = false;
        bool operator==(const Read&) const = default;
    };
    const omui::Computed<Read> tree([&studio, of] {
        (void)studio.state.get();
        Read out{.domain = studio.domain(), .data = {}, .error = {}, .done = false};
        if (out.domain.empty()) return out;
        const auto reply = studio.ask(std::format(R"({{"op":"tree","subject":{},"at":{},"depth":4,"limit":1000}})", mlibs::json::quote(out.domain), mlibs::json::quote(of)));
        out.data = reply.data, out.error = reply.text, out.done = reply.done;
        return out;
    });
    return omui::scroll({.id = "outline." + id_of(area_id), .grow = 1, .padding = omui::Edges(6), .label = "the outline"},
                        {omui::column({.gap = 2}, {omui::dynamic([&studio, area_id, of, tree] {
                             const Read& read = tree.get();
                             (void)studio.presence.get();  // who else is where: marked on their rows
                             const std::vector<std::string>& selected = studio.selection.get();
                             const std::string& domain = read.domain;
                             std::vector<omui::Element> out;
                             if (domain.empty()) {
                                 out.push_back(note("Nothing here is designed: an outline lists a domain that has the facet `structure`.", "outline." + id_of(area_id) + ".none"));
                                 return out;
                             }
                             auto parsed = mlibs::json::Document::parse(read.data.empty() ? std::string_view("{}") : std::string_view(read.data), "tree");
                             if (!read.done || !parsed) {
                                 out.push_back(note(read.error.empty() ? std::string("The outline could not be read.") : read.error, "outline." + id_of(area_id) + ".error"));
                                 return out;
                             }
                             for (const auto& node : parsed->root()["nodes"].items()) {
                                 const Row row{.address = node["address"].text().value_or(""),
                                               .label = node["label"].text().value_or(""),
                                               .kind = node["kind"].text().value_or(""),
                                               .depth = static_cast<std::size_t>(node["depth"].integer().value_or(1))};
                                 const bool held = std::ranges::contains(selected, row.address);
                                 const std::string address = row.address;
                                 out.push_back(omui::row({.align = "center"},
                                                         {omui::box({.width = static_cast<float>(row.depth - 1) * 14.0f}),
                                                          omui::button({.id = "outline." + id_of(area_id) + "." + id_of(row.address),
                                                                        .text = row.label,
                                                                        .variant = held ? omui::ButtonVariant::primary : omui::ButtonVariant::ghost,
                                                                        // Pressing a node selects it: the request an agent would send.
                                                                        .on_activated =
                                                                            [&studio, address] {
                                                                                (void)studio.ask(std::format(R"({{"op":"workbench.selection.set","addresses":[{}]}})",
                                                                                                             mlibs::json::quote(address)));
                                                                            },
                                                                        .label = std::format("{} {}", row.kind, row.label)}),
                                                          // The others here: who has it selected, who holds it and what for.
                                                          omui::presence_marks(studio.presence_at(row.address),
                                                                               "outline." + id_of(area_id) + "." + id_of(row.address) + ".marks")}));
                             }
                             if (out.empty()) out.push_back(note(std::format("`{}` has no nodes under `{}`.", domain, of), "outline." + id_of(area_id) + ".empty"));
                             return out;
                         })})});
}

omui::Element preview(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    // What it draws is the domain's to say: one that draws nothing here says why (a directory: name a document).
    if (auto drawn = studio.picture(of, time_of(area), 1); !drawn) return note(drawn.error(), "preview." + id_of(area_id) + ".none");
    // Where the picture was drawn in the node, at what scale and moment: what a press is mapped back through. And what
    // draws it again when the domain or the area's moment changes: a watch of both, made at the first paint (the node is
    // known then) — the window is not built again for a moment moved, only this node drawn.
    struct Placed {
        omui::Rect dest;
        double scale = 1, time = 0;
        omui::Watch watch;
        bool armed = false;
        // A world drawn on the window's device: its targets at the size shown, and the number the list shows it by.
        omui::Services* services = nullptr;
        mlibs::rhi::Device* device = nullptr;
        std::optional<mlibs::rhi::Texture> colour, depth;
        std::uint32_t width = 0, height = 0;
        std::uint64_t picture = 0;
        Placed() = default;
        Placed(const Placed&) = delete;
        Placed& operator=(const Placed&) = delete;
        ~Placed() { release(); }
        void release() {
            if (services && picture) services->remove_picture(picture);
            picture = 0;
            if (device && (colour || depth)) static_cast<void>(device->wait_idle());
            if (device && colour) device->destroy(*colour);
            if (device && depth) device->destroy(*depth);
            colour.reset(), depth.reset();
            width = height = 0;
        }
        // The targets for `wide` × `high` device pixels, made again when the size changes.
        bool targets(omui::Services& on, mlibs::rhi::Device& with, std::uint32_t wide, std::uint32_t high) {
            if (colour && depth && device == &with && width == wide && height == high) return true;
            release();
            services = &on, device = &with;
            auto made_colour = with.create(mlibs::rhi::TextureDesc{mlibs::rhi::Format::rgba8_unorm, wide, high,
                                                                   mlibs::rhi::TextureUsage::color_target | mlibs::rhi::TextureUsage::sampled, "preview.world"});
            auto made_depth = with.create(mlibs::rhi::TextureDesc{mlibs::rhi::Format::d32_float, wide, high, mlibs::rhi::TextureUsage::depth_target, "preview.world.depth"});
            if (!made_colour || !made_depth) {
                if (made_colour) with.destroy(*made_colour);
                if (made_depth) with.destroy(*made_depth);
                return false;
            }
            colour = *made_colour, depth = *made_depth, width = wide, height = high;
            return true;
        }
    };
    auto placed = std::make_shared<Placed>();
    const auto moment = [&studio, area_id] {
        const auto& held = studio.states.peek();
        const auto found = held.find(area_id);
        if (found == held.end() || found->second.empty()) return 0.0;
        auto state = mlibs::json::Document::parse(found->second, "state");
        return state ? state->root()["time"].number().value_or(0) : 0.0;
    };
    // Above the picture, who else is inside what it shows (their selections and claims), when anyone is.
    auto marks = omui::dynamic([&studio, area_id, of] {
        (void)studio.presence.get();
        std::vector<omui::Element> out;
        if (auto here = studio.presence_in(of); !here.empty())
            out.push_back(omui::presence_marks(std::move(here), "preview." + id_of(area_id) + ".marks"));
        return out;
    });
    auto picture = omui::painter(
        {.id = "preview." + id_of(area_id),
         .grow = 1,
         .role = omui::Role::image,
         .label = std::format("the picture of {}", of),
         .paint =
             [&studio, area_id, of, placed, moment](omui::PaintContext& context) {
                 if (!placed->watch.active()) {
                     Placed* held = placed.get();
                     placed->watch = omui::Watch([&studio, held, services = &context.services, node = context.node] {
                         (void)studio.state.get();
                         (void)studio.states.get();
                         if (held->armed) services->invalidate_paint(node);
                         held->armed = true;
                     });
                 }
                 const omui::Rect box = context.content;
                 if (box.width <= 0 || box.height <= 0) return;
                 const double time = moment();
                 placed->time = time;
                 // The domain's vectors, where it gives them: drawn by the window's renderer, at any size, on its device. A
                 // world under them is drawn on the window's device too, at the size shown; with no device, the picture.
                 auto drawing = studio.drawing(of, time);
                 mlibs::rhi::Device* device = context.services.device();
                 if (drawing && drawing->list && drawing->width > 0 && drawing->height > 0 && (!drawing->world || device)) {
                     const double fit = std::min(box.width / drawing->width, box.height / drawing->height);
                     const auto width = static_cast<float>(drawing->width * fit), height = static_cast<float>(drawing->height * fit);
                     placed->dest = {box.x + (box.width - width) / 2, box.y + (box.height - height) / 2, width, height};
                     placed->scale = fit;
                     context.list.push_clip(placed->dest);
                     context.list.fill_rect(placed->dest, drawing->background);
                     if (drawing->world) {
                         const double pixels = context.services.pixel_scale();
                         const auto wide = static_cast<std::uint32_t>(std::max(1.0, std::ceil(width * pixels))), high = static_cast<std::uint32_t>(std::max(1.0, std::ceil(height * pixels)));
                         if (placed->targets(context.services, *device, wide, high) && drawing->world(*device, *placed->colour, *placed->depth, wide, high)) {
                             // Drawn again: shown under a number that says so (a frame kept by its list sees the change).
                             if (!placed->picture) {
                                 Placed* held = placed.get();
                                 placed->picture = context.services.add_device_picture([held]() -> std::optional<mlibs::rhi::Texture> { return held->colour; });
                             } else {
                                 placed->picture = omui::Services::picture_changed(placed->picture);
                             }
                             context.list.external_texture(placed->picture, placed->dest);
                         }
                     }
                     context.list.push_transform(mrender::Affine::translate(placed->dest.x, placed->dest.y) *
                                                 mrender::Affine::scale(static_cast<float>(fit), static_cast<float>(fit)));
                     context.list.append(*drawing->list);
                     context.list.pop_transform();
                     context.list.pop_clip();
                     return;
                 }
                 // Else its picture: first at the document's own size, then at the size it is shown at.
                 auto natural = studio.picture(of, time, 1);
                 if (!natural) return;
                 const double fit = std::min(box.width / (*natural)->width(), box.height / (*natural)->height());
                 // In steps of an eighth: a resize by a pixel does not draw it again.
                 const double scale = std::max(0.125, std::round(fit * context.services.pixel_scale() * 8) / 8);
                 auto shown = std::abs(scale - 1) < 1e-9 ? natural : studio.picture(of, time, scale);
                 if (!shown) return;
                 const auto width = static_cast<float>((*natural)->width() * fit), height = static_cast<float>((*natural)->height() * fit);
                 placed->dest = {box.x + (box.width - width) / 2, box.y + (box.height - height) / 2, width, height};
                 placed->scale = fit;
                 const mrender::ImageRef image = studio.image(area_id, context.services.images(), *shown);
                 context.list.draw_image(image, {0, 0, static_cast<float>((*shown)->width()), static_cast<float>((*shown)->height())}, placed->dest);
             },
         .on_event =
             [&studio, of, placed](omui::EventContext& context, const omui::InputEvent& event) {
                 const auto* pointer = std::get_if<omui::PointerEvent>(&event);
                 if (!pointer || pointer->kind != omui::PointerKind::down || pointer->button != omui::MouseButton::left) return false;
                 const omui::Rect dest = placed->dest;
                 if (context.local.x < dest.x || context.local.y < dest.y || context.local.x >= dest.x + dest.width || context.local.y >= dest.y + dest.height) return false;
                 // The pixel pressed, in the picture's pixels at scale 1: the node that drew it is selected.
                 const double x = (context.local.x - dest.x) / placed->scale, y = (context.local.y - dest.y) / placed->scale;
                 const auto found = studio.ask(std::format(R"({{"op":"at","subject":{},"of":{},"x":{},"y":{},"time":{}}})", mlibs::json::quote(studio.domain()),
                                                           mlibs::json::quote(of), x, y, placed->time));
                 auto parsed = mlibs::json::Document::parse(found.data.empty() ? std::string_view("{}") : std::string_view(found.data), "at");
                 if (!found.done || !parsed) return false;
                 const auto address = parsed->root()["address"].text();
                 (void)studio.ask(std::format(R"({{"op":"workbench.selection.set","addresses":[{}]}})", address ? mlibs::json::quote(*address) : std::string()));
                 context.stop();
                 return true;
             }});
    return omui::column({.gap = 4, .align = "stretch", .grow = 1}, {std::move(marks), std::move(picture)});
}

void add_editors(Workbench& workbench) {
    workbench.add_editor({.id = "outline", .opens = {"structure"}, .plugin = {}});
    workbench.add_editor({.id = "preview", .opens = {"preview"}, .plugin = {}});
    workbench.add_editor({.id = "properties", .opens = {"properties"}, .plugin = {}});
    workbench.add_editor({.id = "curves", .opens = {"curves"}, .plugin = {}});
    workbench.add_editor({.id = "keys", .opens = {"keys"}, .plugin = {}});
    workbench.add_editor({.id = "timeline", .opens = {"time"}, .plugin = {}});
    workbench.add_editor({.id = "operations", .opens = {"operations"}, .plugin = {}});
    workbench.add_editor({.id = "source", .opens = {"sources"}, .plugin = {}});
    workbench.add_editor({.id = "history", .opens = {"changes"}, .plugin = {}});
    workbench.add_editor({.id = "participants", .opens = {"participants"}, .plugin = {}});
    workbench.add_editor({.id = "activity", .opens = {"facts"}, .plugin = {}});
    workbench.add_editor({.id = "assets", .opens = {"asset"}, .plugin = {}});
    workbench.add_editor({.id = "canvas", .opens = {"canvas"}, .plugin = {}});
}

EditorView view_of(std::string_view editor) {
    if (editor == "outline") return outline;
    if (editor == "canvas") return canvas;
    if (editor == "preview") return preview;
    if (editor == "assets") return assets;
    if (editor == "properties") return properties;
    if (editor == "curves") return curves;
    if (editor == "keys") return keys;
    if (editor == "timeline") return timeline;
    if (editor == "operations") return operations;
    if (editor == "source") return source;
    if (editor == "history") return history;
    if (editor == "participants") return participants;
    if (editor == "activity") return activity;
    // Any other type is a plugin's: its view document, or why there is none.
    return [](Studio& studio, const Area& area) { return studio.plugin_view(area); };
}

}  // namespace mstudio::editors
