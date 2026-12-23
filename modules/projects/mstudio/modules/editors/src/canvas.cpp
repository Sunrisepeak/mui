// mstudio.editors: the canvas (editors.cppm) — the layout's cards, each an editor of a type placed in the canvas's
// space, under the canvas's view: the point at its top left and its zoom (the design 2026-12-20 §8.1).
module mstudio.editors;

import std;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

// A drag under way: where it began (in the dragged thing's own units) and how far it has gone (canvas units).
struct Drag {
    bool on = false;
    double from_x = 0, from_y = 0;
    double moved_x = 0, moved_y = 0;
};

double number(const omui::Value& args, std::string_view key) {
    const omui::Value* given = args.get(key);
    return given && given->is_number() ? given->as_double() : 0;
}

void absolute(omui::Element& element, double left, double top) {
    element.prop("position", omui::Source{omui::Value(std::string("absolute")), {}, {}});
    element.prop("left", omui::Source{omui::Value(left), {}, {}});
    element.prop("top", omui::Source{omui::Value(top), {}, {}});
}

// One card: its editor laid out at the card's own size and drawn at the zoom (it does not reflow as the canvas zooms).
// Its title moves it — the card follows the hand, and one workbench.canvas.move is sent when the hand lets go — and
// expands it into an area of the window.
omui::Element card_view(Studio& studio, const Card& card, const Canvas& view, const omui::Signal<float>& pan_x, const omui::Signal<float>& pan_y) {
    const std::string id = id_of(card.id);
    const auto zoom = static_cast<float>(view.zoom);
    auto drag = std::make_shared<Drag>();
    auto shift_x = omui::signal(0.0f), shift_y = omui::signal(0.0f);
    // The pointer's place in the title's units — the card's, which are the canvas's: the card is drawn at the zoom.
    const auto follow = [drag, shift_x, shift_y, zoom](const omui::Value& args) {
        // What the card has moved already is in the title's place: added back, the hand's whole way.
        drag->moved_x = number(args, "x") - drag->from_x + drag->moved_x;
        drag->moved_y = number(args, "y") - drag->from_y + drag->moved_y;
        shift_x.set(static_cast<float>(drag->moved_x * zoom));
        shift_y.set(static_cast<float>(drag->moved_y * zoom));
    };
    omui::Element title = omui::row(
        {.id = "card." + id + ".title",
         .padding = omui::Edges(4, 8),
         .gap = 6,
         .align = "center",
         .background = "surface_variant",
         .label = words("canvas.move", omui::Value{}.set("card", card.id)),
         .on = {{"pointer_down",
                 [drag](const omui::Value& args) {
                     *drag = {.on = true, .from_x = number(args, "x"), .from_y = number(args, "y"), .moved_x = 0, .moved_y = 0};
                 }},
                {"pointer_move",
                 [drag, follow](const omui::Value& args) {
                     if (drag->on) follow(args);
                 }},
                {"pointer_up",
                 [&studio, drag, follow, shift_x, shift_y, card = card](const omui::Value& args) {
                     if (!drag->on) return;
                     follow(args);
                     drag->on = false;
                     const double x = card.x + drag->moved_x, y = card.y + drag->moved_y;
                     shift_x.set(0), shift_y.set(0);
                     if (drag->moved_x != 0 || drag->moved_y != 0)
                         (void)studio.ask(std::format(R"({{"op":"workbench.canvas.move","card":{},"x":{},"y":{}}})", mlibs::quote::json(card.id), x, y));
                 }},
                // The hand taken away (the window lost it): the card back where it was, nothing sent.
                {"pointer_cancel", [drag, shift_x, shift_y](const omui::Value&) {
                     drag->on = false;
                     shift_x.set(0), shift_y.set(0);
                 }}}},
        {omui::text({.id = "card." + id + ".name", .text = card.of.empty() ? card.editor : std::format("{} · {}", card.editor, card.of), .style = "caption"}),
         omui::spacer(),
         omui::button({.id = "card." + id + ".expand", .text = words("canvas.expand"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio, card_id = card.id] {
                           (void)studio.ask(std::format(R"({{"op":"workbench.canvas.expand","card":{}}})", mlibs::quote::json(card_id)));
                       }})});
    const Area as_area{.id = card.id, .editor = card.editor, .of = card.of, .state = card.state, .subject = card.subject};
    // A canvas on a card would hold the canvas again, without end: said instead.
    omui::Element body = card.editor == "canvas"
                             ? omui::text({.id = "card." + id + ".self", .text = words("canvas.self"), .style = "caption", .color = "text_muted"})
                             : view_of(card.editor)(studio, as_area);
    const auto plus = [](const omui::Signal<float>& one, const omui::Signal<float>& other) { return omui::derive([one, other] { return one.get() + other.get(); }); };
    omui::Element made = omui::column({.id = "card." + id,
                                       .width = static_cast<float>(card.w),
                                       .height = static_cast<float>(card.h),
                                       .background = "background",
                                       .border_color = "border",
                                       .border_width = 1,
                                       .radius = 6,
                                       .translate_x = plus(shift_x, pan_x),
                                       .translate_y = plus(shift_y, pan_y),
                                       .scale = zoom,
                                       .clip = true,
                                       .label = words("canvas.card", omui::Value{}.set("card", card.id))},
                                      {std::move(title), omui::column({.min_height = 0, .grow = 1}, {std::move(body)})});
    // Drawn at the zoom about its middle: placed so that its top left is the canvas point's place on screen.
    const double left = (card.x - view.x) * view.zoom - card.w / 2 * (1 - view.zoom);
    const double top = (card.y - view.y) * view.zoom - card.h / 2 * (1 - view.zoom);
    absolute(made, left, top);
    return made;
}

}  // namespace

