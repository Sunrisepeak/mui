// `tracks` as a person and an agent meet it: rows of clips over time read from data; each gesture of the pointer, the
// wheel and the keys told as one event, snapped where it comes near an end, the playhead or a marker; the same asked by
// its actions; every span an item a screen reader reads with its start and end; the same pixels on every platform.
import std;
import mlibs.text.harfbuzz;

import omui.ui.timeline;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.os;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

Value rows() {
    return Value::List{Value{}.set("id", "v").set("label", "Picture").set("kind", "video"), Value{}.set("id", "a").set("label", "Music").set("kind", "audio"),
                       Value{}.set("id", "w").set("label", "Over").set("kind", "video")};
}

// A clip a hand may do everything to, and one it may only move.
Value span(std::string_view id, std::string_view row, double start, double end, bool all = true) {
    Value one = Value{}.set("id", std::string(id)).set("row", std::string(row)).set("start", start).set("end", end).set("label", std::string(id)).set("moves", true);
    if (all)
        for (const std::string_view may : {"begins", "ends", "stretches", "splits", "removes", "closes", "changes_row"}) one.set(std::string(may), true);
    return one;
}

// The title 0–2 s and the fight 3–4.5 s on the picture, the theme 0.5–4 s under them, a marker at 2.5 s.
Value spans() { return Value::List{span("title", "v", 0, 2), span("fight", "v", 3, 4.5), span("theme", "a", 0.5, 4, false)}; }
Value markers() { return Value::List{Value{}.set("at", 2.5).set("name", "drop")}; }

// 120 pixels a second from x = 112 (the heads): a span's row is 46 pixels, under a ruler of 26.
float x_of(double seconds) { return 112 + static_cast<float>(seconds) * 120; }
float y_of(int row) { return 26 + 46.0f * static_cast<float>(row) + 23; }

struct Board {
    Headless h;
    std::vector<std::pair<std::string, std::string>> told;  // each event's name and arguments
    explicit Board(Value given = spans(), Value others = {}, Value marked = markers(), Size size = {772, 200}, double zoom = 120) : h([size] {
        HeadlessOptions options;
        options.size = size;
        options.fonts = &fonts();
        return options;
    }()) {
        Element e = tracks({.id = "cut", .markers = std::move(marked), .others = std::move(others), .rate = 30, .rows = rows(), .spans = std::move(given), .zoom = zoom});
        for (const std::string_view name : {"moved", "begun", "ended", "stretched", "split", "removed", "selected", "sought"})
            e.on(std::string(name), [this, name = std::string(name)](const Value& args) { told.emplace_back(name, args.json()); });
        h.mount("main", std::move(e));
        h.step();
    }
    Tracks& part() { return *h.runtime().component<Tracks>(h.runtime().find("main")); }
    PointerEvent event(PointerKind kind, Point at, Modifiers mods = {}) {
        PointerEvent e;
        e.kind = kind, e.position = at, e.button = MouseButton::left, e.buttons = kind == PointerKind::up ? 0u : 1u, e.mods = mods;
        return e;
    }
    // A press, a few moves and a release: one gesture.
    void drag(Point from, Point to, Modifiers mods = {}) {
        h.step({event(PointerKind::down, from, mods)});
        for (int part = 1; part <= 4; ++part) h.step({event(PointerKind::move, {from.x + (to.x - from.x) * part / 4, from.y + (to.y - from.y) * part / 4}, mods)});
        h.step({event(PointerKind::up, to, mods)});
        h.step();
    }
    void click(Point at, Modifiers mods = {}) {
        h.step({event(PointerKind::down, at, mods)});
        h.step({event(PointerKind::up, at, mods)});
        h.step();
    }
    void key(Key key, Modifiers mods = {}) {
        KeyEvent e;
        e.kind = KeyKind::down, e.key = key, e.mods = mods;
        h.step({e});
        e.kind = KeyKind::up;
        h.step({e});
        h.step();
    }
    // What was told last, and nothing left.
    std::string last(std::string_view name) {
        std::string out;
        for (const auto& [event, args] : told)
            if (event == name) out = args;
        told.clear();
        return out;
    }
    std::size_t count(std::string_view name) const {
        return static_cast<std::size_t>(std::ranges::count(told, name, &std::pair<std::string, std::string>::first));
    }
    bool act(std::string_view path, std::string_view action, Value args = {}) {
        Invocation c;
        c.actor = {"agent", "test", {}};
        c.args = std::move(args);
        const Envelope answer = h.tree().act(path, action, c);
        h.step();
        return answer.exit_code() == std::optional<int>(0);
    }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& each : h.tree().snapshot({}).nodes)
            if (each.id == id) return each;
        return std::nullopt;
    }
    std::uint64_t pixels() {
        Hash hash;
        const auto& drawn = h.pixels();
        for (int y = 0; y < drawn.height(); ++y) hash.bytes(std::as_bytes(std::span(drawn.row(y), static_cast<std::size_t>(drawn.width()))));
        return std::stoull(hash.hex(), nullptr, 16);
    }
};

