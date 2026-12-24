// More than one window in a process (OM1): each window has its own runtime, semantic tree, device and agent endpoint;
// the system's input goes to the window it is for; a child closes with its parent; a region detaches into a window of
// its own and docks back with the address of its nodes unchanged. On SDL's offscreen video driver with the CPU renderer.
import std;
import mlibs.text.harfbuzz;
import omui.host.sdl3;
import omui.accessibility.bridge;  // the platform's service, installed as an application's SDK installs it
import mlibs.compose;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

DesktopOptions offscreen(std::string app) {
    agent::install();
    DesktopOptions o;
    o.title = "openmui test";
    o.size = {240, 160};
    o.video_driver = "offscreen";
    o.render_driver = "software";
    o.vsync = false;
    o.fonts = &fonts();
    o.app = std::move(app);
    o.agent = false;
    o.accessibility = false;
    o.renderer = DesktopOptions::Renderer::cpu;
    o.follow_system = false;
    return o;
}

WindowOptions second(std::string name = {}) {
    WindowOptions o;
    o.name = std::move(name);
    o.title = "second";
    o.size = {200, 120};
    return o;
}

// A press on a node's centre, through the window's queue.
void click(DesktopWindow& window, std::string_view path) {
    const Rect bounds = window.runtime().bounds(window.runtime().find(path));
    PointerEvent down;
    down.kind = PointerKind::down;
    down.button = MouseButton::left;
    down.position = bounds.center();
    PointerEvent up = down;
    up.kind = PointerKind::up;
    std::array<InputEvent, 2> events{down, up};
    window.synthesize(events);
}

View counter(std::string_view id, Signal<int> presses, std::string_view colour) {
    return column({.padding = 10}, {box({.id = std::string(id), .width = 60, .height = 40, .background = std::string(colour), .label = std::string(id),
                                         .on = {{"press", [presses](const Value&) { presses.set(presses.peek() + 1); }}}})});
}

}  // namespace

