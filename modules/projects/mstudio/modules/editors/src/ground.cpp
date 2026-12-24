// mstudio.editors: the ground of the main window and what lies over it (editors.cppm, D-491) — the canvas, or the
// interface of the designer that was entered: what is worked on fills the window, and over either lie the same few
// panels, each for as long as it says something: the properties of what is chosen, an editor asked for, what plays.
module mstudio.editors;

import std;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;

namespace mstudio::editors {

namespace {

using mlibs::quote::json;

omui::Element placed(omui::Element what, std::initializer_list<std::pair<std::string_view, double>> sides) {
    what.prop("position", omui::Source(omui::Value(std::string("absolute"))));
    for (const auto& [side, by] : sides) what.prop(std::string(side), omui::Source(omui::Value(by)));
    return what;
}

// A panel over the ground, at its left or right: its name, a button that closes it (and one that makes it an area, where
// there is `pin`), and what it holds, scrolled where it is taller than there is room for.
omui::Element panel_over(const std::string& id, std::string_view side, std::string title, std::function<void()> close, std::function<void()> pin, omui::Element body) {
    std::vector<omui::Element> head{omui::text({.text = title, .style = "label", .wrap = false}), omui::spacer()};
    if (pin) head.push_back(tool(id + ".pin", "split_right", spoken("canvas.pin"), std::move(pin)));
    head.push_back(tool(id + ".close", "close", spoken("area.close"), std::move(close)));
    omui::Element out = omui::column({.id = id, .width = 320, .min_height = 0, .background = "surface", .border_color = "border", .border_width = 1, .radius = 10, .shadow = "lg", .clip = true, .label = title},
                                     {omui::row({.height = 30, .padding = omui::Edges(omui::Insets{0, 4, 0, 12}), .align = "center", .shrink = 0.0f}, std::move(head)), std::move(body)});
    out.prop("position", omui::Source(omui::Value(std::string("absolute")))).prop(std::string(side), omui::Source(omui::Value(12.0))).prop("top", omui::Source(omui::Value(12.0)))
        .prop("max_height", omui::Source(omui::Value(std::string("70%"))));
    return out;
}

// What plays the document a designer is entered at, kept with its area; none where it has no length.
struct Entered {
    std::shared_ptr<Playing> playing;
    std::string subject, of;
};

}  // namespace

omui::Element over_ground(Studio& studio, const std::string& id, std::function<std::shared_ptr<Playing>()> playing) {
    omui::Element over = omui::box({.id = id + ".over", .min_width = 0, .min_height = 0},
                     {// What is chosen, by its properties, for as long as something is.
                      omui::when([&studio] { return !studio.selection.get().empty(); }, [&studio, id] {
                          return panel_over(id + ".about", "right", words("editor.properties"), [&studio] { (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[]}})", json(studio.designing.peek()))); }, {},
                                            properties(studio, {.id = "properties:canvas", .editor = "properties", .of = {}, .state = {}, .subject = {}}));
                      }),
                      // An editor asked for, at the other side; pinned, an area beside it.
                      omui::dynamic([&studio, id] {
                          std::vector<omui::Element> out;
                          const std::string editor = studio.floating.get();
                          if (editor.empty()) return out;
                          const auto pin = [&studio, editor] {
                              studio.floating.set(std::string());
                              (void)studio.ask(std::format(R"({{"op":"workbench.area.open","editor":{},"side":"right"}})", json(editor)));
                          };
                          out.push_back(panel_over(id + ".floating", "left", editor_name(editor), [&studio] { studio.floating.set(std::string()); }, pin,
                                                   view_of(editor)(studio, {.id = "floating", .editor = editor, .of = {}, .state = {}, .subject = {}})));
                          return out;
                      }),
                      // What plays what is there, along its foot, where that has a length.
                      omui::dynamic([id, playing = std::move(playing)] {
                          std::vector<omui::Element> out;
                          if (const auto plays = playing())
                              out.push_back(placed(omui::column({.id = id + ".plays", .width = 420, .background = "surface", .border_color = "border", .border_width = 1, .radius = 8, .clip = true}, {plays->strip()}),
                                                   {{"left", 12}, {"bottom", 12}}));
                          return out;
                      })});
    over.prop("pointer_events", omui::Source(omui::Value(std::string("children"))));
    return placed(std::move(over), {{"left", 0}, {"top", 0}, {"right", 0}, {"bottom", 0}});
}

omui::Element designer_ground(Studio& studio, omui::Element areas) {
    // The document it was entered at: that of its first area that says one.
    const Area* at = nullptr;
    bool played = false;  // by an area of its own (a preview has what plays it under it)
    for (const Area* each : areas_of(studio.workbench().layout())) {
        if (!at && !each->of.empty()) at = each;
        played = played || each->editor == "preview";
    }
    std::shared_ptr<Playing> playing;
    if (at && !played) {
        auto entered = studio.kept<Entered>(*at);
        const std::string subject = studio.domain(*at);
        if (!entered->playing || entered->subject != subject || entered->of != at->of) *entered = {std::make_shared<Playing>(studio, *at, subject), subject, at->of};
        if (omui::Services* const services = studio.services()) entered->playing->in(*services);
        const auto answer = studio.ask(std::format(R"({{"op":"time","subject":{},"at":{}}})", json(subject), json(at->of)));
        const auto timed = mlibs::json::Document::parse(answer.data.empty() ? std::string_view("{}") : std::string_view(answer.data), "time");
        if (answer.done && timed && timed->root()["duration"].number().value_or(0) > 0) playing = entered->playing;
    }
    studio.entered = playing;
    return omui::box({.id = "designer", .min_width = 0, .min_height = 0, .grow = 1, .clip = true}, {std::move(areas), over_ground(studio, "designer", [playing] { return playing; })});
}

}  // namespace mstudio::editors
