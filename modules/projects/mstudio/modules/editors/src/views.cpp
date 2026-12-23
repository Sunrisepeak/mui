// mstudio.editors: the generic editors' views — the outline and the preview (editors.cppm); the properties are
// properties.cpp's.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import omui.ui.manipulate;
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
    return omui::scroll({.id = "outline." + id_of(area_id), .grow = 1, .padding = omui::Edges(6), .label = words("outline.label")},
                        {omui::column({.gap = 2}, {omui::dynamic([&studio, area_id, of, tree] {
                             const Read& read = tree.get();
                             (void)studio.presence.get();  // who else is where: marked on their rows
                             const std::vector<std::string>& selected = studio.selection.get();
                             const std::string& domain = read.domain;
                             std::vector<omui::Element> out;
                             if (domain.empty()) {
                                 out.push_back(note(words("outline.none"), "outline." + id_of(area_id) + ".none"));
                                 return out;
                             }
                             auto parsed = mlibs::json::Document::parse(read.data.empty() ? std::string_view("{}") : std::string_view(read.data), "tree");
                             if (!read.done || !parsed) {
                                 out.push_back(note(read.error.empty() ? words("outline.error") : read.error, "outline." + id_of(area_id) + ".error"));
                                 return out;
                             }
                             for (const auto& node : parsed->root()["nodes"].items()) {
                                 const Row row{.address = node["address"].text().value_or(""),
                                               .label = node["label"].text().value_or(""),
                                               .kind = node["kind"].text().value_or(""),
                                               .depth = static_cast<std::size_t>(node["depth"].integer().value_or(1))};
                                 const bool held = std::ranges::contains(selected, row.address);
                                 const std::string address = row.address;
                                 out.push_back(omui::row({.align = "center", .on = points_at(studio, address)},
                                                         {omui::box({.width = static_cast<float>(row.depth - 1) * 14.0f}),
                                                          omui::button({.id = "outline." + id_of(area_id) + "." + id_of(row.address),
                                                                        .text = row.label,
                                                                        .variant = held ? omui::ButtonVariant::primary : omui::ButtonVariant::ghost,
                                                                        // Pressing a node selects it: the request an agent would send.
                                                                        .on_activated =
                                                                            [&studio, address] {
                                                                                (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::json::quote(studio.domain()),
                                                                                                             mlibs::json::quote(address)));
                                                                            },
                                                                        .label = std::format("{} {}", row.kind, row.label)}),
                                                          // The others here: who has it selected, who holds it and what for.
                                                          omui::presence_marks(studio.presence_at(row.address),
                                                                               "outline." + id_of(area_id) + "." + id_of(row.address) + ".marks")}));
                             }
                             if (out.empty()) out.push_back(note(words("outline.empty", omui::Value{}.set("domain", domain).set("at", of)), "outline." + id_of(area_id) + ".empty"));
                             return out;
                         })})});
}

std::vector<std::pair<std::string, omui::Handler>> points_at(Studio& studio, std::string address) {
    return {{"pointer_enter",
             [&studio, address = std::move(address)](const omui::Value&) {
                 (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::json::quote(studio.domain()), mlibs::json::quote(address)));
             }},
            {"pointer_leave", [&studio](const omui::Value&) { (void)studio.ask(R"({"op":"point"})"); }}};
}

// ── Direct manipulation over the preview (the plan 2026-12-21's ED3) ──

namespace {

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
        const auto props = studio.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::json::quote(subject), mlibs::json::quote(was.address)));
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

}  // namespace