static UTest cases{"host.sdl3.windows", [] {

    "a second window: its own runtime, semantic tree and frame beside the first's"_test = [] {
        Desktop d(offscreen("windows-two"));
        auto opened = d.open();
        expect(opened.has_value()) << (opened ? "" : opened.error().text());
        if (!opened) return;
        Signal<int> first_presses{0}, second_presses{0};
        d.mount("main", counter("alpha", first_presses, "#ff0000"));
        auto made = d.open_window(second("palette"));
        expect(made.has_value()) << (made ? "" : made.error().text());
        if (!made) return;
        DesktopWindow& other = **made;
        other.mount("tools", counter("beta", second_presses, "#0000ff"));
        expect(d.windows().size() == 2) << "both are open";
        expect(&other != &d.main() && other.id() != d.main().id());
        expect(other.name() == "palette" && d.main().name().empty());
        expect(&other.runtime() != &d.main().runtime() && &other.tree() != &d.main().tree()) << "a runtime and a tree each";
        expect(d.step(false));
        expect(d.runtime().valid(d.runtime().find("main/alpha")) && !d.runtime().valid(d.runtime().find("tools/beta"))) << "the first window has its slot only";
        expect(other.runtime().valid(other.runtime().find("tools/beta")) && !other.runtime().valid(other.runtime().find("main/alpha"))) << "the second has its own";
        expect(d.window(other.id()) == &other && d.window("palette") == &other && d.window(d.main().id()) == &d.main());
        expect(d.window_of("tools") == &other && d.window_of("main") == &d.main() && d.window_of("nowhere") == nullptr);
        // Each window's frame is its own picture, at its own size.
        const auto first_pixels = d.main().window_pixels();
        const auto second_pixels = other.window_pixels();
        expect(first_pixels.has_value() && second_pixels.has_value());
        if (!first_pixels || !second_pixels) return;
        expect(first_pixels->width() == static_cast<int>(240 * d.scale())) << "the first's size";
        expect(second_pixels->width() == static_cast<int>(200 * other.scale())) << "the second's own size";
        const auto at = [](const mrender::raster::Surface& s, float x, float y, float scale) { return s.at(static_cast<int>(x * scale), static_cast<int>(y * scale)); };
        const auto red = at(*first_pixels, 20, 20, d.scale());
        const auto blue = at(*second_pixels, 20, 20, other.scale());
        expect(red.r == 255 && red.b == 0) << std::format("{} {} {}", red.r, red.g, red.b);
        expect(blue.b == 255 && blue.r == 0) << std::format("{} {} {}", blue.r, blue.g, blue.b);
    };

    "a window at rest is drawn again when another changes what both show; the first window's picture alone is kept for the next start"_test = [] {
        DesktopOptions options = offscreen("windows-shared");
        options.launch_picture = temp_dir() / "windows-shared.picture";
        std::error_code error;
        std::filesystem::remove(options.launch_picture, error);
        Desktop d(options);
        if (!d.open()) return;
        Signal<std::string> colour{"#ff0000"};
        const auto swatch = [colour] { return column({}, {box({.id = "swatch", .width = 60, .height = 40, .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}})})}); };
        d.mount("main", swatch());
        auto made = d.open_window(second("palette"));
        if (!made) return;
        (*made)->mount("tools", swatch());
        for (int turn = 0; turn < 20; ++turn) d.step(false);  // both at rest
        colour.set("#0000ff");
        d.step(false), d.step(false);
        const auto pixels = (*made)->window_pixels();
        expect(fatal(pixels.has_value()));
        expect(eq(static_cast<int>(pixels->at(10, 10).b), 255) && eq(static_cast<int>(pixels->at(10, 10).r), 0));
        (*made)->close();
        for (int turn = 0; turn < 20 && d.windows().size() > 1; ++turn) d.step(false);
        expect(eq(d.windows().size(), std::size_t{1}) && !std::filesystem::exists(options.launch_picture));
    };

    "a window under test takes nothing from the system's devices: events of the host's own queue leave the pointer where the test put it"_test = [] {
        DesktopOptions options = offscreen("windows-no-devices");
        options.devices = false;
        Desktop d(options);
        if (!d.open()) return;
        Signal<int> presses{0};
        d.mount("main", counter("alpha", presses, "#ff0000"));
        d.step(false);
        const PointerEvent put{.kind = PointerKind::move, .position = {3, 3}};
        (void)d.runtime().frame({.events = {put}});
        click(d.main(), "main/alpha");
        d.step(false);
        const auto here = d.runtime().pointers_and_focuses();
        expect(presses.peek() == 0) << presses.peek();
        expect(!here.empty() && here.front().pointer && here.front().pointer->x == 3 && here.front().pointer->y == 3);
    };

    "input goes to the window it is for, and to its runtime alone"_test = [] {
        Desktop d(offscreen("windows-input"));
        if (!d.open()) return;
        Signal<int> first_presses{0}, second_presses{0};
        d.mount("main", counter("alpha", first_presses, "#ff0000"));
        auto made = d.open_window(second("palette"));
        if (!made) return;
        DesktopWindow& other = **made;
        other.mount("tools", counter("beta", second_presses, "#0000ff"));
        d.step(false);
        click(other, "tools/beta");
        d.step(false);
        expect(second_presses.peek() == 1 && first_presses.peek() == 0) << std::format("the second's press: {} {}", first_presses.peek(), second_presses.peek());
        click(d.main(), "main/alpha");
        d.step(false);
        expect(first_presses.peek() == 1 && second_presses.peek() == 1) << std::format("the first's press: {} {}", first_presses.peek(), second_presses.peek());
        // A key goes where the focus is: each runtime has its own, and a key given to one moves nothing in the other.
        const NodeId in_first = d.runtime().focused();
        KeyEvent tab;
        tab.key = Key::tab;
        KeyEvent tab_up = tab;
        tab_up.kind = KeyKind::up;
        std::array<InputEvent, 2> keys{tab, tab_up};
        other.synthesize(keys);
        d.step(false);
        expect(d.runtime().focused() == in_first) << "the first window's focus did not move";
    };

    "a window's `window()` is its own: the state one is given is not read in the other"_test = [] {
        Desktop d(offscreen("windows-state"));
        if (!d.open()) return;
        auto made = d.open_window(second("other"));
        if (!made) return;
        DesktopWindow& other = **made;
        expect(&d.main().interface_window() != &other.interface_window());
        expect(&d.main().interface_window() == &window()) << "the first window's is the thread's own: a program with one window is as it was";
        expect(d.main().interface_window().host() != nullptr && other.interface_window().host() != nullptr) << "each is attached to its host";
        expect(d.main().interface_window().host() != other.interface_window().host());
        d.main().interface_window().set_state(WindowState::maximized);
        expect(d.main().interface_window().state() == WindowState::maximized && other.interface_window().state() == WindowState::normal);
        // The verbs of a runtime act on its own window: closing through the second's verb closes the second.
        bool told = false;
        d.on_window_closed([&](DesktopWindow&) { told = true; });
        const auto closed = other.runtime().verbs().invoke("window.close", Invocation{Value{}, {}, {}, false});
        expect(closed.exit_code().value_or(1) == 0) << closed.ndjson();
        for (int i = 0; i < 400 && !told; ++i) d.step(false);  // (`other` is let go once the application was told)
        expect(told && d.window("other") == nullptr) << "the second window closed, not the first";
        expect(d.main().is_open()) << "the first stays";
    };

    "names, parents and modality are refused with a reason"_test = [] {
        Desktop d(offscreen("windows-refused"));
        if (!d.open()) return;
        auto one = d.open_window(second("one"));
        expect(one.has_value());
        const auto again = d.open_window(second("one"));
        expect(!again.has_value() && again.error().message.contains("one")) << "a name is one window's";
        const auto bad = d.open_window(second("No Spaces"));
        expect(!bad.has_value()) << "a name is 1–32 of a-z, 0-9, _ and -";
        WindowOptions orphan = second("child");
        orphan.parent = 99;
        const auto lost = d.open_window(orphan);
        expect(!lost.has_value() && lost.error().code == ViewError::not_open) << "no such parent";
        WindowOptions modal = second("modal");
        modal.modal = true;
        const auto parentless = d.open_window(modal);
        expect(!parentless.has_value()) << "a modal window has a parent";
        expect(d.windows().size() == 2) << "only the first and `one` are open";
    };

    "a child closes with its parent; the application is told of each; the loop ends with the last window"_test = [] {
        Desktop d(offscreen("windows-close"));
        if (!d.open()) return;
        auto parent = d.open_window(second("parent"));
        if (!parent) return;
        WindowOptions child_options = second("child");
        child_options.parent = (*parent)->id();
        auto child = d.open_window(child_options);
        expect(child.has_value()) << (child ? "" : child.error().text());
        if (!child) return;
        expect((*child)->parent() == (*parent)->id());
        std::vector<std::string> told;
        d.on_window_closed([&](DesktopWindow& closed) { told.push_back(closed.name().empty() ? std::string("first") : closed.name()); });
        d.step(false);
        (*parent)->close();
        for (int i = 0; i < 400 && d.windows().size() > 1; ++i) d.step(false);
        expect(d.windows().size() == 1 && d.windows().front() == &d.main()) << "the parent and its child are gone";
        expect(told.size() == 2 && std::ranges::contains(told, "parent") && std::ranges::contains(told, "child")) << std::format("{}", told);
        expect(d.main().is_open()) << "the first window was not their parent: it stays";
        d.close();
        bool going = true;
        for (int i = 0; i < 400 && going; ++i) going = d.step(false);
        expect(!going) << "the last window closed: the loop ends";
    };

    "a region detaches into a window of its own and docks back: its nodes keep their addresses in their window"_test = [] {
        Desktop d(offscreen("windows-dock"));
        if (!d.open()) return;
        Signal<int> presses{0};
        d.mount("timeline", counter("clip", presses, "#00ff00"));
        d.mount("main", column({}, {text({.text = "workbench"})}));
        d.step(false);
        expect(d.window_of("timeline") == &d.main());
        auto detached = d.detach(d.main(), "timeline", second("timeline"));
        expect(detached.has_value()) << (detached ? "" : detached.error().text());
        if (!detached) return;
        DesktopWindow& floating = **detached;
        d.step(false);
        expect(d.window_of("timeline") == &floating) << "found in its new window by its slot";
        expect(floating.runtime().valid(floating.runtime().find("timeline/clip"))) << "the same address in its window";
        expect(!d.main().runtime().valid(d.main().runtime().find("timeline/clip"))) << "and not in the first";
        click(floating, "timeline/clip");
        d.step(false);
        expect(presses.peek() == 1) << "what it shows is the application's: it works there";
        expect(d.attach(floating, "timeline", d.main()).has_value());
        for (int i = 0; i < 400 && d.windows().size() > 1; ++i) d.step(false);
        expect(d.window_of("timeline") == &d.main() && d.main().runtime().valid(d.main().runtime().find("timeline/clip"))) << "docked back at the same address";
        expect(d.windows().size() == 1) << "the emptied window closed";
        click(d.main(), "timeline/clip");
        d.step(false);
        expect(presses.peek() == 2);
    };

    "each window serves an endpoint of its own: `<app>` and `<app>.<name>`; `describe` says which it is and where the others are"_test = [] {
        const auto dir = scratch_dir("windows-agent");
        DesktopOptions o = offscreen("windows-agent");
        o.agent = true;
        o.agent_directory = dir;
        Desktop d(o);
        if (!d.open()) return;
        Signal<int> first_presses{0}, second_presses{0};
        d.mount("main", counter("alpha", first_presses, "#ff0000"));
        auto made = d.open_window(second("palette"));
        if (!made) return;
        DesktopWindow& other = **made;
        other.mount("tools", counter("beta", second_presses, "#0000ff"));
        d.step(false);
        if (!d.endpoint() || !other.endpoint()) {
            std::println("    skipped: local endpoints are not supported here");
            return;
        }
        expect(d.endpoint()->name() == "windows-agent" && other.endpoint()->name() == "windows-agent.palette");
        std::atomic<bool> done{false};
        std::vector<Value> first_says, second_says, second_finds, first_finds;
        std::jthread client([&] {
            const auto ask = [&](std::string_view name, std::string_view request) -> std::vector<Value> {
                auto c = agent::Client::connect(name, dir);
                return c ? c->call(parse_json(request).value(), std::chrono::seconds(10)) : std::vector<Value>{};
            };
            first_says = ask("windows-agent", R"({"op":"describe"})");
            second_says = ask("windows-agent.palette", R"({"op":"describe"})");
            first_finds = ask("windows-agent", R"({"op":"find","q":{"name":"beta"}})");
            second_finds = ask("windows-agent.palette", R"({"op":"find","q":{"name":"beta"}})");
            done = true;
            d.wake();
        });
        for (int i = 0; i < 200 && !done; ++i) d.step(true);
        client.join();
        const auto said = [](const std::vector<Value>& reply) -> const Value* { return reply.empty() || !reply.front().get("data") ? nullptr : reply.front().get("data"); };
        const Value* first = said(first_says);
        const Value* palette = said(second_says);
        expect(first && palette) << "both endpoints answered";
        if (!first || !palette) return;
        expect(first->get("window")->as_string().empty() && palette->get("window")->as_string() == "palette") << "which window each is of";
        for (const Value* told : {first, palette}) {
            const auto* windows = told->get("windows") ? told->get("windows")->list() : nullptr;
            expect(windows && windows->size() == 2) << "each tells of both windows";
            if (!windows || windows->size() != 2) continue;
            expect((*windows)[0].get("endpoint")->as_string() == "windows-agent" && (*windows)[1].get("endpoint")->as_string() == "windows-agent.palette");
            expect((*windows)[1].get("name")->as_string() == "palette" && (*windows)[1].get("title")->as_string() == "second");
        }
        // A window's tree is its own endpoint's: `beta` is found there and not in the first's.
        const auto count = [](const std::vector<Value>& reply) {
            std::size_t n = 0;
            for (const Value& line : reply)
                if (const Value* data = line.get("data"); data && data->list()) n += data->list()->size();
                else if (data && data->get("nodes") && data->get("nodes")->list()) n += data->get("nodes")->list()->size();
            return n;
        };
        expect(count(second_finds) > 0 && count(first_finds) == 0) << std::format("beta: {} in the palette, {} in the first", count(second_finds), count(first_finds));
    };

    "assistive technology: each window's tree is served as its own (a mirror and an adapter each, named by the window's title)"_test = [] {
        DesktopOptions o = offscreen("windows-access");
        o.accessibility = true;
        accessibility::bridge::install();
        Desktop d(o);
        if (!d.open()) return;
        auto made = d.open_window(second("palette"));
        if (!made) return;
        DesktopWindow& other = **made;
        if (!accessibility::available() || (accessibility::service() != "atspi" && !d.accessibility_adapter())) {
            std::println("    skipped: {} needs a system window (the offscreen driver has none)", accessibility::available() ? accessibility::service() : "no service");
            return;
        }
        Signal<int> first_presses{0}, second_presses{0};
        d.mount("main", counter("alpha", first_presses, "#ff0000"));
        other.mount("tools", counter("beta", second_presses, "#0000ff"));
        d.step(false);
        expect(d.accessibility_mirror() && other.accessibility_mirror() && d.accessibility_mirror() != other.accessibility_mirror()) << "a mirror each";
        expect(d.accessibility_adapter() && other.accessibility_adapter() && d.accessibility_adapter() != other.accessibility_adapter()) << "an adapter each";
        if (!d.accessibility_mirror() || !other.accessibility_mirror()) return;
        (void)d.accessibility_mirror()->refresh();
        (void)other.accessibility_mirror()->refresh();
        expect(d.accessibility_mirror()->id_of(accessibility::key_of("main/alpha")).has_value() && !d.accessibility_mirror()->id_of(accessibility::key_of("tools/beta")).has_value());
        expect(other.accessibility_mirror()->id_of(accessibility::key_of("tools/beta")).has_value() && !other.accessibility_mirror()->id_of(accessibility::key_of("main/alpha")).has_value());
        // What a screen reader asks of the second window is performed in the second's interface, as the person's input.
        other.accessibility_mirror()->queue({.target = accessibility::key_of("tools/beta"), .action = accessibility::Action::click});
        for (int i = 0; i < 20 && second_presses.peek() == 0; ++i) d.step(false);
        expect(second_presses.peek() == 1 && first_presses.peek() == 0) << std::format("{} {}", first_presses.peek(), second_presses.peek());
    };

}};
