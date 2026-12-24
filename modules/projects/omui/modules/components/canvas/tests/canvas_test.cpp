// The infinite canvas (canvas-markdown §1): the scene's grid answers what a
// brute-force scan answers; the camera keeps its precision far from the
// origin, zooms about a point, and its springs and flings settle where they
// say; the component draws what the camera sees and only that, switches a
// node's tier with its size on screen, makes the largest live and moves them
// with the camera, states what is on screen to the semantic tree, finds
// anything in the scene, and answers the wheel, a drag and a fling.
import std;

import omui.ui.canvas;
import omui.host.headless;
import mrender.vector;
import mrender.raster;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// A deterministic generator (the scene's tests are the same everywhere).
struct Rng {
    std::uint64_t s = 0x9e3779b97f4a7c15ull;
    double next() {
        s ^= s << 13, s ^= s >> 7, s ^= s << 17;
        return static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
    }
};

std::vector<std::string> brute(const world::Scene& s, const world::WorldRect& r) {
    std::vector<std::string> out;
    s.each([&](world::NodeRef n) {
        if (s.rect(n).overlaps(r)) out.emplace_back(s.key(n));
    });
    return out;
}

std::vector<std::string> keys(const world::Scene& s, const std::vector<world::NodeRef>& nodes) {
    std::vector<std::string> out;
    for (auto n : nodes) out.emplace_back(s.key(n));
    return out;
}

std::int64_t act(Headless& h, std::string_view id, std::string_view action, Value args = {}, Value* data = nullptr) {
    Invocation call;
    call.args = std::move(args);
    call.actor = {"agent", "test", {}};
    auto e = h.tree().act(id, action, call);
    if (data && e.data_value()) *data = *e.data_value();
    h.step();
    return e.exit_code().value_or(-1);
}

std::size_t count_rects(const mrender::DisplayList& l) {
    std::size_t n = 0;
    for (const auto& c : l.commands()) n += std::holds_alternative<mrender::FillRect>(c) || std::holds_alternative<mrender::FillRoundRect>(c);
    return n;
}

}  // namespace

