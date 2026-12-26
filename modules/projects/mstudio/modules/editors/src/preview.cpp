// mstudio.editors: the preview (editors.cppm) — a document's picture at the area's moment, drawn by the window's own
// renderer where the domain gives vectors or a world; seen whole, or nearer where the person looks (D-188); over it the
// boxes of what is chosen, moved by hand; under it, what plays it.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import omui.ui.canvas;
import omui.ui.manipulate;
import mrender.raster;
import mlibs.rhi;
import mlibs.quote;

namespace mstudio::editors {
namespace {

using Camera = omui::world::Camera;

// How near a document is looked at, in the window's pixels a unit, and how large a picture is drawn for it: nearer than
// that, its pixels are seen.
constexpr double farthest = 0.02, nearest = 32, largest = 4096;
// How far inside the area the whole of a document stands.
constexpr float margin = 2 * measures::gap;

// Where the area looks (its state's `view`): a point of the document at its middle, `zoom` pixels a unit. None: at the
// whole of it.
std::optional<Camera> view_in(std::string_view state) {
    const auto held = read_state(state);
    const auto view = held.root()["view"];
    const auto x = view["x"].number(), y = view["y"].number(), zoom = view["zoom"].number();
    if (!x || !y || !zoom || !(*zoom > 0)) return std::nullopt;
    return Camera{.x = *x, .y = *y, .zoom = std::clamp(*zoom, farthest, nearest)};
}
Camera camera_of(const std::optional<Camera>& view, double width, double height, omui::Size shown, float round = margin) {
    return view ? *view : Camera::fit({0, 0, width, height}, shown, omui::Insets::all(round), 1e-6, 1e6);
}

// Where the document ends, seen on a ground of its own colour too.
void edge(omui::PaintContext& context, omui::Rect seen) {
    context.list.stroke_round_rect({seen.x - 0.5f, seen.y - 0.5f, seen.width + 1, seen.height + 1}, mrender::CornerRadii::all(0), 1, mrender::Paint::solid(context.theme.color("border")));
}

// ── Direct manipulation over the preview (the plan 2026-12-21's ED3) ──

// A box the preview's manipulator shows: the node it is, where it was drawn, and the properties a move and a resize write.
struct BoxPlace {
    std::string address;
    double x = 0, y = 0, width = 0, height = 0;
    std::array<std::string, 2> moves, sizes;
};

// Seconds and units as they are written: to a millionth, so a box moved on whole units reads as it was meant.
double rounded(double value) { return std::round(value * 1e6) / 1e6; }

// The writes a gesture's changes make: each node's properties its box names, each by the amount the box moved or grew
// (a number, or one component of a vector), filled into the request the property's facet gives.
std::expected<std::vector<std::string>, std::string> box_writes(Studio& studio, std::string_view subject, const std::map<std::string, BoxPlace, std::less<>>& placed,
                                                                const omui::Value& changes) {
    std::vector<std::string> out;
    const omui::Value::List* list = changes.list();
    if (!list) return out;
    for (const omui::Value& change : *list) {
        const omui::Value* id = change.get("id");
        const auto found = id ? placed.find(id->as_string()) : placed.end();
        if (found == placed.end()) continue;
        const BoxPlace& was = found->second;
        const auto number = [&](std::string_view key) { return change.get(key) && change.get(key)->is_number() ? change.get(key)->as_double() : 0.0; };
        const std::array<std::pair<std::string, double>, 4> moved{{{was.moves[0], number("x") - was.x},
                                                                   {was.moves[1], number("y") - was.y},
                                                                   {was.sizes[0], number("width") - was.width},
                                                                   {was.sizes[1], number("height") - was.height}}};
        // Each property once: its current value, the amounts added to it (a component each for a vector).
        std::map<std::string, std::map<int, double>, std::less<>> amounts;
        for (const auto& [name, amount] : moved) {
            if (name.empty() || std::abs(amount) < 1e-9) continue;
            const auto slash = name.find('/');
            const int component = slash == std::string::npos ? -1 : std::stoi(name.substr(slash + 1));
            amounts[name.substr(0, slash)][component] += amount;
        }
        if (amounts.empty()) continue;
        const auto props = studio.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::quote::json(subject), mlibs::quote::json(was.address)));
        auto parsed = mlibs::json::Document::parse(props.data.empty() ? std::string_view("{}") : std::string_view(props.data), "props");
        if (!props.done || !parsed) return std::unexpected(props.text.empty() ? std::format("`{}`'s properties could not be read", was.address) : props.text);
        for (const auto& [base, by] : amounts) {
            std::optional<mlibs::json::Node> property;
            for (const auto& one : parsed->root()["properties"].items())
                if (one["name"].text() == base) property = one;
            if (!property || !(*property)["write"].is_object()) return std::unexpected(std::format("`{}` of `{}` is not written by a request here", base, was.address));
            std::string value;
            if (by.contains(-1)) {
                value = std::format("{}", rounded((*property)["value"].number().value_or(0) + by.at(-1)));
            } else {
                // A vector: its components as they are (none given: zeros), the moved ones added to.
                std::vector<double> parts;
                for (const auto& part : (*property)["value"].items()) parts.push_back(part.number().value_or(0));
                for (const auto& [component, amount] : by) {
                    if (component < 0) continue;
                    if (parts.size() <= static_cast<std::size_t>(component)) parts.resize(static_cast<std::size_t>(component) + 1, 0.0);
                    parts[static_cast<std::size_t>(component)] += amount;
                }
                value = "[";
                for (std::size_t index = 0; index < parts.size(); ++index) value += std::format("{}{}", index ? "," : "", rounded(parts[index]));
                value += "]";
            }
            const auto filled = meng::agent::fill((*property)["write"].dump(), {.value = value, .parent = {}, .address = {}, .index = {}});
            if (!filled) return std::unexpected(std::format("`{}`'s write has no place for its value", base));
            out.push_back(*filled);
        }
    }
    return out;
}