Value list(std::initializer_list<std::string_view> ids) {
    Value::List out;
    for (const std::string_view id : ids) out.emplace_back(std::string(id));
    return Value(std::move(out));
}

}  // namespace

UTest cases{"omui.ui.timeline.tracks", [] {

    test("an agent's action on a clip leaves what the person chose, refused or done") = [] {
        Board board;
        board.click({x_of(1), y_of(0)});  // the person chooses the title
        expect(eq(board.last("selected"), std::string(R"({"items":["title"]})")));
        expect(board.act("main/fight", "increment"));
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"fight","start":3.033333333333333,"row":"v"}]})"))) << "it moves the clip it names";
        expect(!board.act("main/theme", "end_span", Value{}.set("time", 6))) << "not dragged";
        expect(board.act("main/fight", "split_spans", Value{}.set("time", 3.5)));
        expect(board.act("main/fight", "remove_spans"));
        expect(eq(board.count("selected"), std::size_t{0})) << "the person's choice is theirs";
        const auto title = board.node("main/title"), fight = board.node("main/fight");
        expect(fatal(title && fight));
        expect(title->states.has(State::selected) && !fight->states.has(State::selected));
        // Said by the action whose name says it chooses: that one does.
        expect(board.act("main/fight", "select"));
        expect(eq(board.last("selected"), std::string(R"({"items":["fight"]})")));
    };

    test("a clip the person drags is held, the others are not") = [] {
        Board board;
        board.h.step({board.event(PointerKind::down, {x_of(1), y_of(0)})});
        board.h.step({board.event(PointerKind::move, {x_of(1.5), y_of(0)})});
        const auto act = [&](std::string_view path) {
            Invocation call;
            call.actor = {"agent", "ada", {}};
            call.remote = true;
            return board.h.runtime().act_item(board.h.runtime().find("main"), path, "increment", call).exit_code().value_or(-1);
        };
        expect(act("title") == 1) << "under the person's hand";
        expect(act("fight") == 0) << "another clip";
        board.h.step({board.event(PointerKind::up, {x_of(1.5), y_of(0)})});
    };

    test("shown whole until someone takes hold of the view, whatever its length and its width; from then on it stays as it is") = [] {
        for (const double length : {4.5, 64.25, 3600.0}) {
            Board board(Value::List{span("first", "v", 0, length / 2), span("last", "a", length / 2, length)}, {}, Value::List{}, {772, 200}, 0);
            const auto ends = [&] {
                const auto box = board.part().box_of("last");
                return box ? box->x + box->width : 0.0f;
            };
            expect(ends() > 772 * 0.9f && ends() <= 772) << length << " s ends at " << ends();
            const auto node = board.h.runtime().find("main");
            expect(board.h.runtime().get(node, "zoom").as_double() == 0) << "nobody has";
            // Pressed on the ruler: the view is the one it was, and the person's from here.
            const float was = ends();
            board.h.step({board.event(PointerKind::down, {300, 10})});
            board.h.step({board.event(PointerKind::up, {300, 10})});
            expect(std::abs(ends() - was) < 0.01f && board.h.runtime().get(node, "zoom").as_double() > 0) << ends() << " " << was;
            board.h.runtime().set(node, "spans", Value::List{span("first", "v", 0, length / 2), span("last", "a", length / 2, length * 2)});
            board.h.step();
            expect(ends() > 772) << "one longer does not change it";
        }
    };

    test("a zoom, a start and a rate no view can be are brought into theirs") = [] {
        for (const double zoom : {0.0, -10.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
            Board board;
            board.h.runtime().set(board.h.runtime().find("main"), "zoom", Value(zoom));
            board.h.runtime().set(board.h.runtime().find("main"), "start", Value(-std::numeric_limits<double>::infinity()));
            board.h.runtime().set(board.h.runtime().find("main"), "rate", Value(std::numeric_limits<double>::infinity()));
            (void)board.pixels();  // drawn: a frame that ends
            const auto node = board.node("main");
            expect(fatal(node.has_value()));
            expect(node->value.get("zoom") != nullptr);
        }
    };

    test("data read: a row each, one of its own for a span with none; what is wrong said, the rest shown") = [] {
        Board board(Value::List{span("title", "v", 0, 2), Value{}.set("id", "loose").set("start", 1).set("end", 2), Value{}.set("id", "title").set("start", 0).set("end", 1)});
        const auto node = board.node("main");
        expect(fatal(node.has_value()));
        expect(node->description.contains("spans[2]") && node->description.contains("another span's")) << node->description;
        const Value* shown = node->value.get("rows");
        expect(fatal(shown && shown->list()));
        expect(eq(shown->list()->size(), std::size_t{4})) << shown->json() << " — the three rows and the loose span's own";
    };

    test("a clip dragged whole, by its beginning, by its end, with Alt its end stretched: each one event, snapped near an end or a marker") = [] {
        Board board;
        // The title by half a second: its end comes to the marker at 2.5 s.
        board.drag({x_of(1), y_of(0)}, {x_of(1.48), y_of(0)});
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":0.5,"row":"v"}]})")));
        // The fight back by 0.97 s: its beginning comes to the title's end.
        board.drag({x_of(3.75), y_of(0)}, {x_of(2.78), y_of(0)});
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"fight","start":2,"row":"v"}]})")));
        // With Ctrl (Cmd) held it goes where the hand does.
        board.drag({x_of(3.75), y_of(0)}, {x_of(2.75), y_of(0)}, primary_modifier());
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"fight","start":2,"row":"v"}]})"))) << "free: exactly a second";
        board.drag({x_of(2) - 2, y_of(0)}, {x_of(2.48), y_of(0)});
        expect(eq(board.last("ended"), std::string(R"({"id":"title","time":2.5})")));
        board.drag({x_of(0) + 2, y_of(0)}, {x_of(0.3) + 2, y_of(0)});
        expect(eq(board.last("begun"), std::string(R"({"id":"title","time":0.3})")));
        board.drag({x_of(2) - 2, y_of(0)}, {x_of(2.8) - 2, y_of(0)}, Modifier::alt);
        expect(eq(board.last("stretched"), std::string(R"({"id":"title","time":2.8})")));
        // To the other row of its kind, never to one of another.
        board.drag({x_of(1), y_of(0)}, {x_of(1), y_of(2)});
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":0,"row":"w"}]})")));
        board.drag({x_of(1), y_of(0)}, {x_of(1), y_of(1)});
        expect(eq(board.count("moved"), std::size_t{0})) << "the music's row takes no picture";
    };

    test("chosen by a click, more with Shift or a box; moved together; the ruler puts the playhead; the wheel zooms under the pointer") = [] {
        Board board;
        board.click({x_of(1), y_of(0)});
        expect(eq(board.last("selected"), std::string(R"({"items":["title"]})")));
        board.click({x_of(3.5), y_of(0)}, Modifier::shift);
        expect(eq(board.last("selected"), std::string(R"({"items":["title","fight"]})")));
        board.drag({x_of(1), y_of(0)}, {x_of(2), y_of(0)}, primary_modifier());
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":1,"row":"v"},{"id":"fight","start":4,"row":"v"}]})")));
        board.click({x_of(2.5), y_of(2)});
        expect(eq(board.last("selected"), std::string(R"({"items":[]})"))) << "the ground: none";
        board.drag({x_of(2.7), y_of(2)}, {x_of(3.2), y_of(0)});
        expect(eq(board.last("selected"), std::string(R"({"items":["fight","theme"]})")));
        board.click({x_of(2), 10});
        expect(eq(board.last("sought"), std::string(R"({"time":2})")));
        // A mouse's wheel: zoom about the moment under the pointer.
        WheelEvent wheel;
        wheel.position = {x_of(2), y_of(0)};
        wheel.delta = {0, -120};  // turned away from the hand: nearer
        board.h.step({wheel});
        const double zoom = board.part().props.zoom, start = board.part().props.start;
        expect(zoom > 120.0) << zoom;
        expect(std::abs((x_of(2) - 112) / zoom + start - 2) < 1e-6) << "the moment under the pointer stays: " << start << " at " << zoom;
        // A trackpad's sideways movement goes along, later as the fingers go left; up and down is the rows' holder's.
        wheel.precise = true, wheel.delta = {60, 0};
        board.h.step({wheel});
        expect(std::abs(board.part().props.start - (start + 60 / zoom)) < 1e-9) << board.part().props.start;
    };

    test("the keys: arrows a frame, ten with Shift; S cuts at the playhead; Delete takes out, Shift+Delete closes the gap; Escape chooses none") = [] {
        Board board;
        board.click({x_of(1), y_of(0)});
        board.key(Key::right);
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":)") + std::format("{}", 1.0 / 30) + R"(,"row":"v"}]})"));
        board.key(Key::left, Modifier::shift);
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":0,"row":"v"}]})"))) << "none before 0";
        board.click({x_of(1.5), 10});
        board.key(Key::s);
        expect(eq(board.last("split"), std::string(R"({"items":["title"],"time":1.5})")));
        board.key(Key::delete_);
        expect(eq(board.last("removed"), std::string(R"({"close":false,"items":["title"]})")));
        board.key(Key::delete_, Modifier::shift);
        expect(eq(board.last("removed"), std::string(R"({"close":true,"items":["title"]})")));
        board.key(Key::escape);
        expect(eq(board.last("selected"), std::string(R"({"items":[]})")));
    };

    test("an agent does what a hand does by the actions; each span an item with its start and end, moved a frame by the tree") = [] {
        Board board;
        const auto title = board.node("main/title");
        expect(fatal(title.has_value()));
        expect(title->value.get("start")->as_double() == 0.0 && title->value.get("end")->as_double() == 2.0 && title->bounds.has_value()) << title->value.json();
        expect(board.act("main/title", "select"));
        expect(eq(board.last("selected"), std::string(R"({"items":["title"]})")));
        expect(board.act("main/title", "increment"));
        expect(eq(board.count("moved"), std::size_t{1}));
        board.told.clear();
        expect(board.act("main", "move_spans", Value{}.set("by", 0.5).set("row", "w")));
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":0.5,"row":"w"}]})")));
        expect(board.act("main", "begin_span", Value{}.set("id", "fight").set("time", 3.5)));
        expect(eq(board.last("begun"), std::string(R"({"id":"fight","time":3.5})")));
        expect(board.act("main", "end_span", Value{}.set("id", "fight").set("time", 5)));
        expect(board.act("main", "stretch_span", Value{}.set("id", "fight").set("time", 6)));
        expect(eq(board.count("ended"), std::size_t{1}) && eq(board.count("stretched"), std::size_t{1}));
        board.told.clear();
        expect(!board.act("main", "end_span", Value{}.set("id", "theme").set("time", 6))) << "the theme's end is not dragged";
        expect(!board.act("main", "move_spans", Value{}.set("by", 0).set("row", "a"))) << "a picture goes to no music's row";
        expect(board.act("main", "seek_to", Value{}.set("time", 3.5)));
        expect(board.act("main", "select", Value{}.set("items", list({"fight"}))));
        expect(board.act("main", "split_spans", Value{}.set("time", 3.5)));
        expect(eq(board.last("split"), std::string(R"({"items":["fight"],"time":3.5})")));
        expect(board.act("main", "fit_view"));
        expect(board.part().props.zoom < 772.0 / 4.5 && board.part().props.start == 0.0) << board.part().props.zoom;
    };

    test("a drag goes on while others move about it") = [] {
        Board board;
        board.h.step({board.event(PointerKind::down, {x_of(1), y_of(0)})});
        board.h.step({board.event(PointerKind::move, {x_of(1.5), y_of(0)})});
        board.h.runtime().set(board.h.runtime().find("main"), "others", Value(Value::List{Value{}.set("who", "agent:ada").set("hue", 1).set("span", "theme")}));
        board.h.step({board.event(PointerKind::move, {x_of(2), y_of(0)}, primary_modifier())});
        board.h.step({board.event(PointerKind::up, {x_of(2), y_of(0)}, primary_modifier())});
        expect(eq(board.last("moved"), std::string(R"({"items":[{"id":"title","start":1,"row":"v"}]})")));
    };

    test("pinned: rows, clips, markers as density, another's place and hold, a chosen clip; light and dark, two zooms") = [] {
        std::vector<Value> marked;
        for (int index = 0; index < 120; ++index) marked.push_back(Value{}.set("at", 4.6 + index * 0.005));
        marked.push_back(Value{}.set("at", 2.5).set("name", "drop"));
        const Value others = Value::List{Value{}.set("who", "agent:ada").set("hue", 1).set("span", "theme").set("holds", true),
                                         Value{}.set("who", "agent:grace").set("hue", 2).set("row", "w").set("from", 1).set("to", 3).set("holds", true),
                                         Value{}.set("who", "agent:ada").set("hue", 1).set("span", "fight")};
        const auto out = scratch_dir("ui-tracks");
        std::vector<std::string> seen;
        for (const bool dark : {false, true})
            for (const double zoom : {120.0, 400.0}) {
                Board board(spans(), others, Value(Value::List(marked.begin(), marked.end())));
                if (dark) board.h.runtime().set_theme(Theme::dark_theme());
                board.act("main", "select", Value{}.set("items", list({"title"})));
                board.act("main", "seek_to", Value{}.set("time", 1.5));
                if (zoom != 120) board.act("main", "scale_view", Value{}.set("factor", zoom / 120).set("about", 1.5));
                board.h.step();
                expect(board.h.save_png(out / std::format("tracks-{}-{}.png", dark ? "dark" : "light", static_cast<int>(zoom))).has_value());
                seen.push_back(std::format("{:016x}", board.pixels()));
            }
        std::println("    tracks {}", seen);
        expect(seen == std::vector<std::string>{"1afed57e80ff953f", "5b7400cb9e3a6962", "9faa581851e2efd1", "dae39adec126ac39"}) << std::format("{}", seen);
    };
}};

