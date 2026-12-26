// A widget's own window (`check states-window NAME`): the widget with a fixed document, in an application that serves
// it at its agent endpoint — the pictures of the widgets no designer shows as they are.
module mstudio.devtools.states;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import omui;
import omui.ui.curve;
import omui.ui.graph;
import omui.ui.manipulate;
import omui.ui.timeline;
import omui.ui.viewport;

namespace mstudio::devtools::states {

namespace {

using omui::Value;

Value list(std::initializer_list<double> numbers) {
    Value::List out;
    for (const double number : numbers) out.emplace_back(number);
    return Value(std::move(out));
}

Value key(double at, double value, std::string_view ease = {}) {
    Value one;
    one.set("at", at).set("value", value);
    if (!ease.empty()) one.set("ease", std::string(ease));
    return one;
}

omui::Element curve_window() {
    Value curves = Value::List{
        Value{}.set("id", "ease").set("name", "Ease").set("keys", Value::List{key(0, 0, "cubic-bezier(0.2, 0, 0, 1)"), key(1, 1)}),
        Value{}.set("id", "fade").set("name", "Fade").set("keys", Value::List{key(0, 0, "out_cubic"), key(0.5, 1), key(1, 0.2)}),
    };
    return omui::curve_editor({.id = "w", .curves = std::move(curves), .height = 420});
}

omui::Element graph_window() {
    const auto node = [](std::string id, double x, double y) { return Value{}.set("id", id).set("label", id).set("at", list({x, y})); };
    const auto edge = [](std::string id, std::string from, std::string to) { return Value{}.set("id", std::move(id)).set("from", std::move(from)).set("to", std::move(to)); };
    Value graph = Value{}
                      .set("nodes", Value::List{node("idle", 0, 0), node("hover", 220, 0), node("pressed", 220, 120)})
                      .set("edges", Value::List{edge("e1", "idle", "hover"), edge("e2", "hover", "pressed"), edge("e3", "pressed", "idle")});
    return omui::graph_editor({.id = "w", .flow = "down", .graph = std::move(graph), .x = 160, .y = 80, .zoom = 1, .height = 420});
}

Value rows() {
    return Value::List{
        Value{}.set("id", "opacity").set("name", "Opacity").set("keys", Value::List{key(0, 0), key(0.5, 1, "out_cubic"), key(2, 1)}),
        Value{}.set("id", "x").set("keys", Value::List{key(0.5, 0), key(1.5, 100)}),
        Value{}.set("id", "bg").set("name", "Background").set("locked", true).set("keys", Value::List{key(1, 0)}),
    };
}

omui::Element dope_window() { return omui::dope_sheet({.id = "w", .rows = rows(), .height = 160}); }

omui::Element timeline_window() {
    constexpr std::string_view promo = R"({"$format": "timeline@1", "timeline": {"rate": 30, "tracks": [
        {"name": "picture", "kind": "video", "clips": [{"name": "title", "at": 0, "length": 2}, {"name": "tour", "at": 2, "length": 1.5}]},
        {"name": "music", "kind": "audio", "clips": [{"name": "theme", "at": 0, "length": 3.5}]}]}})";
    return omui::timeline_editor({.id = "w", .document = std::string(promo), .zoom = 150});
}

omui::Element manipulator_window() {
    const auto box = [](std::string id, double x, double y, double width, double height) {
        return Value{}.set("id", std::move(id)).set("x", x).set("y", y).set("width", width).set("height", height);
    };
    return omui::manipulator({.id = "w", .frame = Value{}.set("x", 20).set("y", 20).set("width", 520).set("height", 320),
                              .items = Value::List{box("a", 60, 60, 140, 90), box("b", 260, 80, 120, 70), box("c", 140, 220, 100, 70)}, .height = 400});
}

omui::Element brush_window() {
    Value points = Value::List{list({0, 0, 1}), list({100, 0, 0}), list({100, 40, 0}), list({0, 40, 1})};
    Value bone = Value{}.set("from", list({0, 20})).set("to", list({100, 20})).set("strong", true);
    return omui::point_brush({.id = "w", .lines = Value::List{std::move(bone)}, .points = std::move(points), .radius = 16, .strength = 1,
                              .triangles = list({0, 1, 2, 0, 2, 3}), .view = Value{}.set("x", -20).set("y", -20).set("width", 140).set("height", 80), .height = 320});
}

omui::Element viewport_window() {
    const auto object = [](std::string id, std::string mesh, double x, double y, double z, double r, double g, double b) {
        return Value{}.set("id", std::move(id)).set("mesh", std::move(mesh)).set("position", list({x, y, z})).set("colour", list({r, g, b}));
    };
    Value scene = Value{}.set("objects", Value::List{object("crate", "box", 0, 0.5, 0, 0.8, 0.25, 0.2), object("ball", "sphere", 2.2, 0.5, 0.4, 0.2, 0.45, 0.85),
                                                     object("post", "cylinder", -2.2, 0.5, -1, 0.9, 0.75, 0.25)});
    return omui::scene_viewport({.id = "w", .distance = 9, .pitch = 25, .scene = std::move(scene), .snap = 0.25, .tool = "translate", .yaw = 35, .height = 420});
}

struct Widget {
    std::string_view name;
    omui::Element (*make)();
};
constexpr std::array<Widget, 7> widgets{{{"curve", curve_window},
                                         {"graph", graph_window},
                                         {"dope_sheet", dope_window},
                                         {"timeline", timeline_window},
                                         {"manipulator", manipulator_window},
                                         {"point_brush", brush_window},
                                         {"viewport", viewport_window}}};

}  // namespace

mcpplibs::cmdline::App window_command() {
    namespace cmd = mcpplibs::cmdline;
    return cmd::App("states-window")
        .description("A widget's own window with a fixed document, served at its endpoint (what `check states` starts)")
        .arg(cmd::Arg("widget").required().help("curve, graph, dope_sheet, timeline, manipulator, point_brush or viewport"))
        .option(cmd::Option("agent-dir").takes_value().value_name("DIR").help("where its endpoint is described"))
        .option(cmd::Option("no-devices").help("take no input from the system's devices, as `mstudio open` has it"));
}

int window(const mcpplibs::cmdline::ParsedArgs& given) {
    const std::string asked = given.value("widget").value_or("");
    const auto widget = std::ranges::find(widgets, asked, &Widget::name);
    if (widget == widgets.end()) {
        std::cerr << std::format("mstudio-devtools check states-window: no widget `{}`\n", asked);
        return 2;
    }
    omui::AppSpec spec;
    spec.id = "dev.mstudio.states";
    spec.title = std::format("states: {}", widget->name);
    spec.size = {960, 640};  // room for the tallest of them
    spec.view = [make = widget->make] { return omui::column({.id = "page", .padding = 16, .background = "background"}, {make()}); };
    omui::RunOptions options;
    options.devices = !given.is_flag_set("no-devices");
    options.agent_mode = omui::AgentMode::development;  // it takes the check's input as a person's, however it was built
    if (const auto directory = given.value("agent-dir")) options.agent_dir = mcpplibs::os::fs::from_utf8(*directory);
    return omui::run(std::move(spec), options);
}

}  // namespace mstudio::devtools::states