// Over the picture: the boxes the domain draws at the area's moment (its `space`), chosen and moved by hand as the
// person's gesture — snapped to each other's edges and centres and to the picture's — each node's move and resize
// written by the properties its box names, together in one transaction; the moved properties held from agents while
// the hand is down. A box pressed selects its node, as a pixel pressed did. None where the domain has no `space`.
omui::Element manipulation(Studio& studio, const Area& area, omui::Signal<std::optional<Camera>> view, float round, std::optional<omui::Signal<bool>> stands, std::shared_ptr<const Playing> playing) {
    const bool on_canvas = stands.has_value();
    auto chosen = omui::signal<std::vector<std::string>>({});
    // The boxes drawn, and the person's selection as those of them it is, whoever changed it: it is another choice of the
    // same boxes, and none of them is made again (a hand may be down on one).
    struct Boxes {
        std::map<std::string, BoxPlace, std::less<>> placed;
        omui::Watch follows;
        void choose(omui::Signal<std::vector<std::string>>& chosen, const std::vector<std::string>& selected) const {
            std::vector<std::string> ids;
            for (const auto& [id, place] : placed)
                if (std::ranges::contains(selected, place.address)) ids.push_back(id);
            chosen.set(std::move(ids));
        }
    };
    auto drawn = std::make_shared<Boxes>();
    drawn->follows = omui::Watch([&studio, area, chosen, drawn = drawn.get()]() mutable {
        const std::vector<std::string> selected = studio.chosen(studio.domain(area));
        omui::untracked([&] { drawn->choose(chosen, selected); });
    });
    return omui::dynamic([&studio, area, area_id = area.id, of = area.of, view, chosen, drawn, round, on_canvas, stands = std::move(stands), begun = false, playing = std::move(playing)]() mutable {
        // Come into sight as the camera moves: what a hand could take of it is found once the camera stands.
        if (stands && !begun && !stands->peek()) return (void)stands->get(), std::vector<omui::Element>();
        begun = true;
        const std::string domain = studio.reads(area);
        (void)studio.states.get();
        std::vector<omui::Element> out;
        const std::string state = held_state(studio, area_id);
        const double time = playing->stands();
        const auto whole = domain.empty() ? std::nullopt : studio.extent(of, time, domain);
        if (!whole) return out;
        // Each box by an id of its own (an address has `/`, which names a box's item), and its place.
        auto placed = std::make_shared<std::map<std::string, BoxPlace, std::less<>>>();
        omui::Value::List items;
        std::size_t index = 0;
        // Of those no hand moves (a world's, whose boxes lie over one another), the smaller is on top: a press on a figure is
        // the figure's, not the ground's behind it.
        std::vector<meng::agent::DesignBox> found = studio.boxes(area_id, of, time, domain);
        const auto stays = [](const meng::agent::DesignBox& box) { return box.moves[0].empty() && box.sizes[0].empty(); };
        std::ranges::stable_sort(found, [&](const meng::agent::DesignBox& one, const meng::agent::DesignBox& other) {
            if (stays(one) != stays(other)) return stays(one);
            return stays(one) && one.width * one.height > other.width * other.height;
        });
        for (const meng::agent::DesignBox& box : found) {
            BoxPlace place{.address = box.address, .x = box.x, .y = box.y, .width = box.width, .height = box.height, .moves = box.moves, .sizes = box.sizes};
            const std::string id = std::format("n{}", index++);
            omui::Value item;
            item.set("id", id).set("name", box.label).set("x", place.x).set("y", place.y).set("width", place.width).set("height", place.height);
            if (place.moves[0].empty() && place.sizes[0].empty()) item.set("locked", true);
            items.push_back(std::move(item));
            (*placed)[id] = std::move(place);
        }
        drawn->placed = *placed;
        omui::untracked([&] { drawn->choose(chosen, studio.chosen(domain)); });
        if (items.empty()) return out;
        const double width = whole->width, height = whole->height;
        const auto addresses = [placed, on_canvas, whole_of = of.substr(0, of.rfind('@'))](const std::vector<std::string>& ids) {
            std::string list;
            for (const std::string& id : ids)
                if (const auto found = placed->find(id); found != placed->end()) list += std::format("{}{}", list.empty() ? "" : ",", mlibs::quote::json(found->second.address));
            // On a canvas what is pressed where none of its boxes is, is the document itself.
            if (list.empty() && on_canvas && !whole_of.empty()) list = mlibs::quote::json(whole_of);
            return list;
        };
        const auto properties_of = [placed](const std::string& id) {
            std::vector<std::string> out;
            const auto found = placed->find(id);
            if (found == placed->end()) return out;
            for (const auto* names : {&found->second.moves, &found->second.sizes})
                for (const std::string& name : *names)
                    if (const std::string base = name.substr(0, name.find('/')); !base.empty() && !std::ranges::contains(out, base)) out.push_back(base);
            return out;
        };
        auto grabbed = std::make_shared<std::vector<std::string>>();
        omui::Element boxes = omui::manipulator(
            {.id = "preview." + id_of(area_id) + ".boxes",
             .fit = omui::derive([view, width, height, round] {
                 omui::Value fit;
                 fit.set("width", width).set("height", height).set("margin", round);
                 if (const auto at = view.get()) fit.set("scale", at->zoom).set("x", at->x).set("y", at->y);
                 return fit;
             }),
             .frame = omui::Value{}.set("x", 0.0).set("y", 0.0).set("width", width).set("height", height),
             // Resized by hand only where the one node chosen says how.
             .handles = omui::derive([chosen, placed] {
                 const std::vector<std::string>& ids = chosen.get();
                 const auto one = ids.size() == 1 ? placed->find(ids.front()) : placed->end();
                 return one != placed->end() && !one->second.sizes[0].empty();
             }),
             .items = omui::Value(std::move(items)),
             .label = words("preview.boxes", omui::Value{}.set("of", of)),
             .marquee = on_canvas ? omui::ManipulatorMarquee::none : omui::ManipulatorMarquee::touch,  // there a drag looks round
             // The picture is what is looked at: the chosen boxes and the one under the pointer alone, or every one asked for.
             .outlines = read_state(state).root()["boxes"].boolean().value_or(false),
             .selected = chosen,
             // An edit made: each node's properties written, together; a marquee's choice made the person's selection.
             .on_edited =
                 [&studio, domain, placed](omui::Value changes, omui::Value, std::string) {
                     auto writes = box_writes(studio, domain, *placed, changes);
                     if (!writes || writes->empty()) return;
                     const bool together = writes->size() > 1;
                     // A transaction already open is its owner's work: the gesture writes nothing and says why.
                     if (together)
                         if (const Studio::Reply begun = studio.ask(R"({"op":"begin"})"); !begun.done) return studio.say(begun.text.empty() ? begun.code : begun.text);
                     bool done = true;
                     for (const std::string& write : *writes) done = studio.ask(write).done && done;
                     if (together) (void)studio.ask(done ? std::string_view(R"({"op":"commit"})") : std::string_view(R"({"op":"discard"})"));
                 },
             // A gesture began: what it takes is the person's selection, and its properties are held meanwhile.
             .on_grab =
                 [&studio, domain, placed, addresses, properties_of, grabbed](std::vector<std::string> ids, std::string what) {
                     (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(domain), addresses(ids)));
                     *grabbed = what == "marquee" || what == "choose" ? std::vector<std::string>{} : ids;
                     for (const std::string& id : *grabbed)
                         for (const std::string& property : properties_of(id))
                             (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})", mlibs::quote::json(domain),
                                                          mlibs::quote::json(placed->at(id).address), mlibs::quote::json(property), meng::agent::Claims::gesture_seconds));
                 },
             // Pressed twice on a canvas: into the designer that opens it, where one does (the nearest to it).
             .on_opened =
                 [&studio, domain, placed, on_canvas, whole_of = of.substr(0, of.rfind('@'))](std::string id) {
                     if (!on_canvas) return;
                     const auto found = placed->find(id);
                     const std::string at = found == placed->end() ? whole_of : found->second.address;
                     if (const auto designer = studio.workbench().designer_of(domain, at); !designer || designer->editor.empty()) return;
                     (void)studio.ask(std::format(R"({{"op":"workbench.designer.enter","subject":{},"of":{}}})", mlibs::quote::json(domain), mlibs::quote::json(at)));
                 },
             .on_released =
                 [&studio, domain, placed, addresses, properties_of, grabbed, chosen](bool, std::string what) {
                     for (const std::string& id : std::exchange(*grabbed, {}))
                         for (const std::string& property : properties_of(id))
                             (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::quote::json(domain),
                                                          mlibs::quote::json(placed->at(id).address), mlibs::quote::json(property)));
                     if (what == "marquee") (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(domain), addresses(chosen.peek())));
                 }});
        // Where the preview shows a node of what it previews: its box; a point of the document, at that point.
        boxes.shows = [domain, of, placed, width, height, view, round](const omui::Showing& asked) -> std::optional<omui::Rect> {
            if (asked.target.subject != domain) return std::nullopt;
            if (asked.place && asked.place->count == 2 && asked.target.at == of) {
                const omui::Rect area = asked.services.bounds(asked.node), seen = asked.services.drawn_bounds(asked.node);
                const omui::Point at = camera_of(view.peek(), width, height, area.size(), round).to_screen(asked.place->at[0], asked.place->at[1], area.size());
                if (area.empty() || at.x < 0 || at.y < 0 || at.x > area.width || at.y > area.height) return std::nullopt;  // out of what is looked at
                return omui::Rect{seen.x + at.x * seen.width / area.width, seen.y + at.y * seen.height / area.height, 0, 0};
            }
            // Its own; of one that draws nothing itself (an `if`, a list over data), what is in it.
            std::optional<omui::Rect> inside;
            const std::string within = asked.target.at + "/";
            for (const auto& item : asked.services.virtual_items(asked.node)) {
                const auto found = item.bounds ? placed->find(std::string_view(item.id).substr(item.id.rfind('/') + 1)) : placed->end();
                if (found == placed->end()) continue;
                const omui::Rect box{item.bounds->x, item.bounds->y, item.bounds->width, item.bounds->height};
                if (found->second.address == asked.target.at) return box;
                if (found->second.address.starts_with(within) && box.width > 0) inside = inside ? inside->united(box) : box;
            }
            return inside;
        };
        boxes.places = [domain, placed](const omui::NodeIn& at) {
            std::vector<omui::DomainPlace> out;
            for (const auto& item : at.services.virtual_items(at.node)) {
                const auto found = item.bounds ? placed->find(std::string_view(item.id).substr(item.id.rfind('/') + 1)) : placed->end();
                if (found != placed->end()) out.push_back({domain, found->second.address, {item.bounds->x, item.bounds->y, item.bounds->width, item.bounds->height}});
            }
            return out;
        };
        out.push_back(std::move(boxes));
        return out;
    });
}

