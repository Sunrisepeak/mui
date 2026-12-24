// An application's own bar through the SDK (design §8): headless it is the first row of the content, without window
// buttons, and the window.* verbs still speak to a window; asked for the interface's frame, the buttons sit over the
// room the bar keeps clear. A view document reads that room by a provided signal of the window's.
import std;

import omui;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// What a run saw of its window as it ended.
struct Seen {
    Rect bar, tools, main;
    bool close = false, named = false, verbs = false;
};

Seen run_with_bar(std::string window_option) {
    Seen seen;
    AppSpec app;
    app.id = "sdk-window-bar";
    app.title = "Bar";
    app.size = {640, 360};
    app.view = [] { return column({}, {text({.id = "body", .text = "Milk"})}); };
    app.bar = [] { return row({.id = "tools", .shrink = 0.0f}, {text({.id = "name", .text = "Notes"}), box({.width = 900, .shrink = 0.0f})}); };
    app.teardown = [&seen](Runtime& rt) {
        if (const NodeId bar = rt.find("window/bar"); rt.valid(bar)) seen.bar = rt.bounds(bar);
        if (const NodeId tools = rt.find("window/bar/tools"); rt.valid(tools)) seen.tools = rt.bounds(tools);
        seen.main = rt.bounds(rt.find("main"));
        seen.close = rt.valid(rt.find("window/controls/close"));
        seen.named = rt.valid(rt.find("window/bar/tools/name"));
        seen.verbs = rt.verbs().find("window.minimize") != nullptr && rt.verbs().find("window.menu") != nullptr;
    };
    RunOptions options;
    options.headless = true;
    options.agent = false;
    options.window = std::move(window_option);
    expect(run(std::move(app), options) == 0);
    return seen;
}

}  // namespace

static UTest cases{"sdk.window_bar", [] {
    "an application's bar is the first row of a headless run, without window buttons"_test = [] {
        const Seen seen = run_with_bar("");
        expect(seen.named) << "the bar's nodes are the slot window's";
        expect(seen.bar.x == 0 && seen.bar.y == 0 && seen.bar.width == 640 && seen.bar.height == 36) << std::format("{} {}", seen.bar.width, seen.bar.height);
        expect(seen.tools.width == 640) << "never wider than its window: " << seen.tools.width;
        expect(seen.main.y == 36) << seen.main.y;
        expect(!seen.close && seen.verbs) << "no buttons, and the verbs have a window";
    };

    "asked for the interface's frame, the bar is its title bar"_test = [] {
        const Seen seen = run_with_bar("framework");
        expect(seen.close && seen.named);
        expect(seen.bar.x == 16 && seen.bar.y == 16 && seen.main.y == 52) << std::format("{} {}", seen.bar.y, seen.main.y);
    };

    "a view document keeps clear of the window's buttons by a provided signal of the window's"_test = [] {
        HeadlessOptions size;
        size.size = {320, 120};
        Headless h(size);
        const std::string text = R"j({"omui": "0.1", "view": {"signals": {"room": {"type": "map", "provided": true}},
            "root": {"type": "row", "children": [{"type": "box", "id": "keep", "props": {"width": {"expr": "room.end"}}}]}}})j";
        const viewdoc::LoadOptions given{.provide = [](std::string_view name) -> std::optional<Signal<Value>> {
            if (name == "room") return window().bar_room;
            return std::nullopt;
        }};
        auto view = viewdoc::View::load(h.runtime(), text, given);
        expect(fatal(view.has_value())) << (view ? std::string() : view.error().front().text());
        view->mount(h.runtime(), "main");
        window().set_bar_room(0, 138);
        h.settle();
        expect(h.runtime().bounds(h.runtime().find("main/keep")).width == 138) << h.runtime().bounds(h.runtime().find("main/keep")).width;
        window().set_bar_room(0, 0);
        h.settle();
        expect(h.runtime().bounds(h.runtime().find("main/keep")).width == 0) << "as the window changes, the document follows";
    };
}};
