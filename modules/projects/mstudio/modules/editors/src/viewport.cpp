// mstudio.editors: the 3D viewport (`viewport`, the plan 2026-12-21's ED4) — the nodes a world places in three
// dimensions (the design service's facet `world`), seen through omui.ui.viewport. A press on a pixel selects the node
// that drew it. A handle's drag is the kernel's `place` of the node — the requests its placement names, in one
// transaction — so a drag is one batch of the kernel's history and one undo. Whatever the domain is, the editor reads
// it as an agent does and writes it only by its catalog, as an agent's `place` would.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import omui.ui.viewport;
import mlibs.quote;

namespace mstudio::editors {

namespace {

// A placement as it was read: its node, what writes it, its size and the size it is shown at (an axis of no size —
// a flat surface — shown at 1: a viewport scales by no 0); a resize writes the scale times the size's change.
struct Placed {
    std::string address, moves, turns, sizes;
    std::array<double, 3> position{}, size{1, 1, 1}, shown{1, 1, 1};
    std::array<double, 4> rotation{0, 0, 0, 1};
};

// An object's id in the viewport: the node's address with what is not a letter, a digit, `-` or `_` made `_`, so
// `bounce/world/crate` is `bounce_world_crate`; unique as the addresses are, with a number where two would meet.
std::string object_id(std::string_view address, const std::map<std::string, Placed, std::less<>>& taken) {
    std::string out;
    for (const char c : address) out += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ? c : '_';
    if (out.empty()) out = "node";
    std::string id = out;
    for (int count = 2; taken.contains(id); ++count) id = std::format("{}_{}", out, count);
    return id;
}

template <std::size_t N>
std::optional<std::array<double, N>> numbers(const mlibs::json::Node& list) {
    const auto items = list.items();
    if (items.size() != N) return std::nullopt;
    std::array<double, N> out{};
    for (std::size_t index = 0; index < N; ++index) {
        const auto number = items[index].number();
        if (!number || !std::isfinite(*number)) return std::nullopt;
        out[index] = *number;
    }
    return out;
}

template <std::size_t N>
omui::Value value_of(const std::array<double, N>& values) {
    omui::Value::List out;
    for (const double value : values) out.emplace_back(value);
    return omui::Value(std::move(out));
}

template <std::size_t N>
std::optional<std::array<double, N>> read_value(const omui::Value* value) {
    if (!value || !value->list() || value->list()->size() != N) return std::nullopt;
    std::array<double, N> out{};
    for (std::size_t index = 0; index < N; ++index) {
        const omui::Value& item = (*value->list())[index];
        if (item.type() != omui::Value::Type::real && item.type() != omui::Value::Type::integer) return std::nullopt;
        out[index] = item.as_double();
    }
    return out;
}

// A number as JSON, to six significant digits: a drag writes `0.25`, not its float's tail.
std::string json_number(double value) {
    std::string number = std::format("{:.6g}", value);
    return number == "-0" ? std::string("0") : number;
}
std::string json_numbers(std::span<const double> values) {
    std::string out = "[";
    for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{}", index ? "," : "", json_number(values[index]));
    return out + "]";
}

// Whether two values differ by more than a float's step: the viewport keeps its scene in floats.
bool differ(std::span<const double> one, std::span<const double> other) {
    for (std::size_t index = 0; index < one.size(); ++index)
        if (std::abs(one[index] - other[index]) > 1e-6 * std::max(1.0, std::abs(one[index]))) return true;
    return false;
}

}  // namespace

omui::Element viewport(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    return omui::column({.id = "viewport." + id_of(area_id), .padding = omui::Edges(8), .gap = 6, .grow = 1}, {omui::dynamic([&studio, area_id, of] {
        (void)studio.state.get();
        const std::vector<std::string>& selected = studio.selection.get();
        std::vector<omui::Element> out;
        const auto say = [&](std::string what, std::string_view why) {
            out.push_back(omui::text({.id = std::format("viewport.{}.{}", id_of(area_id), why), .text = std::move(what), .style = "caption", .color = "text_muted"}));
        };
        const std::string domain = studio.domain();
        if (domain.empty()) {
            say(words("viewport.none"), "none");
            return out;
        }
        if (of.empty()) {
            say(words("viewport.empty"), "empty");
            return out;
        }
        // The moment the area shows (its state's `time`), as the preview's.
        double time = 0;
        if (const auto state = studio.states.peek().find(area_id); state != studio.states.peek().end())
            if (auto parsed = mlibs::json::Document::parse(state->second, "state")) time = parsed->root()["time"].number().value_or(0);
        const auto reply = studio.ask(std::format(R"({{"op":"space","subject":{},"of":{},"time":{},"dimensions":3}})", mlibs::quote::json(domain), mlibs::quote::json(of), time));
        auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "space");
        if (!reply.done || !parsed) {
            say(reply.text.empty() ? words("properties.error") : reply.text, "error");
            return out;
        }
        // The world as the viewport's scene: each placement an object, its shape a unit mesh of its size.
        auto shown = std::make_shared<std::map<std::string, Placed, std::less<>>>();
        omui::Value::List objects;
        std::string chosen;
        for (const auto& placement : parsed->root()["placements"].items()) {
            Placed placed{.address = placement["address"].text().value_or(""),
                          .moves = placement["moves"].text().value_or(""),
                          .turns = placement["turns"].text().value_or(""),
                          .sizes = placement["sizes"].text().value_or("")};
            placed.position = numbers<3>(placement["position"]).value_or(placed.position);
            placed.size = numbers<3>(placement["size"]).value_or(placed.size);
            for (std::size_t axis = 0; axis < 3; ++axis) placed.shown[axis] = placed.size[axis] > 1e-9 ? placed.size[axis] : 1;
            placed.rotation = numbers<4>(placement["rotation"]).value_or(placed.rotation);
            const std::string id = object_id(placed.address, *shown);
            omui::Value object;
            object.set("id", id).set("name", placement["label"].text().value_or(placed.address)).set("mesh", placement["shape"].text().value_or("box"));
            object.set("position", value_of(placed.position)).set("rotation", value_of(placed.rotation)).set("scale", value_of(placed.shown));
            if (const auto colour = numbers<3>(placement["colour"])) object.set("colour", value_of(*colour));
            // What no request moves, turns or sizes is shown, not taken by hand.
            if (placed.moves.empty() && placed.turns.empty() && placed.sizes.empty()) object.set("locked", true);
            if (chosen.empty() && !selected.empty() && std::ranges::contains(selected, placed.address)) chosen = "object." + id;
            objects.push_back(std::move(object));
            shown->emplace(id, std::move(placed));
        }
        out.push_back(omui::text({.id = std::format("viewport.{}.of", id_of(area_id)), .text = of, .style = "label"}));
        if (objects.empty()) {
            say(words("viewport.no_placement", omui::Value{}.set("of", of)), "no-placement");
            return out;
        }
        omui::Element view = omui::scene_viewport({.id = std::format("viewport.{}.view", id_of(area_id)),
                                                   .label = words("viewport.label", omui::Value{}.set("of", of)),
                                                   .scene = omui::Value{}.set("objects", omui::Value(std::move(objects))),
                                                   .selected = chosen});
        // Where the viewport shows a node of the world: the object that stands for it.
        view.shows = [domain, shown](const omui::Showing& asked) -> std::optional<omui::Rect> {
            if (asked.target.subject != domain) return std::nullopt;
            for (const auto& [id, placed] : *shown) {
                if (placed.address != asked.target.at) continue;
                for (const auto& item : asked.services.virtual_items(asked.node))
                    if (item.id.ends_with("/object." + id) && item.bounds) return omui::Rect{item.bounds->x, item.bounds->y, item.bounds->width, item.bounds->height};
            }
            return std::nullopt;
        };
        // A gesture under way holds the node: an agent's write there waits until the hand lets go.
        view.on("changing", [&studio, domain, shown](const omui::Value& event) {
            const omui::Value* item = event.get("item");
            const std::string object = item && item->type() == omui::Value::Type::text ? std::string(item->as_string()) : std::string();
            const auto found = shown->find(object.starts_with("object.") ? std::string_view(object).substr(7) : std::string_view(object));
            if (found == shown->end()) return;
            (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"intent":"moving it","seconds":{}}})", mlibs::quote::json(domain),
                                         mlibs::quote::json(found->second.address), meng::agent::Claims::gesture_seconds));
        });
        // An edit made: the node's place, turn and size written by their properties' requests, in one transaction.
        view.on("edited", [&studio, domain, world = of, shown](const omui::Value& event) {
            const omui::Value* scene = event.get("scene");
            const omui::Value* list = scene ? scene->get("objects") : nullptr;
            if (!list || !list->list()) return;
            // The object the edit names (`object.<id>`); none: whichever differ from what was read.
            const omui::Value* item = event.get("item");
            const std::string edited = item && item->type() == omui::Value::Type::text ? std::string(item->as_string()) : std::string();
            const std::string_view only = edited.starts_with("object.") ? std::string_view(edited).substr(7) : std::string_view(edited);
            for (const omui::Value& object : *list->list()) {
                const omui::Value* named = object.get("id");
                if (!named || named->type() != omui::Value::Type::text || (!only.empty() && named->as_string() != only)) continue;
                const auto found = shown->find(named->as_string());
                if (found == shown->end()) continue;
                const Placed& was = found->second;
                const auto position = read_value<3>(object.get("position"));
                const auto rotation = read_value<4>(object.get("rotation"));
                const auto size = read_value<3>(object.get("scale"));
                // What changed, placed by the kernel's `place`: the requests the placement names, in one transaction.
                std::string parts;
                if (!was.moves.empty() && position && differ(*position, was.position)) parts += ",\"position\":" + json_numbers(*position);
                if (!was.turns.empty() && rotation && differ(*rotation, was.rotation)) parts += ",\"rotation\":" + json_numbers(*rotation);
                if (!was.sizes.empty() && size && differ(*size, was.shown)) {
                    std::array<double, 3> real = *size;
                    for (std::size_t axis = 0; axis < 3; ++axis)
                        if (was.size[axis] <= 1e-9) real[axis] = 0;  // an axis of no size, shown at 1, stays as it is
                    parts += ",\"size\":" + json_numbers(real);
                }
                if (!parts.empty())
                    (void)studio.ask(std::format(R"({{"op":"place","subject":{},"of":{},"at":{}{}}})", mlibs::quote::json(domain), mlibs::quote::json(world),
                                                 mlibs::quote::json(was.address), parts));
                (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{}}})", mlibs::quote::json(domain), mlibs::quote::json(was.address)));
            }
        });
        // The pointer over an object is the person's pointer at its node (`point`), for the others to see.
        view.on("hovered", [&studio, shown](const omui::Value& event) {
            const omui::Value* item = event.get("item");
            const std::string object = item && item->type() == omui::Value::Type::text ? std::string(item->as_string()) : std::string();
            const auto found = shown->find(object.starts_with("object.") ? std::string_view(object).substr(7) : std::string_view(object));
            (void)studio.ask(found == shown->end() ? std::string(R"({"op":"point"})")
                                                   : std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::quote::json(studio.domain()), mlibs::quote::json(found->second.address)));
        });
        // A press on a pixel: the node that drew it is the person's selection (the background: none).
        view.on("picked", [&studio, shown](const omui::Value& event) {
            const omui::Value* item = event.get("item");
            const std::string object = item && item->type() == omui::Value::Type::text ? std::string(item->as_string()) : std::string();
            const auto found = shown->find(object.starts_with("object.") ? std::string_view(object).substr(7) : std::string_view(object));
            (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(studio.domain()),
                                         found == shown->end() ? std::string() : mlibs::quote::json(found->second.address)));
        });
        out.push_back(omui::box({.id = std::format("viewport.{}.frame", id_of(area_id)), .min_height = 160, .grow = 1}, {std::move(view)}));
        return out;
    })});
}

}  // namespace mstudio::editors