// 200 clips on 10 rows and 5,000 markers: a frame of a scroll.
static Bench tracks_scroll{"omui/tracks/scroll-200-5000",
             skip_if{mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty(), "a time is of a release build on a machine nothing else uses: OMUI_BENCH=1"},
             at_most{"frame.p95", 0.002}, [] {
    Value::List rows_given, spans_given, marked;
    for (int row = 0; row < 10; ++row) rows_given.push_back(Value{}.set("id", std::format("r{}", row)).set("kind", row % 2 ? "audio" : "video"));
    for (int index = 0; index < 200; ++index)
        spans_given.push_back(span(std::format("c{}", index), std::format("r{}", index % 10), (index / 10) * 2.0, (index / 10) * 2.0 + 1.5));
    for (int index = 0; index < 5000; ++index) marked.push_back(Value{}.set("at", index * 0.008));
    Headless h([] {
        HeadlessOptions options;
        options.size = {1280, 26 + 460};
        options.fonts = &fonts();
        return options;
    }());
    h.mount("main", tracks({.id = "cut", .markers = Value(std::move(marked)), .rows = Value(std::move(rows_given)), .spans = Value(std::move(spans_given)), .zoom = 120}));
    h.step();
    WheelEvent wheel;
    wheel.position = {600, 200};
    wheel.precise = true;
    int frame = 0;
    bench::each("frame", [&](bench::lap&) {
        wheel.delta = {(frame++ / 100) % 2 ? -30.0f : 30.0f, 0};
        h.step({wheel});
    });
}};
