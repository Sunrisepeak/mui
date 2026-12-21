// mstudio.editors: the curve editor (`curves`, the plan 2026-12-21's ED1) — every easing of a node, a curve each over
// the unit square, its Bézier handles dragged (omui.ui.curve's curve_editor). An easing is a property the design
// service types `ease` (a step's, a transition's, a blend's), whatever the domain; a gesture is one write of it, the
// request its facet gives, so one drag is one entry of the kernel's history and its undo the domain's own inverse.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import omui.ui.curve;

namespace mstudio::editors {

namespace {

// An easing shown: its property, the request that writes it, and whether it is the domain's default (no value).
struct Easing {
    std::string property, write;
    bool fallback = false;
};

// A property's name as a curve's id: letters, digits and `_` (`blend.ease` → `blend_ease`).
std::string curve_id(std::string_view name) {
    std::string out;
    for (const char c : name) out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return out.empty() ? std::string("ease") : out;
}

// An easing as it is written: a Bézier's controls to four decimals (a ten-thousandth of the square: finer than a
// pixel at any size an editor shows), so a drag writes `cubic-bezier(0.3333, 0, 0.6667, 1)`, not its doubles.
std::string tidy(std::string_view ease) {
    constexpr std::string_view head = "cubic-bezier(";
    if (!ease.starts_with(head) || !ease.ends_with(")")) return std::string(ease);
    std::string out(head);
    std::string_view rest = ease.substr(head.size(), ease.size() - head.size() - 1);
    for (int index = 0; index < 4; ++index) {
        const auto comma = rest.find(',');
        std::string_view word = rest.substr(0, comma);
        while (!word.empty() && word.front() == ' ') word.remove_prefix(1);
        double value = 0;
        if (std::from_chars(word.data(), word.data() + word.size(), value).ec != std::errc{}) return std::string(ease);
        std::string number = std::format("{:.4f}", std::round(value * 10000) / 10000);
        while (number.contains('.') && (number.ends_with('0') || number.ends_with('.'))) number.pop_back();
        if (number == "-0") number = "0";
        out += std::format("{}{}", index ? ", " : "", number);
        if (comma == std::string_view::npos) {
            if (index != 3) return std::string(ease);
            break;
        }
        rest.remove_prefix(comma + 1);
    }
    return out + ")";
}

// The easing a curve's first key now has (what an edit made of it).
std::optional<std::string> ease_of(const omui::Value& curves, std::string_view id) {
    if (!curves.list()) return std::nullopt;
    for (const omui::Value& curve : *curves.list()) {
        const omui::Value* named = curve.get("id");
        if (!named || named->type() != omui::Value::Type::text || named->as_string() != id) continue;
        const omui::Value* keys = curve.get("keys");
        if (!keys || !keys->list() || keys->list()->empty()) return std::nullopt;
        const omui::Value* ease = keys->list()->front().get("ease");
        if (!ease || ease->type() != omui::Value::Type::text) return std::nullopt;
        return std::string(ease->as_string());
    }
    return std::nullopt;
}

}  // namespace

omui::Element curves(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    return omui::column({.id = "curves." + id_of(area_id), .padding = omui::Edges(8), .gap = 6, .grow = 1}, {omui::dynamic([&studio, area_id, of] {
        (void)studio.state.get();
        const std::vector<std::string>& selected = studio.selection.get();
        std::vector<omui::Element> out;
        const auto say = [&](std::string what, std::string_view why) {
            out.push_back(omui::text({.id = std::format("curves.{}.{}", id_of(area_id), why), .text = std::move(what), .style = "caption", .color = "text_muted"}));
        };
        // What it shows: the node the area names, else the first the person holds selected.
        const std::string at = !of.empty() ? of : selected.empty() ? std::string() : selected.front();
        const std::string domain = studio.domain();
        if (domain.empty()) {
            say("Nothing here is designed: easings come from a domain with the facet `properties`.", "none");
            return out;
        }
        if (at.empty()) {
            say("Select a node (in the outline, or a pixel of the preview): its easings show here as curves.", "empty");
            return out;
        }
        const auto reply = studio.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::json::quote(domain), mlibs::json::quote(at)));
        auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "props");
        if (!reply.done || !parsed) {
            say(reply.text.empty() ? std::string("The properties could not be read.") : reply.text, "error");
            return out;
        }
        // Each easing a curve of two keys over the unit square: what the editor draws and its handles move.
        auto shown = std::make_shared<std::map<std::string, Easing, std::less<>>>();
        omui::Value::List list;
        for (const auto& property : parsed->root()["properties"].items()) {
            if (property["type"].text() != "ease") continue;
            const std::string name = property["name"].text().value_or("");
            const auto value = property["value"].text();
            const std::string id = curve_id(name);
            (*shown)[id] = Easing{.property = name, .write = property["write"].is_null() ? std::string() : property["write"].dump(), .fallback = !value};
            omui::Value curve;
            curve.set("id", id).set("name", value ? name : name + " (its default)");
            if (property["write"].is_null()) curve.set("locked", true);
            curve.set("keys", omui::Value::List{omui::Value{}.set("at", 0.0).set("value", 0.0).set("ease", value.value_or("linear")),
                                                omui::Value{}.set("at", 1.0).set("value", 1.0)});
            list.push_back(std::move(curve));
        }
        out.push_back(omui::text({.id = std::format("curves.{}.at", id_of(area_id)), .text = at, .style = "label"}));
        if (list.empty()) {
            say(std::format("`{}` has no easing: a step's, a transition's or a blend's `ease` shows here.", at), "no-easing");
            return out;
        }
        // The first easing chosen: its controls are the ones a hand finds (the editor shows the chosen curve's).
        const std::string first = std::string(list.front().get("id")->as_string());
        out.push_back(omui::curve_editor(
            {.id = std::format("curves.{}.editor", id_of(area_id)),
             .curves = omui::Value(std::move(list)),
             .label = std::format("the easings of {}", at),
             .selected = first,
             .snap_x = 0.01,
             .snap_y = 0.01,
             // A gesture under way holds the property: an agent's write there waits until the hand lets go.
             .on_changing =
                 [&studio, domain, at, shown](std::string curve, std::string, std::string) {
                     const auto found = shown->find(curve);
                     if (found == shown->end()) return;
                     (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})", mlibs::json::quote(domain),
                                                  mlibs::json::quote(at), mlibs::json::quote(found->second.property), meng::agent::Claims::gesture_seconds));
                 },
             // An edit made: the easing written by the request its facet gave, then the hold let go.
             .on_edited =
                 [&studio, domain, at, shown](std::string curve, omui::Value curves, std::string, std::string) {
                     const auto found = shown->find(curve);
                     if (found == shown->end() || found->second.write.empty()) return;
                     if (const auto ease = ease_of(curves, curve))
                         if (const auto filled = meng::agent::fill(found->second.write, {.value = mlibs::json::quote(tidy(*ease)), .parent = {}, .address = {}, .index = {}}))
                             (void)studio.ask(*filled);
                     (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::json::quote(domain), mlibs::json::quote(at),
                                                  mlibs::json::quote(found->second.property)));
                 },
             .grow = 1}));
        return out;
    })});
}

}  // namespace mstudio::editors