namespace {

// Over the picture: the boxes the domain draws at the area's moment (its `space`), chosen and moved by hand as the
// person's gesture — snapped to each other's edges and centres and to the picture's — each node's move and resize
// written by the properties its box names, together in one transaction; the moved properties held from agents while
// the hand is down. A box pressed selects its node, as a pixel pressed did. None where the domain has no `space`.
omui::Element manipulation(Studio& studio, const std::string& area_id, const std::string& of) {
    auto chosen = omui::signal<std::vector<std::string>>({});
    return omui::dynamic([&studio, area_id, of, chosen] {
        (void)studio.state.get();
        (void)studio.states.get();
        std::vector<omui::Element> out;
        const std::string domain = studio.domain();
        double time = 0;
        if (const auto held = studio.states.peek().find(area_id); held != studio.states.peek().end() && !held->second.empty())
            if (auto state = mlibs::json::Document::parse(held->second, "state")) time = state->root()["time"].number().value_or(0);
        const auto natural = studio.picture(of, time, 1);
        if (domain.empty() || !natural) return out;
        const auto reply = studio.ask(std::format(R"({{"op":"space","subject":{},"of":{},"time":{}}})", mlibs::json::quote(domain), mlibs::json::quote(of), time));
        auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "space");
        if (!reply.done || !parsed) return out;
        // Each box by an id of its own (an address has `/`, which names a box's item), and its place.
        auto placed = std::make_shared<std::map<std::string, BoxPlace, std::less<>>>();
        omui::Value::List items;
        std::vector<std::string> selected;
        const std::vector<std::string>& held = studio.selection.peek();
        std::size_t index = 0;
        for (const auto& box : parsed->root()["boxes"].items()) {
            const auto at = box["box"].items();
            if (at.size() != 4) continue;
            BoxPlace place{.address = std::string(box["address"].text().value_or("")),
                           .x = at[0].number().value_or(0), .y = at[1].number().value_or(0), .width = at[2].number().value_or(0), .height = at[3].number().value_or(0),
                           .moves = {}, .sizes = {}};
            for (std::size_t axis = 0; axis < 2; ++axis) {
                place.moves[axis] = std::string(box["moves"][axis].text().value_or(""));
                place.sizes[axis] = std::string(box["sizes"][axis].text().value_or(""));
            }
            const std::string id = std::format("n{}", index++);
            omui::Value item;
            item.set("id", id).set("name", std::string(box["label"].text().value_or(place.address))).set("x", place.x).set("y", place.y).set("width", place.width).set("height", place.height);
            if (place.moves[0].empty() && place.sizes[0].empty()) item.set("locked", true);
            if (std::ranges::contains(held, place.address)) selected.push_back(id);
            items.push_back(std::move(item));
            (*placed)[id] = std::move(place);
        }
        if (items.empty()) return out;
        chosen.set(selected);
        const double width = (*natural)->width(), height = (*natural)->height();
        // Resized by hand only where the one node chosen says how.
        const bool sizable = selected.size() == 1 && !placed->at(selected.front()).sizes[0].empty();
        const auto addresses = [placed](const std::vector<std::string>& ids) {
            std::string list;
            for (const std::string& id : ids)
                if (const auto found = placed->find(id); found != placed->end()) list += std::format("{}{}", list.empty() ? "" : ",", mlibs::json::quote(found->second.address));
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
             .fit = omui::Value{}.set("width", width).set("height", height),
             .frame = omui::Value{}.set("x", 0.0).set("y", 0.0).set("width", width).set("height", height),
             .handles = sizable,
             .items = omui::Value(std::move(items)),
             .label = words("preview.boxes", omui::Value{}.set("of", of)),
             .selected = chosen,
             // An edit made: each node's properties written, together; a marquee's choice made the person's selection.
             .on_edited =
                 [&studio, domain, placed](omui::Value changes, omui::Value, std::string) {
                     auto writes = box_writes(studio, domain, *placed, changes);
                     if (!writes || writes->empty()) return;
                     const bool together = writes->size() > 1;
                     if (together) (void)studio.ask(R"({"op":"begin"})");
                     bool done = true;
                     for (const std::string& write : *writes) done = studio.ask(write).done && done;
                     if (together) (void)studio.ask(done ? std::string_view(R"({"op":"commit"})") : std::string_view(R"({"op":"discard"})"));
                 },
             // A gesture began: what it takes is the person's selection, and its properties are held meanwhile.
             .on_grab =
                 [&studio, domain, placed, addresses, properties_of, grabbed](std::vector<std::string> ids, std::string what) {
                     (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::json::quote(domain), addresses(ids)));
                     *grabbed = what == "marquee" ? std::vector<std::string>{} : ids;
                     for (const std::string& id : *grabbed)
                         for (const std::string& property : properties_of(id))
                             (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})", mlibs::json::quote(domain),
                                                          mlibs::json::quote(placed->at(id).address), mlibs::json::quote(property), meng::agent::Claims::gesture_seconds));
                 },
             .on_released =
                 [&studio, domain, placed, addresses, properties_of, grabbed, chosen](bool, std::string what) {
                     for (const std::string& id : std::exchange(*grabbed, {}))
                         for (const std::string& property : properties_of(id))
                             (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::json::quote(domain),
                                                          mlibs::json::quote(placed->at(id).address), mlibs::json::quote(property)));
                     if (what == "marquee") (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::json::quote(domain), addresses(chosen.peek())));
                 }});
        // Where the preview shows a node of what it previews: its box; a point of the document, at that point.
        boxes.shows = [domain, of, placed, width, height](const omui::Showing& asked) -> std::optional<omui::Rect> {
            if (asked.target.subject != domain) return std::nullopt;
            if (asked.place && asked.place->count == 2 && asked.target.at == of) {
                const omui::Rect area = asked.services.bounds(asked.node);
                const double fit = std::min(area.width / width, area.height / height);
                return omui::Rect{static_cast<float>(area.x + (area.width - width * fit) / 2 + asked.place->at[0] * fit),
                                  static_cast<float>(area.y + (area.height - height * fit) / 2 + asked.place->at[1] * fit), 0, 0};
            }
            for (const auto& [id, place] : *placed) {
                if (place.address != asked.target.at) continue;
                for (const auto& item : asked.services.virtual_items(asked.node))
                    if (item.id.ends_with("/" + id) && item.bounds) return omui::Rect{item.bounds->x, item.bounds->y, item.bounds->width, item.bounds->height};
            }
            return std::nullopt;
        };
        out.push_back(std::move(boxes));
        return out;
    });
}

}  // namespace

