// The framework's own window frame (D-75) as a person, an agent and a host
// meet it: in a native window only its content; framework-drawn, a frame
// whose title bar moves the window and whose edges resize it, whose buttons
// and actions are the window.* verbs, that follows the window's state
// (maximized: no shadow, a restore button), names its buttons in the
// person's language, and draws the same pixels on every platform. An
// application's own bar is its title bar: from edge to edge, the buttons over
// the room it keeps clear, its empty parts moving the window and what can be
// operated in it operated.
import std;
import mlibs.text.harfbuzz;

import omui.ui.base;
import omui.ui.window;
import omui.host.headless;
import mlibs.i18n.cldr;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// A host's side of the window, recording what it was asked.
struct FakeHost final : WindowHost {
    bool                     framework = true;
    bool                     at_start = false, edge = false;  // as macOS answers
    std::vector<std::string> asked;
    std::vector<Point>       menus;
    float                    reach = -1;  // the shadow's reach told to it
    Rect                     maximize{};  // where the maximize button was told to be

    bool framework_drawn() const noexcept override { return framework; }
    bool controls_at_start() const noexcept override { return at_start; }
    bool system_edge() const noexcept override { return edge; }
    bool show_menu(Point at) override {
        menus.push_back(at);
        return true;
    }
    void set_shadow_reach(float r) override { reach = r; }
    void set_maximize_button(Rect at) override { maximize = at; }
    void minimize() override { asked.emplace_back("minimize"); }
    void toggle_maximize() override { asked.emplace_back("toggle_maximize"); }
    void set_fullscreen(bool on) override { asked.emplace_back(on ? "fullscreen" : "windowed"); }
    void request_close() override { asked.emplace_back("close"); }
    bool pass_through(bool) override { return false; }
};

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

HeadlessOptions options(Size size, float scale = 1) {
    HeadlessOptions o;
    o.size = size;
    o.fonts = &fonts();
    o.scale = scale;
    return o;
}

Element notes(WindowFrameOptions o = {}) {
    o.title = std::string("Notes");
    return window_frame(std::move(o), {text({.id = "body", .text = "Milk, bread, 世界"})});
}

// Attached for the scope of a test: the process's window is shared.
struct Attached {
    FakeHost host;
    explicit Attached(Runtime& rt, bool framework = true, bool mac = false) {
        host.framework = framework;
        host.at_start = host.edge = mac;
        window().set_state(WindowState::normal);
        window().set_active(true);
        window().attach(&host, rt.verbs());
    }
    ~Attached() {
        window().detach();
        window().set_state(WindowState::normal);
        window().set_tiled(false);
        window().set_bar_room(0, 0);
        window().set_tools({});
    }
};

// An application's bar: its name, a button that is operated, and the room the window's buttons take at its two ends.
Element app_bar(std::shared_ptr<int> pressed) {
    return row({.id = "tools", .align = "center"},
               {box({.id = "keep_start", .width = derive([] { return window().room_start(); })}), text({.id = "name", .text = "Notes"}),
                box({.id = "gap", .grow = 1.0f}), button({.id = "save", .text = "Save", .on_activated = [pressed] { ++*pressed; }}),
                box({.id = "keep_end", .width = derive([] { return window().room_end(); })})});
}

void click(Runtime& rt, double& at, Point p, MouseButton button = MouseButton::left, int clicks = 1) {
    rt.frame({seconds(at += 0.1), {PointerEvent{.kind = PointerKind::down, .position = p, .button = button, .buttons = 1, .clicks = static_cast<std::uint8_t>(clicks)},
                                   PointerEvent{.kind = PointerKind::up, .position = p, .button = button}}});
}

Point centre(Headless& h, const char* id) {
    const Rect b = h.runtime().bounds(h.runtime().find(id));
    return {b.x + b.width / 2, b.y + b.height / 2};
}

std::uint64_t picture(Headless& h) {
    Hash hash;
    const auto& px = h.pixels();
    for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
    return hash.value();
}

}  // namespace