// A document drawn, looked at, played and taken by hand. On a canvas (`near`: how near its camera is) it is the document
// alone, from edge to edge: the canvas looks nearer and moves, and what plays it is handed to the canvas (`played`).
omui::Element drawn_view(Studio& studio, const Area& area, const std::string& domain, const omui::Signal<double>* near = nullptr, const omui::Signal<bool>* stands = nullptr, std::shared_ptr<Playing>* played = nullptr) {
    const std::string area_id = area.id, of = area.of;
    const float round = near ? 0 : margin;
    const auto nearness = [near = near ? std::optional(*near) : std::nullopt] { return near ? std::max(1e-3, near->peek()) : 1.0; };
    // Where the picture was drawn in the node, at what scale and moment: what a press is mapped back through. And what
    // draws it again when the domain or the area's moment changes: a watch of both, made at the first paint (the node is
    // known then) — the window is not built again for a moment moved, only this node drawn.
    struct Placed {
        omui::Rect shown, dest;  // the node's content, and where the whole document is in it (larger, where looked at nearer)
        omui::Size document;
        double scale = 1, time = 0;
        // The camera over a document of a size: where it is drawn from now on.
        float round = margin;
        void look(const std::optional<Camera>& view, omui::Rect content, double width, double height) {
            shown = content, document = {static_cast<float>(width), static_cast<float>(height)};
            const Camera camera = camera_of(view, width, height, content.size(), round);
            dest = camera.to_screen({0, 0, width, height}, content.size());
            dest.x += content.x, dest.y += content.y;
            scale = camera.zoom;
        }
        omui::Watch watch;
        bool armed = false;
        // A world drawn on the window's device: its target at the size shown, and the number the list shows it by.
        omui::Services* services = nullptr;
        mlibs::rhi::Device* device = nullptr;
        std::optional<mlibs::rhi::Texture> colour;
        std::uint32_t width = 0, height = 0;
        std::uint64_t picture = 0;
        // Why there is no picture of it; empty: there is, or it is on its way.
        omui::Signal<std::string> why = omui::signal(std::string());
        void told(omui::Services& on, std::string text) {
            if (why.peek() != text) (void)on.ambient_after(omui::seconds(0), [why = why, text = std::move(text)]() mutable { why.set(text); });
        }
        Placed() = default;
        Placed(const Placed&) = delete;
        Placed& operator=(const Placed&) = delete;
        ~Placed() { release(); }
        void release() {
            if (services && picture) services->remove_picture(picture);
            picture = 0;
            if (device && colour) device->destroy(*colour);
            colour.reset();
            width = height = 0;
        }
        // The target for `wide` × `high` device pixels, made again when the size changes.
        bool sized(omui::Services& on, mlibs::rhi::Device& with, std::uint32_t wide, std::uint32_t high) {
            if (colour && device == &with && width == wide && height == high) return true;
            release();
            services = &on, device = &with;
            auto made = with.create(mlibs::rhi::TextureDesc{mlibs::rhi::Format::rgba8_unorm, wide, high, mlibs::rhi::TextureUsage::color_target | mlibs::rhi::TextureUsage::sampled, "preview.world"});
            if (!made) return false;
            colour = *made, width = wide, height = high;
            return true;
        }
    };
    auto placed = std::make_shared<Placed>();
    placed->round = round;
    auto playing = std::make_shared<Playing>(studio, area, domain, near != nullptr);
    // Where it looks: the area's, but while a hand moves it — then one request, once the hand rests.
    struct Look {
        bool moving = false, panning = false;
        omui::Point from;
        std::uint64_t resting = 0;
        omui::Watch follows;
    };
    auto look = std::make_shared<Look>();
    auto view = omui::signal<std::optional<Camera>>(view_in(area.state));
    look->follows = omui::Watch([&studio, area_id, view, look = look.get()]() {
        (void)studio.states.get();
        if (!look->moving) view.set(view_in(held_state(studio, area_id)));
    });
    const auto rest = [&studio, area_id, view, look] {
        look->moving = false, look->resting = 0;
        const auto at = view.peek();
        keep_state(studio, area_id, "view", at ? std::format(R"({{"x":{:.3f},"y":{:.3f},"zoom":{:.5f}}})", at->x, at->y, at->zoom) : std::string());
    };
    const auto look_at = [playing, view, look, rest](const Camera& next) {
        view.set(next);
        look->moving = true;
        omui::Services* const services = playing->services();
        if (!services) return;
        if (look->resting) services->cancel(look->resting);
        look->resting = services->after(omui::seconds(0.25), rest);
    };
    // What it looks at now, and the document's size: known once it is drawn.
    const auto looks = [placed, view] { return camera_of(view.peek(), placed->document.width, placed->document.height, placed->shown.size(), placed->round); };
    auto picture = omui::painter(
        {.id = "preview." + id_of(area_id),
         .grow = 1,
         .role = omui::Role::image,
         .label = words("preview.picture", omui::Value{}.set("of", of)),
         .paint =
             [&studio, area, domain, area_id, of, placed, playing, view, look, nearness](omui::PaintContext& context) {
                 playing->in(context.services, context.node);
                 if (!placed->watch.active()) {
                     Placed* held = placed.get();
                     placed->watch = omui::Watch([&studio, area, held, view, services = &context.services, node = context.node] {
                         (void)studio.reads(area);
                         (void)view.get();
                         (void)studio.states.get();
                         (void)studio.settled.get();
                         (void)studio.missed_step.get();
                         if (held->armed) services->invalidate_paint(node);
                         held->armed = true;
                     });
                 }
                 const omui::Rect box = context.content;
                 if (box.width <= 0 || box.height <= 0) return;
                 const double time = playing->moment();
                 placed->time = time;
                 struct Telling {  // once, as this ends
                     Placed& placed;
                     omui::Services& on;
                     std::string why;
                     ~Telling() { placed.told(on, std::move(why)); }
                 } telling{*placed, context.services, {}};
                 // The domain's vectors, where it gives them: drawn by the window's renderer, at any size, on its device. A
                 // world under them takes a frame's time and more: it is the picture drawn apart; where nothing is, it is drawn
                 // on the window's device too, at the size shown; with no device, the picture.
                 auto drawing = studio.drawing(of, time, domain);
                 mlibs::rhi::Device* device = studio.apart(domain) ? nullptr : context.services.device();
                 if (drawing && (drawing->list || drawing->world) && drawing->width > 0 && drawing->height > 0 && (!drawing->world || device)) {
                     placed->look(view.peek(), box, drawing->width, drawing->height);
                     context.list.push_clip(box.intersection(placed->dest));
                     context.list.fill_rect(placed->dest, drawing->background);
                     if (drawing->world) {
                         // As large as it is shown; while a hand moves the view, what was drawn last.
                         const double pixels = std::min<double>(context.services.pixel_scale() * nearness(), largest / std::max(placed->dest.width, placed->dest.height));
                         const auto wide = static_cast<std::uint32_t>(std::max(1.0, std::ceil(placed->dest.width * pixels))),
                                    high = static_cast<std::uint32_t>(std::max(1.0, std::ceil(placed->dest.height * pixels)));
                         const bool last = look->moving && placed->picture;
                         if (last || (placed->sized(context.services, *device, wide, high) && drawing->world(*device, *placed->colour, wide, high))) {
                             // Drawn again: shown under a number that says so (a frame kept by its list sees the change).
                             if (!placed->picture) {
                                 Placed* held = placed.get();
                                 placed->picture = context.services.add_device_picture([held]() -> std::optional<mlibs::rhi::Texture> { return held->colour; });
                             } else if (!last) {
                                 placed->picture = omui::Services::picture_changed(placed->picture);
                             }
                             context.list.external_texture(placed->picture, placed->dest);
                         }
                     }
                     if (drawing->list) {
                         context.list.push_transform(mrender::Affine::translate(placed->dest.x, placed->dest.y) *
                                                     mrender::Affine::scale(static_cast<float>(placed->scale), static_cast<float>(placed->scale)));
                         context.list.append(*drawing->list);
                         context.list.pop_transform();
                     }
                     context.list.pop_clip();
                     edge(context, box.intersection(placed->dest));
                     return;
                 }
                 // Else its picture at the size it is shown at. (Of a subject that does not say how large it is, the size is that of
                 // its picture at scale 1.)
                 const auto natural = studio.extent(of, time, domain);
                 std::expected<Studio::Shown, std::string> shown;
                 if (!natural) {
                     shown = studio.shown(area_id, of, time, 1, domain);
                     if (!shown) telling.why = shown.error();
                     if (!shown || !shown->surface) return;
                 }
                 const double wide = natural ? natural->width : shown->surface->width(), high = natural ? natural->height : shown->surface->height();
                 placed->look(view.peek(), box, wide, high);
                 if (natural) {
                     // In steps of an eighth: a resize by a pixel does not draw it again.
                     const double scale = std::clamp(std::round(placed->scale * nearness() * context.services.pixel_scale() * 8) / 8, 0.125, std::max(0.125, largest / std::max(wide, high)));
                     shown = studio.shown(area_id, of, time, scale, domain, playing->on() || look->moving, playing->on() ? playing->rate() : 0);
                 }
                 if (!shown) telling.why = shown.error();
                 if (!shown || !shown->surface) return;
                 const auto& surface = shown->surface;
                 context.list.push_clip(box);
                 const mrender::ImageRef image = studio.image(area_id, context.services.images(), surface);
                 context.list.draw_image(image, {0, 0, static_cast<float>(surface->width()), static_cast<float>(surface->height())}, placed->dest);
                 context.list.pop_clip();
                 edge(context, box.intersection(placed->dest));
             },
         .on_event =
             [&studio, domain, of, placed](omui::EventContext& context, const omui::InputEvent& event) {
                 const auto* pointer = std::get_if<omui::PointerEvent>(&event);
                 if (!pointer || pointer->kind != omui::PointerKind::down || pointer->button != omui::MouseButton::left) return false;
                 const omui::Rect dest = placed->dest;
                 if (context.local.x < dest.x || context.local.y < dest.y || context.local.x >= dest.x + dest.width || context.local.y >= dest.y + dest.height) return false;
                 // The pixel pressed, in the picture's pixels at scale 1: the node that drew it is selected.
                 const double x = (context.local.x - dest.x) / placed->scale, y = (context.local.y - dest.y) / placed->scale;
                 const auto found = studio.ask(std::format(R"({{"op":"at","subject":{},"of":{},"x":{},"y":{},"time":{}}})", mlibs::quote::json(domain),
                                                           mlibs::quote::json(of), x, y, placed->time));
                 auto parsed = mlibs::json::Document::parse(found.data.empty() ? std::string_view("{}") : std::string_view(found.data), "at");
                 if (!found.done || !parsed) return false;
                 const auto address = parsed->root()["address"].text();
                 (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(domain), address ? mlibs::quote::json(*address) : std::string()));
                 context.stop();
                 return true;
             },
         .device_leaves = [&studio, placed] {
             placed->release();
             studio.device_leaves();
         }});
    // What it shows is what is there: never between two, whatever moves around it.
    picture.prop("motion", omui::Source(omui::Value(std::string("none"))));
    // Under the picture, what plays it, whether every box is shown, and how near it is seen (on a canvas that is the
    // canvas's).
    const auto controls = [=, &studio] {
        const std::string run_id = "preview." + id_of(area_id) + ".run";
        std::vector<omui::Element> more{
                omui::box({.width = measures::gap}),
                // Every box, or the chosen ones alone.
                omui::dynamic([&studio, area_id, run_id] {
                    (void)studio.states.get();
                    const bool every = read_state(held_state(studio, area_id)).root()["boxes"].boolean().value_or(false);
                    std::vector<omui::Element> out;
                    out.push_back(tool(run_id + ".boxes", "group", spoken(every ? "preview.boxes_chosen" : "preview.boxes_all"), [&studio, area_id, every] { keep_state(studio, area_id, "boxes", every ? "" : "true"); }));
                    return out;
                }),
                // How near it is looked at: pressed, the whole of it, or a unit a pixel.
                leaving(low(omui::button({.id = run_id + ".zoom", .text = omui::derive([view] {
                                      const auto at = view.get();
                                      return at ? std::format("{:.0f}%", at->zoom * 100) : words("preview.whole");
                                  }),
                                  .variant = omui::ButtonVariant::ghost,
                                  .on_activated =
                                      [view, placed, look, rest]() {
                                          view.set(view.peek() ? std::nullopt : std::optional(Camera{.x = placed->document.width / 2.0, .y = placed->document.height / 2.0, .zoom = 1}));
                                          rest();
                                      },
                                  .description = words("preview.zoom")}),
                    measures::tool, measures::gap), 1)};
        return playing->strip(std::move(more));
    };
    if (near) {
        // Seen at another nearness: a picture as sharp as it is shown now, once the camera rests.
        auto sharper = std::make_shared<omui::Watch>([near = *near, playing] {
            (void)near.get();
            if (playing->services() && playing->node()) playing->services()->invalidate_paint(playing->node());
        });
        omui::Element alone = omui::stack({.min_width = 0,
                                           .min_height = 0,
                                           .grow = 1,
                                           .on = {{"pointer_move",
                                                   [&studio, domain, of, placed, sharper](const omui::Value& args) {
                                                       const omui::Value *x = args.get("x"), *y = args.get("y");
                                                       if (!x || !y || !(placed->scale > 0)) return;
                                                       (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{},"place":[{:.2f},{:.2f}]}})", mlibs::quote::json(domain), mlibs::quote::json(of),
                                                                                    (x->as_double() - placed->dest.x) / placed->scale, (y->as_double() - placed->dest.y) / placed->scale));
                                                   }},
                                                  {"pointer_leave", [&studio](const omui::Value&) { (void)studio.ask(R"({"op":"point"})"); }}}},
                                          {std::move(picture), manipulation(studio, area, view, round, near ? std::optional(*stands) : std::nullopt, playing),
                                           // Where it cannot be drawn, why not, in the place it would have: words of one size, however near a canvas looks.
                                           omui::when([why = placed->why] { return !why.get().empty(); }, [why = placed->why, area_id, nearer = near ? std::optional(*near) : std::nullopt] {
                                               const auto as_seen = [nearer](float size) { return [nearer, size] { return nearer ? size / static_cast<float>(std::max(1e-3, nearer->get())) : size; }; };
                                               return omui::box({.padding = omui::derive([padding = as_seen(12)] { return omui::Edges(padding()); })},
                                                                {omui::text({.id = "preview." + id_of(area_id) + ".why", .text = omui::derive([why] { return why.get(); }), .style = "body", .color = "danger", .size = omui::derive(as_seen(13))})});
                                           })});
        // The document as a place: named itself, by its file, or by what is in it and has no box of its own here.
        alone.shows = [domain, whole = of.substr(0, of.rfind('@'))](const omui::Showing& asked) -> std::optional<omui::Rect> {
            const std::string_view at = asked.target.at;
            const bool inside = at.starts_with(whole) && (at.size() == whole.size() || at[whole.size()] == '/' || whole.empty());
            const bool file = !at.empty() && whole.starts_with(at) && whole.size() > at.size() && whole[at.size()] == '#';
            if (asked.target.subject != domain || asked.place || !(inside || file)) return std::nullopt;
            return asked.services.drawn_bounds(asked.node);
        };
        alone.places = [domain, whole = std::string(of.substr(0, of.rfind('@')))](const omui::NodeIn& at) {
            return std::vector<omui::DomainPlace>{{domain, whole, at.services.drawn_bounds(at.node)}};
        };
        if (played) *played = playing;
        return alone;
    }
    // The picture, and over it the boxes a person moves by hand; what plays it under them.
    return omui::column({.min_height = 0, .align = "stretch", .grow = 1, .background = "background"},
                        {// The pointer over the picture is the person's pointer (`point`): at that point of the document the area
                         // shows, or, where it names none, at the node that drew the pixel (nothing drew it: at nothing).
                         // A wheel looks nearer about the cursor, a trackpad moves the view, the middle button drags it.
                         omui::stack({.min_height = 0,
                                      .grow = 1,
                                      .on = {{"wheel",
                                              [placed, looks, look_at](const omui::Value& args) {
                                                  const auto event = omui::event_from_value(args);
                                                  const auto* turned = event ? std::get_if<omui::WheelEvent>(&*event) : nullptr;
                                                  if (!turned || placed->document.empty()) return;
                                                  Camera next = looks();
                                                  next.wheel(*turned, {turned->position.x - placed->shown.x, turned->position.y - placed->shown.y}, placed->shown.size(), farthest, nearest);
                                                  look_at(next);
                                              }},
                                             {"pointer_down",
                                              [look](const omui::Value& args) {
                                                  if (!args.get("button") || args.get("button")->as_string() != "middle") return;
                                                  look->panning = true;
                                                  look->from = {static_cast<float>(args.get("x")->as_double()), static_cast<float>(args.get("y")->as_double())};
                                              }},
                                             {"pointer_up", [look](const omui::Value&) { look->panning = false; }},
                                             {"pointer_cancel", [look](const omui::Value&) { look->panning = false; }},
                                             {"pointer_move",
                                              [&studio, domain, of, placed, look, looks, look_at](const omui::Value& args) {
                                                  const omui::Value *x = args.get("x"), *y = args.get("y");
                                                  if (look->panning && x && y) {
                                                      const omui::Point at{static_cast<float>(x->as_double()), static_cast<float>(y->as_double())};
                                                      Camera next = looks();
                                                      next.pan({at.x - look->from.x, at.y - look->from.y});
                                                      look->from = at;
                                                      return look_at(next);
                                                  }
                                                  const omui::Rect dest = placed->dest;
                                                  if (!x || !y || !(placed->scale > 0)) return;
                                                  const double across = x->as_double() - dest.x, down = y->as_double() - dest.y;
                                                  if (across < 0 || down < 0 || across >= dest.width || down >= dest.height)
                                                      return (void)studio.ask(R"({"op":"point"})");
                                                  const double px = across / placed->scale, py = down / placed->scale;
                                                  if (!of.empty())
                                                      return (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{},"place":[{:.2f},{:.2f}]}})", mlibs::quote::json(domain),
                                                                                          mlibs::quote::json(of), px, py));
                                                  const auto found = studio.ask(std::format(R"({{"op":"at","subject":{},"of":"","x":{},"y":{},"time":{}}})", mlibs::quote::json(domain),
                                                                                            px, py, placed->time));
                                                  auto parsed = mlibs::json::Document::parse(found.data.empty() ? std::string_view("{}") : std::string_view(found.data), "at");
                                                  const std::string drawn = found.done && parsed ? std::string(parsed->root()["address"].text().value_or("")) : std::string();
                                                  (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::quote::json(domain), mlibs::quote::json(drawn)));
                                              }},
                                             {"pointer_leave", [&studio](const omui::Value&) { (void)studio.ask(R"({"op":"point"})"); }}}},
                                     {std::move(picture), manipulation(studio, area, view, round, std::nullopt, playing)}),
                         controls()});
}

}  // namespace