omui::Element preview(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    // What it draws is the domain's to say: one that draws nothing here says why (a directory: name a document).
    if (!studio.drawing(of, time_of(area)))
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
    // Run mode (the plan 2026-12-21's ED8): the document played on the window's clock from the moment it is at, looped
    // over its length, the moment a slider of the window shows — what an agent reads of it through the window's
    // interface, and moves to seek; paused, the moment it stopped at becomes the area's (one request).
    struct Run {
        bool playing = false;
        double from = 0, started = 0, length = 0;
        omui::Services* services = nullptr;
        omui::NodeId node{};
        std::uint64_t timer = 0;
    };
    auto run = std::make_shared<Run>();
    auto clock = omui::signal<double>(0.0);
    auto playing = omui::signal<bool>(false);
    const auto stated = [&studio, area_id] {
        const auto& held = studio.states.peek();
        const auto found = held.find(area_id);
        if (found == held.end() || found->second.empty()) return 0.0;
        auto state = mlibs::json::Document::parse(found->second, "state");
        return state ? state->root()["time"].number().value_or(0) : 0.0;
    };
    const auto moment = [stated, run, clock] { return run->playing ? clock.peek() : stated(); };
    // A frame's step of the run: the clock moved, the picture drawn again, the next step asked for while it plays — an
    // ambient timer, as a caret's blink: the window wakes for it, a run waiting for the window to settle does not.
    auto tick = std::make_shared<std::function<void()>>();
    *tick = [run, clock, weak = std::weak_ptr<std::function<void()>>(tick)] {
        run->timer = 0;
        if (!run->playing || !run->services) return;
        const double elapsed = run->services->now().count() - run->started;
        const double at = run->length > 0 ? std::fmod(run->from + elapsed, run->length) : run->from + elapsed;
        clock.set(at);
        if (run->node) run->services->invalidate_paint(run->node);
        if (auto next = weak.lock()) run->timer = run->services->ambient_after(omui::seconds(1.0 / 60.0), *next);
    };
    const auto start = [&studio, of, run, clock, playing, stated, tick](double from) {
        if (!run->services) return;
        auto timed = mlibs::json::Document::parse(studio.ask(std::format(R"({{"op":"time","subject":{},"at":{}}})", mlibs::json::quote(studio.domain()), mlibs::json::quote(of))).data,
                                                  "time");
        const double length = timed ? timed->root()["duration"].number().value_or(0) : 0;
        run->length = timed && timed->root()["ends"].boolean().value_or(false) ? length : 0;
        run->from = from, run->started = run->services->now().count(), run->playing = true;
        clock.set(from);
        playing.set(true);
        if (!run->timer) (*tick)();
    };
    const auto stop = [&studio, area_id, run, clock, playing] {
        if (!run->playing) return;
        run->playing = false;
        if (run->timer && run->services) run->services->cancel(run->timer);
        run->timer = 0;
        playing.set(false);
        for (const Area* each : areas_of(studio.workbench().layout()))
            if (each->id == area_id)
                (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{}}})", mlibs::json::quote(area_id), with_time(each->state, clock.peek())));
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
         .label = words("preview.picture", omui::Value{}.set("of", of)),
         .paint =
             [&studio, area_id, of, placed, moment, run](omui::PaintContext& context) {
                 run->services = &context.services, run->node = context.node;
                 if (!placed->watch.active()) {
                     Placed* held = placed.get();
                     placed->watch = omui::Watch([&studio, held, services = &context.services, node = context.node] {
                         (void)studio.state.get();
                         (void)studio.states.get();
                         (void)studio.settled.get();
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
                 if (drawing && (drawing->list || drawing->world) && drawing->width > 0 && drawing->height > 0 && (!drawing->world || device)) {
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
                     if (drawing->list) {
                         context.list.push_transform(mrender::Affine::translate(placed->dest.x, placed->dest.y) *
                                                     mrender::Affine::scale(static_cast<float>(fit), static_cast<float>(fit)));
                         context.list.append(*drawing->list);
                         context.list.pop_transform();
                     }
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
                 (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::json::quote(studio.domain()), address ? mlibs::json::quote(*address) : std::string()));
                 context.stop();
                 return true;
             }});
    // Run mode's controls: Play or Pause, and the moment it is at (a slider an agent reads and moves).
    const std::string run_id = "preview." + id_of(area_id) + ".run";
    auto controls = omui::row(
        {.id = run_id, .padding = omui::Edges(2, 4), .gap = 6, .align = "center"},
        {omui::button({.id = run_id + ".play",
                       .text = omui::derive([playing] { return words(playing.get() ? "preview.pause" : "preview.play"); }),
                       .variant = omui::ButtonVariant::ghost,
                       .on_activated = [run, start, stop, stated] {
                           if (run->playing) stop();
                           else start(stated());
                       }}),
         omui::slider({.id = run_id + ".moment",
                       .label = words("preview.moment", omui::Value{}.set("of", of)),
                       .max = 600.0,
                       .min = 0.0,
                       .step = 1.0 / 60.0,
                       .value = omui::derive([clock, playing, stated] { return playing.get() ? clock.get() : stated(); }),
                       .on_changed = [run, start](double time) {
                           if (run->playing) start(time);
                       },
                       .grow = 1})});
    // The picture, and over it the boxes a person moves by hand.
    return omui::column({.gap = 4, .align = "stretch", .grow = 1},
                        {std::move(marks), std::move(controls),
                         // The pointer over the picture is the person's pointer (`point`): at that point of the document the area
                         // shows, or, where it names none, at the node that drew the pixel (nothing drew it: at nothing).
                         omui::stack({.grow = 1,
                                      .on = {{"pointer_move",
                                              [&studio, of, placed](const omui::Value& args) {
                                                  const omui::Value *x = args.get("x"), *y = args.get("y");
                                                  const omui::Rect dest = placed->dest;
                                                  if (!x || !y || !(placed->scale > 0)) return;
                                                  const double across = x->as_double() - dest.x, down = y->as_double() - dest.y;
                                                  if (across < 0 || down < 0 || across >= dest.width || down >= dest.height)
                                                      return (void)studio.ask(R"({"op":"point"})");
                                                  const double px = across / placed->scale, py = down / placed->scale;
                                                  if (!of.empty())
                                                      return (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{},"place":[{:.2f},{:.2f}]}})", mlibs::json::quote(studio.domain()),
                                                                                          mlibs::json::quote(of), px, py));
                                                  const auto found = studio.ask(std::format(R"({{"op":"at","subject":{},"of":"","x":{},"y":{},"time":{}}})", mlibs::json::quote(studio.domain()),
                                                                                            px, py, placed->time));
                                                  auto parsed = mlibs::json::Document::parse(found.data.empty() ? std::string_view("{}") : std::string_view(found.data), "at");
                                                  const std::string drawn = found.done && parsed ? std::string(parsed->root()["address"].text().value_or("")) : std::string();
                                                  (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::json::quote(studio.domain()), mlibs::json::quote(drawn)));
                                              }},
                                             {"pointer_leave", [&studio](const omui::Value&) { (void)studio.ask(R"({"op":"point"})"); }}}},
                                     {std::move(picture), manipulation(studio, area_id, of)})});
}