static UTest cases{"ui.window", [] {
    register_window_components();

    "in a native window the frame is only its content"_test = [] {
        Headless h(options({320, 200}));
        Attached a(h.runtime(), false);
        h.mount("main", notes());
        h.settle();
        const auto frame = h.tree().node("main");
        expect(frame && frame->role == Role::window && frame->name == "Notes") << "a window named by its title";
        expect(!h.tree().node("main/controls")) << "no buttons: the system draws them";
        const Rect body = h.runtime().bounds(h.runtime().find("main/body"));
        expect(body.x == 0 && body.y == 0) << std::format("the content at the window's corner ({}, {})", body.x, body.y);
        expect(eq(static_cast<int>(window_area_at(h.runtime(), {100, 10}, {320, 200})), static_cast<int>(WindowArea::client)));
    };

    "framework-drawn: title bar, buttons, edges — and the system moves and resizes"_test = [] {
        Headless h(options({480, 300}));
        Attached a(h.runtime());
        h.mount("main", notes());
        h.settle();
        for (const char* id : {"main/controls/minimize", "main/controls/maximize", "main/controls/close"}) {
            const auto b = h.tree().node(id);
            expect(b && b->role == Role::button) << id;
        }
        expect(eq(h.tree().node("main/controls/close")->name, std::string("Close")));
        // The content sits inside the shadow's reach and under the title bar.
        const Rect body = h.runtime().bounds(h.runtime().find("main/body"));
        expect(body.x == 16 && body.y == 16 + 36) << std::format("content at ({}, {})", body.x, body.y);
        const auto area = [&](float x, float y) { return window_area_at(h.runtime(), {x, y}, {480, 300}); };
        expect(area(200, 30) == WindowArea::drag) << "the title bar moves the window";
        const Rect close = h.runtime().bounds(h.runtime().find("main/controls/close"));
        expect(area(close.x + close.width / 2, close.y + close.height / 2) == WindowArea::client) << "a button is the interface's";
        expect(area(240, 150) == WindowArea::client) << "the content is the interface's";
        expect(area(4, 150) == WindowArea::resize_left && area(476, 150) == WindowArea::resize_right) << "the edges resize";
        expect(area(240, 4) == WindowArea::resize_top && area(240, 296) == WindowArea::resize_bottom);
        expect(area(4, 4) == WindowArea::resize_top_left && area(476, 296) == WindowArea::resize_bottom_right) << "and the corners";
        expect(area(30, 4) == WindowArea::resize_top_left) << "a corner reaches along its edges";
    };

    "the buttons and the frame's actions are the window.* verbs"_test = [] {
        Headless h(options({480, 300}));
        Attached a(h.runtime());
        h.mount("main", notes());
        h.settle();
        Runtime& rt = h.runtime();
        expect(eq(rt.act(rt.find("main/controls/minimize"), "activate", {}).exit_code().value_or(-1), 0));
        expect(eq(rt.act(rt.find("main/controls/close"), "activate", {}).exit_code().value_or(-1), 0));
        expect(eq(rt.act(rt.find("main"), "toggle_maximize", {}).exit_code().value_or(-1), 0));
        expect(a.host.asked == std::vector<std::string>{"minimize", "close", "toggle_maximize"}) << std::format("{}", a.host.asked);
        // A double click on the title bar maximizes; on the content it does nothing.
        a.host.asked.clear();
        rt.frame({seconds(1), {PointerEvent{.kind = PointerKind::down, .position = {200, 30}, .button = MouseButton::left, .buttons = 1, .clicks = 2},
                               PointerEvent{.kind = PointerKind::up, .position = {200, 30}, .button = MouseButton::left}}});
        rt.frame({seconds(1.5), {PointerEvent{.kind = PointerKind::down, .position = {240, 200}, .button = MouseButton::left, .buttons = 1, .clicks = 2},
                                 PointerEvent{.kind = PointerKind::up, .position = {240, 200}, .button = MouseButton::left}}});
        expect(a.host.asked == std::vector<std::string>{"toggle_maximize"}) << std::format("{}", a.host.asked);
        // Without a window the verbs say so.
        window().detach();
        expect(eq(rt.act(rt.find("main"), "close", {}).exit_code().value_or(-1), 1));
    };

    "it follows the window: maximized, no shadow and a restore button; inactive, muted"_test = [] {
        Headless h(options({480, 300}));
        Attached a(h.runtime());
        h.mount("main", notes());
        h.settle();
        const auto normal = picture(h);
        window().set_state(WindowState::maximized);
        h.settle();
        expect(h.tree().node("main/controls/maximize")->name == "Restore") << "the maximize button restores";
        const Rect body = h.runtime().bounds(h.runtime().find("main/body"));
        expect(body.x == 0 && body.y == 36) << std::format("no shadow: content at ({}, {})", body.x, body.y);
        expect(window_area_at(h.runtime(), {2, 150}, {480, 300}) == WindowArea::client) << "a maximized window does not resize";
        expect(window_area_at(h.runtime(), {240, 10}, {480, 300}) == WindowArea::drag) << "but it still moves (out of maximized)";
        window().set_state(WindowState::normal);
        window().set_active(false);
        h.settle();
        expect(picture(h) != normal) << "an inactive window looks different";
        window().set_active(true);
        h.settle();
        expect(picture(h) == normal) << "and active again, as it was";
        window().set_state(WindowState::fullscreen);
        h.settle();
        expect(!h.tree().node("main/controls")) << "fullscreen: no title bar";
    };

    "the buttons are named in the person's language"_test = [] {
        Headless h(options({480, 300}));
        Attached a(h.runtime());
        // CLDR's packs, as an application has them: zh-TW is Traditional Chinese by its likely script.
        languages().edit([](mlibs::i18n::Library& lib) { mlibs::i18n::cldr::add_to(lib); });
        h.mount("main", notes());
        languages().request({*mlibs::i18n::Locale::parse("zh-CN")});
        h.settle();
        const auto name = [&](const char* id) { return h.tree().node(std::format("main/controls/{}", id))->name; };
        expect(name("close") == "关闭" && name("minimize") == "最小化" && name("maximize") == "最大化") << name("close");
        languages().request({*mlibs::i18n::Locale::parse("zh-TW")});
        h.settle();
        expect(eq(name("close"), std::string("關閉")));
        languages().request({*mlibs::i18n::Locale::parse("en")});
        h.settle();
        expect(eq(name("close"), std::string("Close")));
    };

    "around an application: the frame beneath it, the application inside, the same paths"_test = [] {
        Headless h(options({480, 300}));
        Attached a(h.runtime());
        h.mount("main", column({}, {text({.id = "body", .text = "Milk"})}));
        {
            FramedWindow framed(h.runtime(), {.title = "Notes"});
            h.settle();
            expect(h.tree().node("main/body").has_value()) << "the application's paths are as they were";
            expect(h.tree().node("window/controls/close").has_value()) << "the frame is the slot window";
            const Rect main = h.runtime().bounds(h.runtime().find("main"));
            expect(main.x == 16 && main.y == 52 && main.width == 448) << std::format("inside the frame: {} {} {}", main.x, main.y, main.width);
            expect(window_area_at(h.runtime(), {240, 30}, {480, 300}) == WindowArea::drag) << "the frame's title bar moves the window";
            window().set_state(WindowState::maximized);
            h.settle();
            expect(h.runtime().bounds(h.runtime().find("main")).x == 0) << "maximized: no shadow around it";
            window().set_state(WindowState::normal);
            window().set_transparent(false);
            h.settle();
            expect(h.runtime().bounds(h.runtime().find("main")).x == 0) << "nothing behind the window: no shadow either";
            expect(WindowFrame::square()) << "and no rounded corner, which would show nothing";
            window().set_transparent(true);
            // Switched to the system's frame at run time: the application fills the window.
            window().attach(nullptr, h.runtime().verbs());
            a.host.framework = false;
            window().attach(&a.host, h.runtime().verbs());
            h.settle();
            expect(h.runtime().bounds(h.runtime().find("main")).y == 0) << "a native window: the application fills it";
        }
        h.settle();
        expect(!h.tree().node("window").has_value() && h.runtime().bounds(h.runtime().find("main")).y == 0) << "gone with it";
    };

    "an application's bar is the title bar: from edge to edge, the buttons over the room it keeps clear"_test = [] {
        Headless h(options({640, 300}));
        Attached a(h.runtime());
        auto pressed = std::make_shared<int>(0);
        h.mount("main", window_frame({.title = "Notes"}, app_bar(pressed), {text({.id = "body", .text = "Milk"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const Rect bar = rt.bounds(rt.find("main/bar"));
        expect(bar.x == 16 && bar.y == 16 && bar.width == 640 - 32 && bar.height == 36) << std::format("the bar {} {} {} {}", bar.x, bar.y, bar.width, bar.height);
        expect(rt.bounds(rt.find("main/bar/tools")).width == bar.width) << "the application's row fills it";
        expect(rt.bounds(rt.find("main/body")).y == 16 + 36) << "the content under it";
        expect(h.tree().node("main")->name == "Notes") << "the title is still the window's name";
        // The buttons sit over the room the bar keeps at their side: three standard buttons at the end.
        expect(window().room_start() == 0 && window().room_end() == 3 * 46) << std::format("{} {}", window().room_start(), window().room_end());
        const Rect minimize = rt.bounds(rt.find("main/controls/minimize"));
        const Rect save = rt.bounds(rt.find("main/bar/tools/save"));
        expect(minimize.x == bar.x + bar.width - 3 * 46) << minimize.x;
        expect(save.x + save.width <= minimize.x) << "what the bar holds keeps clear of the buttons";
        expect(a.host.reach == 16.0f) << "the host is told where the frame begins: " << a.host.reach;
        expect(a.host.maximize.width == 46 && a.host.maximize.x == minimize.x + 46) << "and where the maximize button is";
        // Its empty parts move the window, what can be operated in it is operated, the edges still resize.
        const auto area = [&](Point p) { return window_area_at(rt, p, {640, 300}); };
        const Point gap = centre(h, "main/bar/tools/gap");
        const Point label = centre(h, "main/bar/tools/name");
        expect(area({gap.x, bar.y + 30}) == WindowArea::drag && area({label.x, label.y}) == WindowArea::drag) << "an empty part, a label";
        expect(area(centre(h, "main/bar/tools/save")) == WindowArea::client) << "a button of the bar";
        expect(area(centre(h, "main/controls/close")) == WindowArea::client);
        expect(area({gap.x, 4}) == WindowArea::resize_top) << "the shadow's reach resizes";
        double at = 1;
        // A double click on an empty part maximizes; on the bar's own button it is two presses of the button.
        click(rt, at, {label.x, label.y}, MouseButton::left, 2);
        expect(a.host.asked == std::vector<std::string>{"toggle_maximize"}) << std::format("{}", a.host.asked);
        a.host.asked.clear();
        click(rt, at, centre(h, "main/bar/tools/save"), MouseButton::left, 2);
        expect(a.host.asked.empty() && *pressed == 1) << std::format("{} {}", a.host.asked, *pressed);
        // A right click on an empty part asks the system for the window's menu where it was; on the button it does not.
        click(rt, at, {gap.x, gap.y}, MouseButton::right);
        click(rt, at, centre(h, "main/bar/tools/save"), MouseButton::right);
        expect(a.host.menus.size() == 1u && a.host.menus[0].x == gap.x && a.host.menus[0].y == gap.y) << a.host.menus.size();
        // Maximized: no shadow, the bar across the whole window; fullscreen: the bar stays, without buttons.
        window().set_state(WindowState::maximized);
        h.settle();
        const Rect full = rt.bounds(rt.find("main/bar"));
        expect(full.x == 0 && full.y == 0 && full.width == 640) << "maximized";
        expect(a.host.reach == 0.0f) << "the host has no shadow to keep clear of";
        window().set_state(WindowState::fullscreen);
        h.settle();
        expect(!h.tree().node("main/controls") && rt.bounds(rt.find("main/bar")).height == 36) << "fullscreen keeps the bar";
        expect(window().room_end() == 0) << "and no room, with no buttons";
        window().set_state(WindowState::normal);
        window().set_tiled(true);
        h.settle();
        expect(rt.bounds(rt.find("main/bar")).x == 0 && a.host.reach == 0.0f) << "tiled: no shadow";
        expect(h.tree().node("main/controls/close").has_value() && window().room_end() == 3 * 46) << "tiled keeps its buttons";
    };

    "the buttons and their look are where the system puts them: at the start as circles where the host says so"_test = [] {
        Headless h(options({640, 300}));
        Attached a(h.runtime(), true, true);
        h.mount("main", window_frame({.title = "Notes"}, app_bar(std::make_shared<int>(0)), {text({.id = "body", .text = "Milk"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const Rect close = rt.bounds(rt.find("main/controls/close"));
        expect(close.x == 12 && close.width == 12) << std::format("a circle at the start: {} {}", close.x, close.width);
        expect(rt.bounds(rt.find("main/controls/minimize")).x > close.x) << "close first";
        expect(window().room_start() == 12 + 3 * 12 + 2 * 8 + 12 && window().room_end() == 0) << window().room_start();
        expect(rt.bounds(rt.find("main/bar/tools/name")).x >= rt.bounds(rt.find("main/controls/maximize")).x + 12) << "the name clear of them";
        expect(rt.bounds(rt.find("main/bar")).x == 0) << "the system draws its edge: no shadow of the interface's";
    };

    "a native window keeps the bar as the first row, without window buttons"_test = [] {
        Headless h(options({640, 300}));
        Attached a(h.runtime(), false);
        auto pressed = std::make_shared<int>(0);
        h.mount("main", window_frame({.title = "Notes"}, app_bar(pressed), {text({.id = "body", .text = "Milk"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const Rect bar = rt.bounds(rt.find("main/bar"));
        expect(bar.x == 0 && bar.y == 0 && bar.width == 640 && rt.bounds(rt.find("main/body")).y == 36);
        expect(!h.tree().node("main/controls") && window().room_start() == 0 && window().room_end() == 0);
        expect(window_area_at(rt, centre(h, "main/bar/tools/name"), {640, 300}) == WindowArea::client) << "the system moves a native window";
        double at = 1;
        click(rt, at, centre(h, "main/bar/tools/name"), MouseButton::left, 2);
        click(rt, at, centre(h, "main/bar/tools/name"), MouseButton::right);
        expect(a.host.asked.empty() && a.host.menus.empty()) << "nothing of the frame's answers it";
    };

    "the host program's tools: at the end of the bar before the buttons, their room kept, there whatever the application's bar shows"_test = [] {
        auto opened = std::make_shared<int>(0);
        const auto changes = [opened] { return button({.id = "changes", .text = "+12 -3", .on_activated = [opened] { ++*opened; }}); };
        {
            Headless h(options({640, 300}));
            Attached a(h.runtime());
            window().set_tools(changes);
            h.mount("main", window_frame({.title = "Notes"}, app_bar(std::make_shared<int>(0)), {text({.id = "body", .text = "Milk"})}));
            h.settle();
            Runtime& rt = h.runtime();
            const auto node = h.tree().node("main/tools");
            expect(node && node->role == Role::toolbar && node->name == "Window tools") << "a toolbar a reader finds";
            const Rect bar = rt.bounds(rt.find("main/bar")), tools = rt.bounds(rt.find("main/tools"));
            expect(tools.y == bar.y && tools.height == bar.height && tools.x + tools.width == bar.x + bar.width - 3 * 46) << std::format("{} {}", tools.x, tools.width);
            expect(window().room_end() == 3 * 46 + tools.width) << window().room_end();
            const Rect save = rt.bounds(rt.find("main/bar/tools/save"));
            expect(save.x + save.width <= tools.x) << "the application's bar keeps clear of both";
            expect(window_area_at(rt, centre(h, "main/tools/changes"), {640, 300}) == WindowArea::client);
            double at = 1;
            click(rt, at, centre(h, "main/tools/changes"));
            expect(*opened == 1) << "over the application's bar, and operated";
            // A bar that shows nothing (a document that did not read) takes nothing from them; the plain title bar has them too.
            h.mount("main", window_frame({.title = "Notes"}, box({}), {text({.id = "body", .text = "Milk"})}));
            h.settle();
            expect(h.tree().node("main/tools/changes").has_value()) << "an empty bar";
            h.mount("main", notes());
            h.settle();
            expect(h.tree().node("main/tools/changes").has_value() && window().room_end() > 3 * 46) << window().room_end();
            window().set_tools({});
            h.settle();
            expect(!h.tree().node("main/tools") && window().room_end() == 3 * 46) << "taken away";
        }
        Headless h(options({640, 300}));
        Attached a(h.runtime(), false);
        h.mount("main", window_frame({.title = "Notes"}, app_bar(std::make_shared<int>(0)), {text({.id = "body", .text = "Milk"})}));
        h.settle();
        window().set_tools(changes);  // given later: the frame follows
        h.settle();
        const Rect tools = h.runtime().bounds(h.runtime().find("main/tools"));
        expect(tools.x + tools.width == 640 && tools.y == 0 && window().room_end() == tools.width) << std::format("{} {}", tools.x, tools.width);
    };

    "around an application with a bar: the bar in the slot window, the application under it, in a native window as well"_test = [] {
        Headless h(options({480, 300}));
        Attached a(h.runtime());
        h.mount("main", column({}, {text({.id = "body", .text = "Milk"})}));
        {
            FramedWindow framed(h.runtime(), {.title = "Notes"}, app_bar(std::make_shared<int>(0)));
            h.settle();
            Runtime& rt = h.runtime();
            const Rect main = rt.bounds(rt.find("main"));
            expect(h.tree().node("window/bar/tools/save").has_value() && h.tree().node("window/controls/close").has_value());
            expect(main.x == 16 && main.y == 52 && main.width == 448) << std::format("{} {} {}", main.x, main.y, main.width);
            window().attach(nullptr, rt.verbs());
            a.host.framework = false;
            window().attach(&a.host, rt.verbs());
            h.settle();
            expect(rt.bounds(rt.find("main")).y == 36 && rt.bounds(rt.find("main")).x == 0) << "the bar's row above the application";
            expect(rt.bounds(rt.find("window/bar")).y == 0 && !h.tree().node("window/controls"));
        }
        h.settle();
        expect(!h.tree().node("window").has_value() && h.runtime().bounds(h.runtime().find("main")).y == 0 && window().room_end() == 0) << "gone with it";
    };

    "the two looks are the same pixels on every platform"_test = [] {
        std::vector<std::uint64_t> got;
        for (auto [look, controls] : {std::pair{WindowFrameLook::standard, WindowFrameControls::end},
                                      std::pair{WindowFrameLook::traffic, WindowFrameControls::start}}) {
            Headless h(options({360, 180}, 2));
            Attached a(h.runtime());
            h.mount("main", notes({.controls = controls, .look = look}));
            h.settle();
            got.push_back(picture(h));
            const char* name = look == WindowFrameLook::traffic ? "ui-window-traffic" : "ui-window-standard";
            expect(h.save_png(scratch_dir(name) / "frame@2x.png").has_value());
        }
        std::println("ui.window standard {:016x} traffic {:016x}", got[0], got[1]);
        // Pinned: GCC and LLVM, Linux, macOS and Windows draw these bytes.
        expect(got[0] == 0x2fec2cf258968deeULL) << std::format("standard {:016x}", got[0]);
        expect(got[1] == 0xdb874db760c6f910ULL) << std::format("traffic {:016x}", got[1]);
    };
}};