omui::Element document(Studio& studio, const Area& area, const omui::Signal<double>& near, const omui::Signal<bool>& stands, std::shared_ptr<Playing>& playing) {
    return drawn_view(studio, area, studio.domain(area), &near, &stands, &playing);
}

omui::Element preview(Studio& studio, const Area& area) {
    // What it draws is the subject's to say: one that draws nothing here says why (a directory: name a document), and is
    // asked again as it changes, until there is something to draw.
    struct Why {
        std::string text;   // empty: it draws
        bool known = true;  // else its picture is on its way, and may still say why there is none
        bool operator==(const Why&) const = default;
    };
    const auto why = [&studio, area]() -> Why {
        const std::string domain = studio.domain(area);
        const double time = time_in(held_state(studio, area.id));
        if (studio.drawing(area.of, time, domain) || studio.extent(area.of, time, domain)) return {};
        const auto drawn = studio.shown(area.id, area.of, time, 1, domain);
        return drawn ? Why{.text = {}, .known = drawn->surface != nullptr} : Why{.text = drawn.error()};
    };
    auto none = omui::signal<Why>(omui::untracked(why));
    if (none.peek() == Why{}) return drawn_view(studio, area, studio.domain(area));
    auto waits = std::make_shared<omui::Watch>([&studio, area, why, none]() mutable {
        (void)studio.reads(area);
        (void)studio.domains.get();
        (void)studio.settled.get();
        if (none.peek() != Why{}) none.set(omui::untracked(why));
    });
    return omui::column({.min_height = 0, .align = "stretch", .grow = 1},
                        {omui::when([none, waits] { return none.get().text.empty(); }, [&studio, area] { return drawn_view(studio, area, studio.domain(area)); }),
                         omui::when([none] { return !none.get().text.empty(); },
                                    [none, id = "preview." + id_of(area.id) + ".none"] {
                                        return omui::text({.id = id, .text = omui::derive([none] { return none.get().text; }), .style = "caption", .color = "text_muted"});
                                    })});
}

}  // namespace mstudio::editors