void add_editors(Workbench& workbench) {
    workbench.add_editor({.id = "outline", .opens = {"structure"}, .plugin = {}});
    workbench.add_editor({.id = "preview", .opens = {"preview"}, .plugin = {}});
    workbench.add_editor({.id = "properties", .opens = {"properties"}, .plugin = {}});
    workbench.add_editor({.id = "curves", .opens = {"curves"}, .plugin = {}});
    workbench.add_editor({.id = "keys", .opens = {"keys"}, .plugin = {}});
    workbench.add_editor({.id = "viewport", .opens = {"world"}, .plugin = {}});
    workbench.add_editor({.id = "timeline", .opens = {"time"}, .plugin = {}});
    workbench.add_editor({.id = "console", .opens = {"log"}, .plugin = {}});
    workbench.add_editor({.id = "operations", .opens = {"operations"}, .plugin = {}});
    workbench.add_editor({.id = "source", .opens = {"sources"}, .plugin = {}});
    workbench.add_editor({.id = "history", .opens = {"changes"}, .plugin = {}});
    workbench.add_editor({.id = "commits", .opens = {"commits"}, .plugin = {}});
    workbench.add_editor({.id = "annotations", .opens = {"annotations"}, .plugin = {}});
    workbench.add_editor({.id = "participants", .opens = {"participants"}, .plugin = {}});
    workbench.add_editor({.id = "plugins", .opens = {"plugins"}, .plugin = {}});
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
    if (editor == "viewport") return viewport;
    if (editor == "timeline") return timeline;
    if (editor == "console") return console;
    if (editor == "operations") return operations;
    if (editor == "source") return source;
    if (editor == "history") return history;
    if (editor == "commits") return commits;
    if (editor == "annotations") return annotations;
    if (editor == "participants") return participants;
    if (editor == "plugins") return plugins;
    if (editor == "activity") return activity;
    // Any other type is a plugin's: its view document, or why there is none.
    return [](Studio& studio, const Area& area) { return studio.plugin_view(area); };
}

}  // namespace mstudio::editors