omui::Element canvas(Studio& studio, const Area& area) {
    const std::string area_id = id_of(area.id);
    // Panning: the cards follow the hand, and one workbench.canvas.view is sent when it lets go.
    auto pan = std::make_shared<Drag>();
    auto pan_x = omui::signal(0.0f), pan_y = omui::signal(0.0f);
    const auto zoom_now = [&studio] { return studio.workbench().layout().canvas.zoom; };
    const auto view_to = [&studio](double x, double y, double zoom) {
        (void)studio.ask(std::format(R"({{"op":"workbench.canvas.view","x":{},"y":{},"zoom":{}}})", x, y, zoom));
    };
    omui::Element ground = omui::box(
        {.id = "canvas." + area_id + ".ground",
         .label = words("canvas.ground"),
         .on = {{"pointer_down",
                 [pan](const omui::Value& args) { *pan = {.on = true, .from_x = number(args, "x"), .from_y = number(args, "y"), .moved_x = 0, .moved_y = 0}; }},
                {"pointer_move",
                 [pan, pan_x, pan_y](const omui::Value& args) {
                     if (!pan->on) return;
                     pan->moved_x = number(args, "x") - pan->from_x, pan->moved_y = number(args, "y") - pan->from_y;
                     pan_x.set(static_cast<float>(pan->moved_x)), pan_y.set(static_cast<float>(pan->moved_y));
                 }},
                {"pointer_up", [&studio, pan, pan_x, pan_y, view_to](const omui::Value& args) {
                     if (!pan->on) return;
                     pan->on = false;
                     const double moved_x = number(args, "x") - pan->from_x, moved_y = number(args, "y") - pan->from_y;
                     pan_x.set(0), pan_y.set(0);
                     if (moved_x == 0 && moved_y == 0) return;
                     const Canvas& now = studio.workbench().layout().canvas;
                     view_to(now.x - moved_x / now.zoom, now.y - moved_y / now.zoom, now.zoom);
                 }},
                {"pointer_cancel", [pan, pan_x, pan_y](const omui::Value&) {
                     pan->on = false;
                     pan_x.set(0), pan_y.set(0);
                 }}}});
    absolute(ground, 0, 0);
    ground.prop("right", omui::Source{omui::Value(0.0), {}, {}});
    ground.prop("bottom", omui::Source{omui::Value(0.0), {}, {}});
    // The zoom, about the view's top left: nearer, farther, as it is.
    const auto zoom_by = [&studio, view_to](double factor) {
        const Canvas& now = studio.workbench().layout().canvas;
        view_to(now.x, now.y, std::clamp(now.zoom * factor, 0.125, 8.0));
    };
    omui::Element tools = omui::row({.id = "canvas." + area_id + ".tools", .padding = omui::Edges(4), .gap = 4, .align = "center", .background = "surface", .radius = 6},
                                    {omui::button({.id = "canvas." + area_id + ".farther", .text = spoken("canvas.farther"), .variant = omui::ButtonVariant::ghost, .on_activated = [zoom_by] { zoom_by(0.8); }}),
                                     omui::text({.id = "canvas." + area_id + ".zoom",
                                                 .text = omui::derive([&studio, zoom_now] {
                                                     (void)studio.layout.get();
                                                     return std::format("{}%", static_cast<int>(std::lround(zoom_now() * 100)));
                                                 }),
                                                 .style = "caption"}),
                                     omui::button({.id = "canvas." + area_id + ".nearer", .text = spoken("canvas.nearer"), .variant = omui::ButtonVariant::ghost, .on_activated = [zoom_by] { zoom_by(1.25); }})});
    absolute(tools, 8, 8);
    return omui::box({.id = "canvas." + area_id, .min_width = 0, .min_height = 0, .grow = 1, .background = "surface_variant", .clip = true, .label = words("canvas.label")},
                     {std::move(ground), omui::dynamic([&studio, area_id, pan_x, pan_y] {
                          (void)studio.layout.get();  // the cards and the view are the layout's
                          const Canvas& view = studio.workbench().layout().canvas;
                          std::vector<omui::Element> out;
                          for (const Card& card : view.cards) out.push_back(card_view(studio, card, view, pan_x, pan_y));
                          if (view.cards.empty()) {
                              omui::Element none = omui::text({.id = "canvas." + area_id + ".none",
                                                               .text = words("canvas.none"),
                                                               .style = "caption",
                                                               .color = "text_muted"});
                              absolute(none, 12, 56);
                              out.push_back(std::move(none));
                          }
                          return out;
                      }),
                      std::move(tools)});
}

}  // namespace mstudio::editors