UTest cases{"ui.canvas", [] {
    register_canvas_component();

    "the scene's grid finds what a scan finds, bottom to top, as nodes come, move and go"_test = [] {
        world::Scene sc(256);
        Rng rng;
        std::vector<world::NodeRef> nodes;
        for (int i = 0; i < 20000; ++i)
            nodes.push_back(sc.add({.kind = "box", .x = rng.next() * 100000 - 50000, .y = rng.next() * 100000 - 50000,
                                    .width = static_cast<float>(10 + rng.next() * 400), .height = static_cast<float>(10 + rng.next() * 300)}));
        // A few huge ones (the large list).
        for (int i = 0; i < 5; ++i) nodes.push_back(sc.add({.kind = "box", .x = -60000, .y = -60000.0 + i * 20000.0, .width = 120000, .height = 500}));
        for (int i = 0; i < 2000; ++i) sc.move(nodes[static_cast<std::size_t>(i * 7)], rng.next() * 1000, rng.next() * 1000);
        for (int i = 0; i < 1000; ++i) sc.remove(nodes[static_cast<std::size_t>(i * 13 + 1)]);
        expect(eq(sc.size(), std::size_t{20005 - 1000}));
        std::vector<world::NodeRef> got;
        for (const world::WorldRect r : {world::WorldRect{-1000, -1000, 3000, 3000}, world::WorldRect{20000, -5000, 800, 600},
                                         world::WorldRect{-70000, -70000, 140000, 140000}, world::WorldRect{1e6, 1e6, 10, 10}}) {
            sc.query(r, got);
            expect(keys(sc, got) == brute(sc, r)) << std::format("the query at {} {} {}×{}", r.x, r.y, r.width, r.height);
        }
        // Keys name nodes; a key used again replaces its node.
        const auto a = sc.add({.kind = "box", .x = 0, .y = 0, .width = 10, .height = 10, .key = "a"});
        expect(sc.find("a") == std::optional(a));
        const auto again = sc.add({.kind = "box", .x = 5, .y = 5, .width = 10, .height = 10, .key = "a"});
        expect(!sc.valid(a) && sc.find("a") == std::optional(again));
        sc.set(again, "title", std::string("Notes"));
        sc.set(again, "progress", 0.5);
        expect(sc.text(again, "title") == "Notes" && sc.number(again, "progress") == 0.5 && sc.number(again, "absent", 7) == 7);
        // Hits: the topmost; raising changes it.
        const auto under = sc.add({.kind = "box", .x = 2000000, .y = 0, .width = 100, .height = 100, .key = "under"});
        const auto over = sc.add({.kind = "box", .x = 2000050, .y = 50, .width = 100, .height = 100, .key = "over"});
        expect(sc.hit(2000075, 75)->node == over);
        sc.raise(under);
        expect(sc.hit(2000075, 75)->node == under);
        // A script's columns, in one call.
        std::vector<double> xs{0, 100, 200}, ys{0, 0, 0};
        std::vector<float> ws{50, 50, 50}, hs{40, 40, 40};
        const std::vector<std::string> kinds{"box"}, names{"p0", "p1", "p2"};
        const auto pushed = sc.push(xs, ys, ws, hs, kinds, names);
        expect(pushed.size() == 3 && sc.key(pushed[2]) == "p2" && sc.rect(pushed[1]).x == 100);
    };

    "the camera: precise far from the origin, zooming about a point, springs and flings that settle"_test = [] {
        const Size vp{800, 600};
        world::Camera c{1e9, -2e9, 3};
        // A world point a billion units out lands on the right screen pixel.
        const Point p = c.to_screen(1e9 + 10.25, -2e9 - 4.5, vp);
        expect(std::abs(p.x - (400 + 30.75f)) < 1e-3f && std::abs(p.y - (300 - 13.5f)) < 1e-3f) << std::format("{} {}", p.x, p.y);
        // Zooming keeps the world point under the cursor where it is.
        const Point cursor{123, 456};
        const auto before = c.to_world(cursor, vp);
        c.zoom_at(cursor, 2.5, vp, 0.01, 100);
        const auto after = c.to_world(cursor, vp);
        expect(std::abs(before[0] - after[0]) < 1e-6 && std::abs(before[1] - after[1]) < 1e-6 && c.zoom == 7.5);
        c.zoom_at(cursor, 1000, vp, 0.01, 100);
        expect(eq(c.zoom, 100.0));
        // A mouse's wheel turned away looks nearer at what is under the cursor; a trackpad moves the view, nearer with ⌃.
        world::Camera seen{100, 50, 1};
        WheelEvent wheel{.position = cursor, .delta = {0, -120}};
        const auto under = seen.to_world(cursor, vp);
        seen.wheel(wheel, cursor, vp, 0.01, 100);
        const auto still = seen.to_world(cursor, vp);
        expect(seen.zoom > 1.2 && std::abs(under[0] - still[0]) < 1e-6 && std::abs(under[1] - still[1]) < 1e-6) << seen.zoom;
        wheel.precise = true, wheel.delta = {30, -10};
        const double x = seen.x, near = seen.zoom;
        seen.wheel(wheel, cursor, vp, 0.01, 100);
        expect(seen.zoom == near && std::abs(seen.x - x - 30 / near) < 1e-9);
        wheel.mods = Modifier::ctrl;
        seen.wheel(wheel, cursor, vp, 0.01, 100);
        expect(seen.zoom > near);
        // Fit: the rectangle whole, centred.
        const auto f = world::Camera::fit({0, 0, 1600, 600}, vp, {}, 0.01, 100);
        expect(f.zoom == 0.5 && f.x == 800 && f.y == 300);
        // Less room at the foot: whole above it, in the middle of what is left.
        const auto above = world::Camera::fit({0, 0, 1600, 600}, vp, {.top = 20, .bottom = 60}, 0.01, 100);
        expect(above.to_screen(0, 0, vp).y >= 20 - 1e-3f && above.to_screen(1600, 600, vp).y <= vp.height - 60 + 1e-3f);
        expect(std::abs((above.to_screen(0, 0, vp).y - 20) - (vp.height - 60 - above.to_screen(1600, 600, vp).y)) < 1e-2f);
        // A spring arrives exactly, and is between before.
        const world::CameraMotion m({0, 0, 1}, {1000, 500, 4}, hanim::seconds(1));
        expect(m.at(hanim::seconds(1)) == world::Camera{0, 0, 1});
        const auto mid = m.at(hanim::seconds(1.1));
        expect(mid.x > 0 && mid.x < 1000 && mid.zoom > 1 && mid.zoom < 4);
        expect(m.settled(hanim::seconds(10)) && m.at(hanim::seconds(10)) == world::Camera{1000, 500, 4});
        // A fling glides the way it was thrown and stops.
        const world::Inertia fling({0, 0, 2}, {-600, 0}, hanim::seconds(0));
        const auto later = fling.at(hanim::seconds(0.2)), end = fling.at(hanim::seconds(5));
        expect(later.x > 0 && end.x > later.x && fling.settled(hanim::seconds(5)));
        expect(std::abs(end.x - 600.0 / 6.0 / 2.0) < 2) << std::format("a fling of 600 px/s at zoom 2 glides ~50 world units, not {}", end.x);
    };

    "the whole of a scene stays whole as the canvas is resized, until the camera is moved, and again once it is back"_test = [] {
        auto& sc = world::scene("whole");
        sc.clear();
        sc.kind("item", world::Kind{.tiers = {{0, world::Tier::Draw::box}}});
        for (const double x : {0.0, 900.0}) (void)sc.add({.kind = "item", .x = x, .y = 0, .width = 200, .height = 150, .key = std::format("i{:.0f}", x)});
        double zoom = 0;
        Headless h({.size = {800, 600}});
        h.mount("main", canvas({.id = "board", .scene = "whole", .start = "fit", .on_camera_changed = [&](double, double, double to) { zoom = to; }}).prop("grow", Source(Value(1.0))));
        h.settle();
        const auto width = [&](float to) {
            h.runtime().resize({to, 600}, 1);
            h.settle();
            return zoom * 1100 + 48;  // what is there and its margins, on screen
        };
        h.move({300, 300});
        expect(std::abs(width(500) - 500) < 0.5 && std::abs(width(700) - 700) < 0.5) << "a pointer over it moves nothing: " << zoom;
        expect(eq(act(h, "main", "zoom_to", Value{}.set("zoom", 0.7)), std::int64_t{0}));
        h.settle();
        const double nearer = zoom;
        expect(std::abs(width(500) - (nearer * 1100 + 48)) < 0.5) << "moved, it stays where it is";
        expect(eq(act(h, "main", "fit", Value{}.set("target", "all")), std::int64_t{0}));
        h.settle();
        expect(std::abs(width(640) - 640) < 0.5) << "back at the whole: " << zoom;
    };

    "what lies over the foot of a canvas covers nothing that is shown whole: from the start, resized, and by its actions"_test = [] {
        auto& sc = world::scene("covered");
        sc.clear();
        sc.kind("item", world::Kind{.tiers = {{0, world::Tier::Draw::box}}});
        for (const double y : {0.0, 900.0}) (void)sc.add({.kind = "item", .x = 0, .y = y, .width = 200, .height = 300, .key = std::format("i{:.0f}", y)});
        world::Camera camera;
        Headless h({.size = {800, 600}});
        h.mount("main", canvas({.id = "board", .covered_bottom = 40, .scene = "covered", .start = "fit", .on_camera_changed = [&](double x, double y, double zoom) { camera = {x, y, zoom}; }}).prop("grow", Source(Value(1.0))));
        h.settle();
        const auto within = [&](const world::WorldRect& of, float high, std::string_view when) {
            const Rect shown = camera.to_screen(of, {800, high});
            expect(std::abs(shown.y - 24) < 0.5 && std::abs(shown.bottom() - (high - 64)) < 0.5) << when << ": " << shown.y << " to " << shown.bottom() << " of " << high;
        };
        const world::WorldRect all{0, 0, 200, 1200};
        within(all, 600, "from the start");
        h.runtime().resize({800, 400}, 1);
        h.settle();
        within(all, 400, "resized");
        expect(eq(act(h, "main", "fit", Value{}.set("target", "i900")), std::int64_t{0}));
        h.settle();
        within({0, 900, 200, 300}, 400, "one of them");
        expect(eq(act(h, "main", "fit", Value{}.set("target", "all")), std::int64_t{0}));
        h.settle();
        within(all, 400, "all again");
    };

    "the keyboard: Tab from item to item in reading order (the camera going to each), Enter activates, past the last the page goes on"_test = [] {
        auto& sc = world::scene("keys");
        sc.clear();
        sc.kind("item", world::Kind{.tiers = {{0, world::Tier::Draw::box}}, .role = Role::article});
        sc.kind("band", world::Kind{.tiers = {{0, world::Tier::Draw::box}}, .role = Role::group});
        (void)sc.add({.kind = "band", .x = -50, .y = -50, .width = 1200, .height = 700, .key = "band"});  // not an item: skipped
        for (const auto& [key, x, y] : {std::tuple{"b", 400.0, 0.0}, std::tuple{"a", 0.0, 0.0}, std::tuple{"c", 0.0, 400.0}})
            (void)sc.add({.kind = "item", .x = x, .y = y, .width = 200, .height = 150, .key = key, .fill = Color::hex(0x94a3b8), .radius = 8});
        std::vector<std::string> activated;
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board", .scene = "keys", .start = "fit", .on_activated = [&](std::string key) { activated.push_back(key); }, .width = 800, .height = 500}),
                                box({.id = "after", .width = 80, .height = 30}).prop("focusable", Source(Value(true)))}));
        h.settle();
        h.runtime().focus(h.runtime().find("main/board"));
        const auto focused_item = [&] {
            for (const auto& node : h.tree().snapshot({.root = "main/board"}).nodes)
                if (node.states.has(State::focused) && node.id != "main/board") return node.id;
            return std::string();
        };
        h.key(Key::tab);
        h.settle();
        expect(eq(focused_item(), std::string("main/board/a")));  // top row, left first
        h.key(Key::tab);
        h.settle();
        expect(eq(focused_item(), std::string("main/board/b")));
        h.key(Key::tab, Modifiers{Modifier::shift});
        h.settle();
        expect(eq(focused_item(), std::string("main/board/a")));
        h.key(Key::enter);
        h.step();
        expect(activated == std::vector<std::string>{"a"}) << "Enter: the focused item activated";
        h.key(Key::tab);
        h.key(Key::tab);
        h.settle();
        expect(eq(focused_item(), std::string("main/board/c")));
        h.key(Key::tab);  // past the last: on to the page's next control
        h.settle();
        expect(h.runtime().focused() == h.runtime().find("main/after")) << "the page's order goes on";
    };

    "the component draws what the camera sees, by tier, and makes the largest live"_test = [] {
        auto& sc = world::scene("tiers");
        sc.clear();
        int custom_draws = 0;
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::custom}, {400, world::Tier::Draw::promote}},
                                    .draw = [&](world::DrawContext& d) {
                                        ++custom_draws;
                                        d.list.fill_round_rect(d.screen, CornerRadii::all(6), mrender::Paint::solid(Color::hex(0x2563eb)));
                                    },
                                    .promote = [](const world::Scene& s, world::NodeRef n) -> Element {
                                        return column({.padding = 8}, {text({.id = "title", .text = std::string(s.text(n, "title"))})});
                                    },
                                    .role = Role::article});
        for (int i = 0; i < 100; ++i) {
            const auto n = sc.add({.kind = "card", .x = (i % 10) * 300.0, .y = (i / 10) * 200.0, .width = 240, .height = 160,
                                   .key = std::format("c{}", i), .fill = Color::hex(0x94a3b8), .radius = 8});
            sc.set(n, "title", std::format("Card {}", i));
        }
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .scene = "tiers", .x = 1350, .y = 1000, .zoom = 0.2, .width = 800, .height = 600})}));
        h.settle();
        // Far out: every card a box (48 px on screen), nothing custom, nothing live.
        expect(eq(custom_draws, 0));
        expect(count_rects(h.runtime().display_list()) >= 100) << "a hundred boxes, and the background";
        // Closer: the cards on screen are drawn by the kind, and only they.
        expect(eq(act(h, "main/board", "zoom_to", Value(Value::Map{{"zoom", Value(1.0)}})), std::int64_t{0}));
        h.settle();
        const int drawn = custom_draws;
        expect(drawn > 0) << "custom drawing happened";
        custom_draws = 0;
        h.step();  // nothing changed: nothing drawn again
        expect(eq(custom_draws, 0));
        // Close: the centred card is live — a node of the tree — and follows the camera.
        expect(eq(act(h, "main/board", "focus_node", Value(Value::Map{{"key", Value("c55")}})), std::int64_t{0}));
        h.settle();
        const auto live = h.tree().node("main/board/c55/column:0/title");
        expect(live && live->name == "Card 55") << "the live card's text is in the tree";
        const auto at = h.tree().node("main/board/c55");
        expect(at.has_value() && at->bounds.has_value()) << "the live card has bounds";
        if (at && at->bounds) {
            // It sits where its world rectangle is on screen.
            const auto b = *at->bounds;
            expect(std::abs(b.x + b.width / 2 - 400) < 2 && std::abs(b.y + b.height / 2 - 300) < 2) << std::format("centred: {} {} {}×{}", b.x, b.y, b.width, b.height);
        }
        // A wheel over the live card is the card's: the camera stays (a page's end is not a zoom).
        h.scroll({400, 300}, {0, -120});
        const auto still = h.tree().node("main/board/c55");
        expect(still && still->bounds && at && at->bounds && std::abs(still->bounds->x - at->bounds->x) < 1 && std::abs(still->bounds->width - at->bounds->width) < 1) << "the camera stayed";
        // Panning (a trackpad's two fingers off the card) moves it with the camera in the same frame.
        h.scroll({6, 6}, {-50, 0});
        const auto moved = h.tree().node("main/board/c55");
        expect(moved && moved->bounds && at && at->bounds && std::abs((moved->bounds->x - at->bounds->x) - 50) < 1) << "moved 50 px with the pan";
    };

    "live nodes of a scene made or filled after the canvas mounted: placed, and composed again when touched"_test = [] {
        // Kinds always live: a node is a card from its first pixel.
        const auto card = [](world::Scene& sc) {
            sc.kind("live", world::Kind{.tiers = {{0, world::Tier::Draw::promote}},
                                        .promote = [](const world::Scene& s, world::NodeRef n) -> Element {
                                            return text({.id = "title", .text = std::string(s.text(n, "title"))});
                                        }});
        };
        const auto add = [](world::Scene& sc, std::string_view key, double x, std::string title) {
            const auto n = sc.add({.kind = "live", .x = x, .y = 0, .width = 200, .height = 100, .key = key});
            sc.set(n, "title", std::move(title));
            return n;
        };
        Headless h({.size = {800, 600}});
        // Named before anything made it: the canvas watches it from mount.
        world::drop_scene("late");
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "made", .scene = "late", .x = 100, .y = 50, .width = 800, .height = 300}),
                                canvas({.id = "filled", .scene = "filled", .x = 100, .y = 50, .width = 800, .height = 300})}));
        auto& filled = world::scene("filled");
        filled.clear();
        card(filled);
        h.settle();
        expect(!h.tree().node("main/made/a")) << "nothing live yet";
        auto& late = world::scene("late");
        card(late);
        add(late, "a", 0, "Made later");
        h.settle();
        const auto made = h.tree().node("main/made/a/title");
        expect(made && made->name == "Made later") << "the scene made after mount: its node live";
        // Filled from a timer: in a frame before its paint, which must not
        // swallow the change the next frame's step places.
        h.runtime().after(hanim::seconds(0), [&] { add(filled, "b", 0, "From a timer"); });
        h.settle();
        const auto timed = h.tree().node("main/filled/b/title");
        expect(timed && timed->name == "From a timer") << "the node a timer added: live";
        // A node gone goes; a touched one is composed again from its columns.
        filled.remove(*filled.find("b"));
        add(filled, "c", 0, "Third");
        h.settle();
        expect(!h.tree().node("main/filled/b") && h.tree().node("main/filled/c/title")) << "the removed node gone, the added one live";
        const auto c = *filled.find("c");
        filled.set(c, "title", std::string("Renamed"));
        filled.touch(c);
        h.settle();
        const auto renamed = h.tree().node("main/filled/c/title");
        expect(renamed && renamed->name == "Renamed") << "the touched node composed again";
    };

    "a live node whose content changes while the camera moves, in one frame: both stand where the camera is"_test = [] {
        auto& sc = world::scene("changed-moving");
        sc.clear();
        sc.kind("live", world::Kind{.tiers = {{0, world::Tier::Draw::promote}}, .promote = [](const world::Scene&, world::NodeRef) -> Element { return box({.id = "body", .background = Color::hex(0x334455)}); }});
        const world::NodeRef changes = sc.add({.kind = "live", .x = 0, .y = 0, .width = 200, .height = 100, .key = "changes"});
        sc.add({.kind = "live", .x = 300, .y = 200, .width = 200, .height = 100, .key = "stays"});
        Headless h{HeadlessOptions{.size = {800, 600}}};
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "c", .promotion = "always", .scene = "changed-moving", .x = 250, .y = 150, .width = 800, .height = 600})}));
        h.settle();
        const NodeId view = h.runtime().find("main/c");
        expect(fatal(h.runtime().valid(view) && h.runtime().valid(h.runtime().find("main/c/changes")) && h.runtime().valid(h.runtime().find("main/c/stays"))));
        double zoom = 1, x = 250, y = 150;
        for (int frame = 0; frame < 6; ++frame) {
            if (frame % 2 == 0) sc.touch(changes);
            // The camera's three, one after another, as a program that has its own camera gives them.
            zoom *= 0.95, x += 7, y += 11;
            h.runtime().set(view, "zoom", Value(zoom));
            h.runtime().set(view, "x", Value(x));
            h.runtime().set(view, "y", Value(y));
            h.step();
            for (const auto& [key, left, top] : {std::tuple{"main/c/changes", 0.0, 0.0}, std::tuple{"main/c/stays", 300.0, 200.0}}) {
                const Rect at = h.runtime().screen_bounds(h.runtime().find(key));
                expect(std::abs(at.x - ((left - x) * zoom + 400)) < 0.1 && std::abs(at.y - ((top - y) * zoom + 300)) < 0.1)
                    << std::format("{}, frame {}: at {}, {}; by the camera {}, {}", key, frame, at.x, at.y, (left - x) * zoom + 400, (top - y) * zoom + 300);
            }
        }
    };

    "a wheel and a drag over a live node are the node's; with `live_input: shared`, what it leaves alone moves the camera"_test = [] {
        auto& sc = world::scene("live-input");
        sc.clear();
        sc.kind("live", world::Kind{.tiers = {{0, world::Tier::Draw::promote}}, .promote = [](const world::Scene&, world::NodeRef) -> Element { return box({.id = "body", .background = Color::hex(0x334455)}); }});
        sc.add({.kind = "live", .x = 0, .y = 0, .width = 400, .height = 300, .key = "one"});
        for (const std::string policy : {"kept", "shared"}) {
            Headless h{HeadlessOptions{.size = {800, 600}}};
            double zoom = 1;
            h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "c", .live_input = policy, .promotion = "always", .scene = "live-input", .x = 200, .y = 150,
                                                                           .on_camera_changed = [&](double, double, double to) { zoom = to; }, .width = 800, .height = 600})}));
            h.settle();
            expect(fatal(h.tree().node("main/c/one/body").has_value()));
            h.scroll({400, 300}, {0, -120}, false);  // a wheel's: nearer
            expect(eq(zoom > 1, policy == "shared")) << policy << zoom;
        }
    };

    "promotion: live at rest by default, at once with `always`, never with `never`"_test = [] {
        auto& sc = world::scene("promotion");
        sc.clear();
        sc.kind("live", world::Kind{.tiers = {{0, world::Tier::Draw::promote}},
                                    .promote = [](const world::Scene& s, world::NodeRef n) -> Element {
                                        return text({.id = "title", .text = std::string(s.key(n))});
                                    }});
        sc.add({.kind = "live", .x = -100, .y = 0, .width = 200, .height = 100, .key = "a"});
        sc.add({.kind = "live", .x = 600, .y = 0, .width = 200, .height = 100, .key = "b"});
        for (std::string_view policy : {"at_rest", "always", "never"}) {
            Headless h({.size = {800, 600}});
            Signal<std::string> promotion = signal(std::string(policy));
            h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "c", .promotion = promotion, .scene = "promotion", .x = 100, .y = 50, .width = 800, .height = 600})}));
            h.settle();
            expect(static_cast<bool>(h.tree().node("main/c/a/title")) == (policy != "never")) << std::format("{}: at rest, a", policy);
            // b comes into view while the camera moves.
            h.scroll({400, 300}, {400, 0});
            expect(static_cast<bool>(h.tree().node("main/c/b/title")) == (policy == "always")) << std::format("{}: moving, b", policy);
            h.settle();
            expect(static_cast<bool>(h.tree().node("main/c/b/title")) == (policy != "never")) << std::format("{}: at rest again, b", policy);
            // Changed while shown: the nodes follow.
            promotion.set(policy == "never" ? "at_rest" : "never");
            h.settle();
            expect(static_cast<bool>(h.tree().node("main/c/b/title")) == (policy == "never")) << std::format("{}: switched, b", policy);
        }
    };

    "a live node at the start view: placed by the camera it starts at, not the one before"_test = [] {
        auto& sc = world::scene("started");
        sc.clear();
        sc.kind("page", world::Kind{.tiers = {{0, world::Tier::Draw::promote}},
                                    .promote = [](const world::Scene&, world::NodeRef) -> Element { return text({.id = "t", .text = "a page"}); }});
        sc.add({.kind = "page", .x = 0, .y = 64, .width = 800, .height = 300, .key = "p"});
        sc.preset("p", {400, 214, 1});  // the page filling the view
        Headless h({.size = {800, 300}});
        h.mount("main", canvas({.id = "c", .scene = "started", .start = "preset:p", .width = 800, .height = 300}));
        h.settle();
        const auto box = h.runtime().find("main/p");  // a mounted element is its mount
        expect(box != NodeId{}) << "live";
        expect(std::abs(h.runtime().get(box, "translate_x").as_double(-1)) < 1e-3 && std::abs(h.runtime().get(box, "translate_y").as_double(-1)) < 1e-3) << std::format("at the view's corner: {} {}", h.runtime().get(box, "translate_x").json(), h.runtime().get(box, "translate_y").json());
        world::drop_scene("started");
    };

    "texture tiers: rasterised in the background, the nearest ready level stretched meanwhile, stale content kept until the new one is in"_test = [] {
        auto& sc = world::scene("textures");
        sc.clear();
        std::atomic<int> built = 0;
        sc.kind("doc", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}},
                                   .content = [&](const world::Scene& s, world::NodeRef n, mrender::DisplayList& dl) {
                                       ++built;
                                       const auto r = s.rect(n);
                                       dl.fill_rect({0, 0, static_cast<float>(r.width), static_cast<float>(r.height)},
                                                    Color::hex(static_cast<std::uint32_t>(s.number(n, "color", 0xdc2626))));
                                       dl.fill_rect({0, 0, static_cast<float>(r.width), 20}, Color::hex(0x1d4ed8));
                                   }});
        for (int i = 0; i < 12; ++i)
            sc.add({.kind = "doc", .x = (i % 4) * 300.0, .y = (i / 4) * 250.0, .width = 240, .height = 200, .key = std::format("d{}", i),
                    .fill = Color::hex(0x94a3b8)});
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board", .scene = "textures", .x = 570, .y = 350, .zoom = 0.6, .width = 800, .height = 600})}));
        h.step();
        // The first frame: boxes (nothing is rasterised yet).
        auto at = [&](world::NodeRef n) {
            const auto r = sc.rect(n);
            const Point p = world::Camera{570, 350, 0.6}.to_screen(r.x + r.width / 2, r.y + r.height / 2, {800, 600});
            return h.pixels().at(static_cast<int>(p.x), static_cast<int>(p.y));
        };
        const auto d5 = *sc.find("d5");
        const mrender::raster::Rgba8 grey = mrender::raster::premultiply(Color::hex(0x94a3b8)), red = mrender::raster::premultiply(Color::hex(0xdc2626));
        expect(at(d5) == grey) << "a box until its texture is in";
        h.settle();
        expect(built.load() >= 12) << std::format("every visible node's content was built ({})", built.load());
        expect(at(d5) == red) << "the texture, once in";
        // The content changes: the stale texture stays until the new one is in.
        sc.set(d5, "color", 0x16a34a);
        sc.touch(d5);
        h.step();
        expect(at(d5) == red) << "the old texture meanwhile, not a box";
        h.settle();
        expect(at(d5) == mrender::raster::premultiply(Color::hex(0x16a34a))) << "the new content";
        // Closer: a sharper level is asked for; the one in is stretched meanwhile, never a box.
        h.runtime().set(h.runtime().find("main/board"), "zoom", Value(2.5));
        h.runtime().set(h.runtime().find("main/board"), "x", Value(sc.rect(d5).x + 120));
        h.runtime().set(h.runtime().find("main/board"), "y", Value(sc.rect(d5).y + 100));
        h.step();
        const auto centre = h.pixels().at(400, 300);
        expect(centre == mrender::raster::premultiply(Color::hex(0x16a34a))) << "the coarser texture, stretched, at once";
        h.settle();
        expect(h.pixels().at(400, 300) == mrender::raster::premultiply(Color::hex(0x16a34a))) << "and the sharper one when it is in";
        h.runtime().set(h.runtime().find("main/board"), "zoom", Value(0.6));
        h.runtime().set(h.runtime().find("main/board"), "x", Value(570.0));
        h.runtime().set(h.runtime().find("main/board"), "y", Value(350.0));
        h.settle();
        // A tight memory budget: textures go, nodes fall back to boxes, and the frame still draws.
        h.runtime().set(h.runtime().find("main/board"), "cache_mb", Value(0.3));
        h.settle();
        int boxes = 0, textured = 0;
        for (int i = 0; i < 12; ++i) {
            const auto px = at(*sc.find(std::format("d{}", i)));
            boxes += px == grey;
            textured += !(px == grey);
        }
        expect(textured >= 1) << "what fits stays";
    };

    "lists that come back together enter within the frame's budget of glyphs, in the order asked for"_test = [] {
        auto& sc = world::scene("arrive");
        sc.clear();
        auto card = [](const world::Scene& s, world::NodeRef n) {
            return column({.width = Dim(static_cast<float>(s.rect(n).width)), .height = Dim(static_cast<float>(s.rect(n).height)), .background = Fill("surface")},
                          {text({.text = "twenty glyphs in all"})});
        };
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}}, .view = card});
        for (int i = 0; i < 6; ++i)
            sc.add({.kind = "card", .x = (i % 3) * 300.0, .y = (i / 3) * 250.0, .width = 240, .height = 200, .key = std::format("c{}", i), .fill = Color::hex(0x94a3b8)});
        Headless h({.size = {800, 600}});
        // Seventeen glyphs a card (the spaces draw none): two cards a frame fit forty, three do not.
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .arrive_glyphs = 40, .content = "lists", .scene = "arrive", .x = 420, .y = 225, .zoom = 0.8,
                                                                       .width = 800, .height = 600})}));
        const Canvas* c = h.runtime().component<Canvas>(h.runtime().find("main/board"));
        expect(c != nullptr);
        if (!c) return;
        h.step();  // asked for
        std::vector<std::size_t> listed;
        for (int frame = 0; frame < 6 && (listed.empty() || listed.back() < 6); ++frame) {
            h.step();
            listed.push_back(c->stats().listed);
        }
        expect(listed.size() >= 3 && listed.back() == 6) << std::format("all six in, over frames: {}", listed);
        for (std::size_t frame = 0; frame < listed.size(); ++frame)
            expect(listed[frame] - (frame ? listed[frame - 1] : 0) <= 2) << std::format("two a frame at the most: {}", listed);
        world::drop_scene("arrive");
    };

    "content as lists (D-188): a node's display list made once a revision and drawn under the camera — a zoom makes nothing again and stretches nothing"_test = [] {
        auto& sc = world::scene("lists");
        sc.clear();
        std::atomic<int> built = 0;
        sc.kind("doc", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}},
                                   .content = [&](const world::Scene& s, world::NodeRef n, mrender::DisplayList& dl) {
                                       ++built;
                                       const auto r = s.rect(n);
                                       dl.fill_rect({0, 0, static_cast<float>(r.width), static_cast<float>(r.height)},
                                                    Color::hex(static_cast<std::uint32_t>(s.number(n, "color", 0xdc2626))));
                                       dl.fill_rect({0, 0, static_cast<float>(r.width), 20}, Color::hex(0x1d4ed8));
                                   }});
        // A view beside them: laid out and painted on the pool, its list (not its pixels) what comes back.
        auto card = [](const world::Scene& s, world::NodeRef n) {
            return column({.width = Dim(static_cast<float>(s.rect(n).width)), .height = Dim(static_cast<float>(s.rect(n).height)), .background = Fill("surface")},
                          {box({.height = 40, .background = Fill(Color::hex(0x0ea5e9))}), text({.text = std::string(s.text(n, "title")), .style = "heading"})});
        };
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}}, .view = card});
        for (int i = 0; i < 12; ++i)
            sc.add({.kind = "doc", .x = (i % 4) * 300.0, .y = (i / 4) * 250.0, .width = 240, .height = 200, .key = std::format("d{}", i),
                    .fill = Color::hex(0x94a3b8)});
        const auto c0 = sc.add({.kind = "card", .x = 0, .y = 750, .width = 280, .height = 200, .key = "c0", .fill = Color::hex(0x94a3b8)});
        sc.set(c0, "title", "A card");
        world::Camera cam{570, 450, 0.6};
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .content = "lists", .scene = "lists", .x = cam.x, .y = cam.y, .zoom = cam.zoom,
                                                                       .width = 800, .height = 600})}));
        auto at = [&](world::NodeRef n, double dx, double dy) {
            const auto r = sc.rect(n);
            const Point p = cam.to_screen(r.x + dx, r.y + dy, {800, 600});
            return h.pixels().at(static_cast<int>(p.x), static_cast<int>(p.y));
        };
        const auto d5 = *sc.find("d5");
        const mrender::raster::Rgba8 red = mrender::raster::premultiply(Color::hex(0xdc2626)), blue = mrender::raster::premultiply(Color::hex(0x1d4ed8));
        h.step();
        h.settle();
        const Canvas* c = h.runtime().component<Canvas>(h.runtime().find("main/board"));
        expect(c != nullptr);
        if (!c) return;
        expect(at(d5, 120, 100) == red && at(d5, 120, 10) == blue) << "the content's own drawing, under the camera";
        expect(at(c0, 140, 20) == mrender::raster::premultiply(Color::hex(0x0ea5e9))) << "the view's band, from its list";
        expect(c->stats().listed == 13 && c->stats().textured == 0) << std::format("lists, not textures: {} listed, {} textured", c->stats().listed, c->stats().textured);
        const int once = built.load();
        expect(once == 12) << std::format("each content built once ({})", once);
        // Closer, in one frame: the same lists at the new scale, exact at once — nothing built, nothing stretched, nothing waited for.
        cam = {sc.rect(d5).x + 120, sc.rect(d5).y + 100, 2.5};
        const NodeId board = h.runtime().find("main/board");
        h.runtime().set(board, "zoom", Value(cam.zoom));
        h.runtime().set(board, "x", Value(cam.x));
        h.runtime().set(board, "y", Value(cam.y));
        h.step();
        expect(at(d5, 120, 100) == red && at(d5, 120, 19.5) == blue && at(d5, 120, 20.5) == red) << "the band's edge where it is, at two and a half times";
        expect(c->stats().stretched == 0 && c->stats().textured == 0 && built.load() == once) << std::format("built {} at the new zoom", built.load() - once);
        // The content changes: its list is made again in the frame that draws it.
        sc.set(d5, "color", 0x16a34a);
        sc.touch(d5);
        h.step();
        expect(at(d5, 120, 100) == mrender::raster::premultiply(Color::hex(0x16a34a))) << "the new content";
        expect(built.load() == once + 1) << "and only it was built again";
        world::drop_scene("lists");
    };

    "texture tiers from a view: laid out offscreen on the pool, the same pixels as the live node, drawn again in a new theme"_test = [] {
        auto& sc = world::scene("views");
        sc.clear();
        // One element for the texture and the live node: a card of the theme's surface, a coloured band, a title.
        auto card = [](const world::Scene& s, world::NodeRef n) {
            return column({.width = Dim(static_cast<float>(s.rect(n).width)), .height = Dim(static_cast<float>(s.rect(n).height)), .background = Fill("surface")},
                          {box({.height = 40, .background = Fill(Color::hex(static_cast<std::uint32_t>(s.number(n, "band", 0x7c3aed))))}),
                           text({.text = std::string(s.text(n, "title")), .style = "heading"})});
        };
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}, {700, world::Tier::Draw::promote}},
                                    .promote = card,
                                    .view = card});
        for (int i = 0; i < 6; ++i) {
            const auto n = sc.add({.kind = "card", .x = (i % 3) * 320.0, .y = (i / 3) * 260.0, .width = 280, .height = 220, .key = std::format("c{}", i),
                                   .fill = Color::hex(0x94a3b8)});
            sc.set(n, "title", std::format("Card {}", i));
        }
        sc.set(*sc.find("c4"), "band", 0x0ea5e9);
        const world::Camera cam{460, 240, 1.0};
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board", .scene = "views", .x = cam.x, .y = cam.y, .zoom = cam.zoom, .width = 800, .height = 600})}));
        h.step();
        const auto c4 = *sc.find("c4");
        auto at = [&](double wx, double wy) {
            const Point p = cam.to_screen(wx, wy, {800, 600});
            return h.pixels().at(static_cast<int>(p.x), static_cast<int>(p.y));
        };
        const auto band = [&] { return at(sc.rect(c4).x + 140, sc.rect(c4).y + 20); };
        expect(band() == mrender::raster::premultiply(Color::hex(0x94a3b8))) << "a box before its texture is in";
        h.settle();
        expect(band() == mrender::raster::premultiply(Color::hex(0x0ea5e9))) << "the view's band, from the texture";
        // The texture is the view's own pixels: the same region drawn live (promoted, at 1:1) is the same bytes.
        const Rect region = [&] {
            const Rect r = cam.to_screen(sc.rect(c4), {800, 600});
            return Rect{std::round(r.x), std::round(r.y), 280, 220};
        }();
        const auto textured = h.png(region);
        h.runtime().set(h.runtime().find("main/board"), "zoom", Value(1.0));
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::promote}}, .promote = card, .view = card});
        h.settle();
        const auto live = h.png(region);
        expect(textured && live && *textured == *live) << "the texture and the live node, byte for byte";
        // A new theme: drawn again in it.
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}}, .promote = card, .view = card});
        h.settle();
        const auto light = at(sc.rect(c4).x + 140, sc.rect(c4).y + 150);
        h.runtime().set_theme(Theme::dark_theme());
        h.settle();
        const auto dark = at(sc.rect(c4).x + 140, sc.rect(c4).y + 150);
        expect(light == mrender::raster::premultiply(Theme::light().color("surface")) && dark == mrender::raster::premultiply(Theme::dark_theme().color("surface"))) << "the card's surface follows the theme";
    };

    "frames drawn complete: any frame rendered directly is the one playing to it gives — textures at their level, live nodes at once"_test = [] {
        auto& sc = world::scene("complete");
        sc.clear();
        auto card = [](const world::Scene& s, world::NodeRef n) {
            return column({.width = Dim(static_cast<float>(s.rect(n).width)), .height = Dim(static_cast<float>(s.rect(n).height)), .background = Fill("surface")},
                          {box({.height = 30, .background = Fill(Color::hex(static_cast<std::uint32_t>(s.number(n, "band", 0x7c3aed))))}),
                           text({.text = std::string(s.text(n, "title")), .style = "heading"})});
        };
        sc.kind("card", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {40, world::Tier::Draw::texture}, {500, world::Tier::Draw::promote}},
                                    .promote = card,
                                    .view = card});
        for (int i = 0; i < 40; ++i) {
            const auto n = sc.add({.kind = "card", .x = (i % 8) * 300.0, .y = (i / 8) * 240.0, .width = 260, .height = 200, .key = std::format("k{}", i),
                                   .fill = Color::hex(0x94a3b8)});
            sc.set(n, "title", std::format("Card {}", i));
            sc.set(n, "band", 0x0ea5e9 + static_cast<double>(i * 0x0b0503));
        }
        // A camera path, a function of time: out from one card to the whole scene, then in to another.
        auto camera = [](double t) {
            const double u = std::clamp(t / 1.5, 0.0, 1.0);
            const double zoom = std::exp2(std::lerp(1.2, -2.6, u < 0.5 ? u * 2 : 2 - u * 2));
            return world::Camera{std::lerp(130.0, 2030.0, u), std::lerp(100.0, 1060.0, u), zoom};
        };
        auto frame = [&](Headless& h, std::int64_t i) {
            const world::Camera c = camera(static_cast<double>(i) / 60);
            const NodeId b = h.runtime().find("main/board");
            h.runtime().set(b, "x", Value(c.x));
            h.runtime().set(b, "y", Value(c.y));
            h.runtime().set(b, "zoom", Value(c.zoom));
            h.runtime().frame({seconds(static_cast<double>(i) / 60), {}});
            Hash hash;
            const auto& px = h.pixels();
            for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
            return hash.value();
        };
        auto made = [&] {
            auto h = std::make_unique<Headless>(HeadlessOptions{.size = {640, 360}, .complete_frames = true});
            h->mount("main", column({.width = 640, .height = 360}, {canvas({.id = "board", .scene = "complete", .zoom = 2.3, .width = 640, .height = 360})}));
            h->runtime().frame({seconds(0), {}});
            return h;
        };
        auto played = made();
        std::map<std::int64_t, std::uint64_t> seen;
        for (std::int64_t i = 0; i <= 90; ++i) seen[i] = frame(*played, i);
        const Canvas* c = played->runtime().component<Canvas>(played->runtime().find("main/board"));
        expect(c && c->stats().stretched == 0 && c->stats().promoted >= 1) << "the last frame: no stretched texture, the card it reached live";
        for (std::int64_t i : {90, 7, 45, 0, 23, 66, 89}) {
            auto direct = made();
            const auto direct_hash = frame(*direct, i);
            expect(direct_hash == seen[i]) << std::format("frame {} rendered directly: {:016x}, played: {:016x}", i, direct_hash, seen[i]);
        }
    };

    "semantics: what is on screen, the viewport's actions, and find over the whole scene"_test = [] {
        auto& sc = world::scene("search");
        sc.clear();
        sc.kind("note", world::Kind{.role = Role::article});
        for (int i = 0; i < 1000; ++i) {
            const auto n = sc.add({.kind = i % 2 ? "note" : "box", .x = (i % 40) * 150.0, .y = (i / 40) * 150.0, .width = 100, .height = 100,
                                   .key = std::format("n{}", i)});
            sc.set(n, "title", i % 100 == 7 ? std::format("Groceries {}", i) : std::format("Note {}", i));
        }
        sc.preset("overview", {3000, 1875, 0.12});
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .label = "Notes", .scene = "search", .x = 400, .y = 300, .zoom = 1, .width = 800, .height = 600})}));
        h.settle();
        const auto board = h.tree().node("main/board");
        expect(board && board->role == Role::canvas && board->name == "Notes");
        // Only what is on screen is stated (an 800×600 view of a 6000×3750 scene).
        std::size_t items = 0;
        for (const auto& n : h.tree().snapshot({}).nodes) items += n.id.starts_with("main/board/n");
        expect(items > 10 && items < 60) << std::format("{} items on screen", items);
        const auto n41 = h.tree().node("main/board/n41");
        expect(n41 && n41->role == Role::article && n41->name == "Note 41" && n41->bounds.has_value());
        // find: over the whole scene.
        Value found;
        expect(eq(act(h, "main/board", "find", Value(Value::Map{{"query", Value(Value::Map{{"name", Value("groceries")}})}}), &found), std::int64_t{0}));
        expect(found.list() && found.list()->size() == 10) << "ten groceries in the whole scene";
        expect(eq(act(h, "main/board", "find", Value(Value::Map{{"query", Value(Value::Map{{"near", Value(Value::List{Value(4000.0), Value(3000.0)})},
                                                                                            {"radius", Value(200.0)},
                                                                                            {"kind", Value("note")}})}}),
                     &found),
                 std::int64_t{0}));
        expect(found.list() && !found.list()->empty()) << "notes near a point";
        // The viewport's actions.
        expect(eq(act(h, "main/board", "camera_preset", Value(Value::Map{{"name", Value("overview")}})), std::int64_t{0}));
        h.settle();
        items = 0;
        for (const auto& n : h.tree().snapshot({}).nodes) items += n.id.starts_with("main/board/n");
        expect(eq(items, std::size_t{1000}));
        expect(act(h, "main/board", "camera_preset", Value(Value::Map{{"name", Value("nowhere")}})) != 0) << "an unknown view is refused";
        expect(eq(act(h, "main/board", "fit", Value(Value::Map{{"target", Value("n999")}})), std::int64_t{0}));
        h.settle();
        expect(h.tree().node("main/board/n999").has_value());
        // Several keys: all of them in view (one not in the scene left out); none: refused.
        expect(eq(act(h, "main/board", "fit", Value(Value::Map{{"target", Value(Value::List{Value("n0"), Value("n999"), Value("nowhere")})}})), std::int64_t{0}));
        h.settle();
        expect(h.tree().node("main/board/n0").has_value() && h.tree().node("main/board/n999").has_value()) << "the first and the last, both in view";
        expect(act(h, "main/board", "fit", Value(Value::Map{{"target", Value(Value::List{Value("nowhere")})}})) != 0) << "no key in the scene: refused";
    };

    "frame demand (D-70): the fastest while the camera moves on its own, none once it rests"_test = [] {
        auto& sc = world::scene("pacing");
        sc.clear();
        sc.add({.kind = "box", .x = 0, .y = 0, .width = 100, .height = 100, .key = "a", .fill = Color::hex(0x16a34a)});
        sc.add({.kind = "box", .x = 3000, .y = 2000, .width = 100, .height = 100, .key = "b", .fill = Color::hex(0x2563eb)});
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .scene = "pacing", .width = 800, .height = 600})}));
        h.settle();
        expect(h.runtime().frame_demand().idle()) << "at rest";
        Invocation call;
        call.actor = {"agent", "test", {}};
        call.args = Value{}.set("key", Value("b"));
        (void)h.tree().act("main/board", "focus_node", call);
        h.step();
        const auto& d = h.runtime().frame_demand();
        expect(!d.idle() && std::isinf(d.max_hz) && d.reason == "camera spring") << d.reason;
        h.settle();
        expect(h.runtime().frame_demand().idle()) << "settled: none";
    };

    "the page's time taken back (D-60): the camera as it was — before a flight, during it, after; paused, it waits"_test = [] {
        auto& sc = world::scene("retimed");
        sc.clear();
        sc.add({.kind = "box", .x = 0, .y = 0, .width = 100, .height = 100, .key = "a", .fill = Color::hex(0x16a34a)});
        sc.add({.kind = "box", .x = 3000, .y = 2000, .width = 100, .height = 100, .key = "b", .fill = Color::hex(0x2563eb)});
        sc.preset("far", {3050, 2050, 1});
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .scene = "retimed", .x = 50, .y = 50, .zoom = 1, .width = 800, .height = 600})}));
        h.settle();
        Runtime& rt = h.runtime();
        const Canvas* c = rt.component<Canvas>(rt.find("main/board"));
        const world::Camera home = c->camera();
        h.advance(seconds(1));
        const double flew = rt.now().count();
        expect(eq(act(h, "main/board", "camera_preset", Value(Value::Map{{"name", Value("far")}})), std::int64_t{0}));
        h.advance(seconds(0.2));
        const world::Camera mid = c->camera();
        const double mid_t = rt.now().count();
        h.settle();
        const world::Camera far = c->camera();
        expect(far.x == 3050 && far.y == 2050) << "flown there";
        expect(mid.x > home.x && mid.x < far.x) << "under way at 0.2 s";

        rt.pause_time(true);
        rt.seek_time(seconds(flew - 0.5));
        h.step();
        expect(c->camera() == home) << "before the flight: where it was";
        rt.seek_time(seconds(mid_t));
        h.step();
        expect(c->camera() == mid) << "during it: the very camera of that frame";
        for (int i = 0; i < 30; ++i) h.step();
        expect(c->camera() == mid) << "paused: it waits";
        expect(rt.frame_demand().idle()) << "and asks for no frames";
        rt.pause_time(false);
        h.settle();
        expect(c->camera() == far) << "played on: where the flight ends";

        // Taken back again, then moved by a person: a new course from there (what lay ahead is gone).
        rt.pause_time(true);
        rt.seek_time(seconds(flew - 0.5));
        h.step();
        rt.release_time();
        h.step();
        expect(c->camera() == far) << "let go: the time is the host's again, after the flight";
        expect(eq(act(h, "main/board", "pan_to", Value(Value::Map{{"x", Value(500.0)}, {"y", Value(400.0)}})), std::int64_t{0}));
        h.settle();
        expect(c->camera().x == 500 && c->camera().y == 400) << "moved on from there";
    };

    "input: the wheel zooms about the cursor, a drag pans, a fling glides"_test = [] {
        auto& sc = world::scene("input");
        sc.clear();
        sc.add({.kind = "box", .x = 0, .y = 0, .width = 100, .height = 100, .key = "a", .fill = Color::hex(0x16a34a)});
        auto x = signal(0.0), y = signal(0.0), zoom = signal(1.0);
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600}, {canvas({.id = "board", .scene = "input", .x = x, .y = y, .zoom = zoom, .width = 800, .height = 600})}));
        h.settle();
        // A wheel notch about (600, 300): that point stays put; the binding sees the camera.
        h.scroll({600, 300}, {0, -120}, false);
        h.step();
        expect(zoom.get() > 1) << "zoomed in";
        const double wx = x.get() + (600 - 400) / zoom.get();
        expect(std::abs(wx - 200) < 1e-6) << std::format("the point under the cursor stays: {}", wx);
        // A drag pans by what the pointer moved.
        const double x0 = x.get(), z = zoom.get();
        h.step({PointerEvent{.kind = PointerKind::down, .position = {400, 300}, .button = MouseButton::left, .buttons = 1}});
        h.step({PointerEvent{.kind = PointerKind::move, .position = {300, 300}, .buttons = 1}});
        expect(std::abs((x.get() - x0) - 100 / z) < 1e-6) << "dragged 100 px left: the camera moved right";
        // Released moving: it glides on, slowing, and stops.
        h.step({PointerEvent{.kind = PointerKind::move, .position = {280, 300}, .buttons = 1}});
        h.step({PointerEvent{.kind = PointerKind::up, .position = {280, 300}, .button = MouseButton::left}});
        const double released = x.get();
        h.advance(hanim::seconds(0.2));
        const double gliding = x.get();
        h.settle();
        expect(gliding > released && x.get() > gliding) << std::format("glides: {} → {} → {}", released, gliding, x.get());
    };
}};
