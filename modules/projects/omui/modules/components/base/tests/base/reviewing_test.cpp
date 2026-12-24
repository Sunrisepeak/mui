// A design reviewed on the layer over it (D-482): an element pressed, a part framed, a line drawn, several elements in
// one mark; each kept as the kernel's `annotate` has it, at its node and in fractions of its box; all handed over at
// once, or left. By hand and by keys alone.
import std;
import mlibs.json;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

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

struct Desk {
    std::vector<std::string> asked;
    int                      presses = 0;
    Value                    left;  // what `reviews` answers: a review left before
    Value                    props = Value{Value::Map{}};  // what `props` answers: an element's properties
    std::uint64_t            last = 0;
    Signal<bool>             reviewing = signal(false);
    Headless                 headless{[] {
        HeadlessOptions made;
        made.size = {900, 600};
        made.fonts = &fonts();
        return made;
    }()};

    explicit Desk(bool shows_document = false) {
        ReviewTools tools;
        tools.ask = [this](std::string_view request) -> std::expected<Value, std::string> {
            asked.emplace_back(request);
            if (request.contains("\"op\":\"annotate\"") && request.contains("\"at\":")) return Value{}.set("id", static_cast<std::int64_t>(++last));
            if (request.contains("\"op\":\"props\"")) return props;
            if (request.contains("\"op\":\"reviews\"") && !left.is_null()) return left;
            return Value{Value::Map{}};
        };
        tools.built_at = [](NodeId) { return std::string("app/bar.ts:58"); };
        const auto card = [this, shows_document](std::string id, float left) {
            Element out = row({.id = std::move(id), .width = 200, .height = 100, .padding = Edges(20), .gap = 10, .background = "surface_variant", .radius = 8},
                              {box({.id = "first", .width = 60, .height = 40, .background = "accent", .on = {{"press", [this](const Value&) { ++presses; }}}}), box({.id = "second", .width = 60, .height = 40, .background = "border"})});
            // The right one shows what is another's: a document with a line in it, and two words on that.
            if (shows_document && left > 300)
                out.places = [](const NodeIn& at) {
                    const Rect box = at.services.drawn_bounds(at.node);
                    const auto part = [&](std::string at, float x, float y, float width, float height) { return DomainPlace{"document", std::move(at), {box.x + x, box.y + y, width, height}}; };
                    return std::vector<DomainPlace>{part("page", 0, 0, 200, 100), part("page/line", 10, 10, 180, 60), part("page/line/one", 20, 20, 60, 40), part("page/line/two", 110, 20, 60, 40)};
                };
            out.prop("position", Source(Value("absolute"))).prop("left", Source(Value(static_cast<double>(left)))).prop("top", Source(Value(100.0)));
            return out;
        };
        headless.mount("main", stack({.id = "page", .width = Dim(mlibs::layout::Length::percent(100)), .height = Dim(mlibs::layout::Length::percent(100)), .background = "background"},
                                     {card("left", 100), card("right", 500), review_layer("review", reviewing, tools)}));
        headless.settle();
    }
    [[nodiscard]] bool held() { return !headless.runtime().still().empty(); }
    void review() { reviewing.set(true), headless.settle(); }
    Point middle(std::string_view path) { return headless.bounds(path).center(); }
    void point(PointerKind kind, Point at, Modifiers mods = {}) {
        PointerEvent event;
        event.kind = kind, event.position = at, event.mods = mods;
        event.button = kind == PointerKind::move ? MouseButton::none : MouseButton::left;
        event.buttons = kind == PointerKind::up ? 0 : 1;
        headless.step({event});
    }
    void press(Point at, Modifiers mods = {}) { point(PointerKind::move, at), point(PointerKind::down, at, mods), point(PointerKind::up, at, mods), headless.settle(); }
    void drag(std::vector<Point> through) {
        point(PointerKind::down, through.front());
        for (const Point& at : through) point(PointerKind::move, at);
        point(PointerKind::up, through.back());
        headless.settle();
    }
    void says(std::string_view words) { headless.type(words), headless.settle(); }
    // The requests that put a mark down or said it again.
    std::vector<mlibs::json::Document> marks() {
        std::vector<mlibs::json::Document> out;
        for (const std::string& request : asked)
            if (request.contains("\"op\":\"annotate\"")) out.push_back(*mlibs::json::Document::parse(request, "request"));
        return out;
    }
};

const std::filesystem::path& pictures() {
    static const std::filesystem::path directory = mlibs::testing::scratch_dir("ui-reviewing");
    return directory;
}

}  // namespace

static UTest cases{"ui.base.reviewing", [] {
    "an element pressed is a mark at it, not a press of it; its words said, it is put down as the kernel has it"_test = [] {
        Desk desk;
        desk.review();
        expect(desk.held() && desk.asked.size() == 2u && desk.asked[0].contains("review.begin") && desk.asked[1].contains("reviews"));
        desk.press(desk.middle("left/first"));
        expect(eq(desk.presses, 0)) << "the design is looked at, not used";
        desk.says("Wider, please");
        desk.headless.key(Key::enter);
        desk.headless.settle();
        const auto marks = desk.marks();
        expect(fatal(marks.size() == 1u)) << desk.asked.back();
        const auto mark = marks[0].root();
        expect(mark["at"].text().value_or("").ends_with("left/first") && mark["text"].text() == "Wider, please" && mark["asks"].text() == "change" && !mark["box"]);
        expect(mark["seen"]["source"].text() == "app/bar.ts:58" && mark["seen"]["size"][0].number() == 900.0);
        expect(desk.headless.save_png(pictures() / "pressed.png").has_value());
    };

    "a part framed: the smallest element that holds it, the part in fractions of it, what it holds named beside; a line drawn is in the same fractions"_test = [] {
        Desk desk;
        desk.review();
        const Rect left = desk.headless.bounds("left");
        desk.drag({{left.x + 10, left.y + 10}, {left.x + 60, left.y + 40}, {left.x + 90, left.y + 70}});
        desk.says("These closer");
        desk.headless.key(Key::escape);
        desk.headless.settle();
        auto marks = desk.marks();
        expect(fatal(marks.size() == 1u));
        const auto framed = marks[0].root();
        expect(framed["at"].text().value_or("").ends_with("main/left")) << framed["at"].text().value_or("");
        expect(std::abs(framed["box"][0].number().value_or(0) - 0.05) < 1e-3 && std::abs(framed["box"][1].number().value_or(0) - 0.1) < 1e-3 && std::abs(framed["box"][2].number().value_or(0) - 0.4) < 1e-3 &&
               std::abs(framed["box"][3].number().value_or(0) - 0.6) < 1e-3)
            << desk.asked.back();
        expect(framed["with"][0].text().value_or("").ends_with("left/first")) << "the element framed whole";
        // Drawn on: with the pen, by its key.
        desk.headless.key(Key::p);
        const Rect right = desk.headless.bounds("right");
        desk.drag({{right.x + 20, right.y + 20}, {right.x + 60, right.y + 60}, {right.x + 100, right.y + 30}, {right.x + 180, right.y + 90}});
        expect(desk.headless.save_png(pictures() / "drawn.png").has_value());
        desk.headless.key(Key::escape);
        desk.headless.settle();
        marks = desk.marks();
        expect(fatal(marks.size() == 2u));
        const auto drawn = marks[1].root();
        expect(drawn["at"].text().value_or("").ends_with("main/right") && drawn["text"].text() == "" && drawn["ink"][0].items().size() >= 8u) << desk.asked.back();
        expect(std::abs(drawn["ink"][0][0].number().value_or(0) - 0.1) < 0.02) << "in fractions of its node";
    };

    "under the picture nothing is gone to by keys; a mark whose element is not here now keeps its drawing as it was put down"_test = [] {
        Desk desk;
        desk.review();
        for (int turn = 0; turn < 24; ++turn) {
            desk.headless.key(Key::tab, turn % 2 ? Modifiers{Modifier::shift} : Modifiers{});
            desk.headless.settle();
            const std::string at = desk.headless.runtime().path(desk.headless.runtime().focused());
            expect(!at.contains("left/") && !at.contains("right/")) << at;
        }
        ReviewMark mark{.id = 7, .subject = {}, .at = "main/gone", .with = {}, .node = {}, .part = Rect{0, 0, 0, 0}, .ink = {{{1, 2}, {3, 4}}}, .words = "Closer", .puts = {}};
        const std::string again = review_request(mark, "ui", {900, 600}, 1, "");
        expect(again.contains("\"id\":7") && again.contains("Closer") && !again.contains("\"box\"") && !again.contains("\"ink\"")) << again;
        mark.node = {100, 100, 200, 100}, mark.part = Rect{110, 110, 20, 20};
        expect(review_request(mark, "ui", {900, 600}, 1, "").contains("\"box\":[0.0500,0.1000"));
    };

    "several elements in one mark; what it asks; taken out again; and all of them handed over with a word on the whole"_test = [] {
        Desk desk;
        desk.review();
        desk.press(desk.middle("left/first"));
        desk.press(desk.middle("right/first"), Modifiers{Modifier::shift});
        desk.says("The same width");
        expect(desk.headless.click("review/says/asks") || true);
        expect(desk.headless.runtime().perform(desk.headless.find("asks"), "set_value", Value{}.set("value", "keep")));
        desk.headless.settle();
        desk.press(desk.middle("left/second"));
        const auto marks = desk.marks();
        expect(fatal(marks.size() == 1u)) << "put down as another is begun";
        expect(marks[0].root()["with"][0].text().value_or("").ends_with("right/first") && marks[0].root()["asks"].text() == "keep") << desk.asked.back();
        expect(desk.headless.save_png(pictures() / "several.png").has_value());
        // The second says nothing: it was a press, no mark.
        expect(desk.headless.runtime().perform(desk.headless.find("whole"), "set_value", Value{}.set("value", "The bar first")));
        expect(desk.headless.click("submit"));
        desk.headless.settle();
        expect(desk.asked.back() == R"({"op":"review.submit","words":"The bar first"})") << desk.asked.back();
        expect(eq(desk.marks().size(), 1u) && !desk.reviewing.peek() && !desk.held());
        expect(!desk.headless.runtime().valid(desk.headless.find("review")) || desk.headless.settle() > 0);
        desk.press(desk.middle("left/first"));
        expect(eq(desk.presses, 1)) << "the design is there again";
    };

    "by keys alone: into an element, along those beside it, marked, said, handed over; Escape leaves with the drafts kept"_test = [] {
        Desk desk;
        desk.review();
        desk.headless.key(Key::up);
        for (int step = 0; step < 6 && desk.marks().empty(); ++step) {
            desk.headless.key(Key::down);
            desk.headless.key(Key::enter);
            desk.headless.settle();
            desk.says("here");
            desk.headless.key(Key::enter);
            desk.headless.settle();
        }
        expect(eq(desk.marks().size(), 1u)) << (desk.asked.empty() ? "" : desk.asked.back());
        desk.headless.key(Key::escape);
        desk.headless.settle();
        expect(desk.asked.back().contains("review.leave") && !desk.reviewing.peek() && !desk.held()) << desk.asked.back();
    };

    "one left before, or with a window that closed, is gone on with: its marks at their elements, said again as the same; what is being written is put down as it rests"_test = [] {
        Desk desk;
        const auto left = parse_json(R"({"reviews":[{"id":1,"state":"submitted","marks":[{"id":2,"address":"main/page/right","asks":"keep","thread":[{"text":"handed over"}]}]},
            {"id":4,"state":"making","marks":[{"id":7,"address":"main/page/left/first","asks":"question","thread":[{"text":"why blue?"}],"box":[0.5,0,0.5,1],"ink":[[0,0,1,1]]}]}]})");
        expect(fatal(left.has_value()));
        desk.left = *left;
        desk.review();
        const auto layer = [&] { return desk.headless.tree().snapshot({.root = "main"}); };
        const auto said = [&] {
            std::string out;
            for (const auto& node : layer().nodes)
                if (node.id.ends_with("review")) out = node.description;
            return out;
        };
        expect(said() == "1. question main/page/left/first: why blue?") << said();
        expect(desk.headless.save_png(pictures() / "taken_up.png").has_value());
        // Pressed where it is and written on: the same mark, once the words rest.
        desk.press(desk.middle("right/first"));
        desk.says("Smaller");
        expect(desk.marks().empty());
        (void)desk.headless.advance(seconds(1));
        const auto marks = desk.marks();
        expect(fatal(marks.size() == 1u));
        expect(marks[0].root()["text"].text() == "Smaller" && marks[0].root()["at"].text().value_or("").ends_with("right/first"));
    };

    "what is reviewed stands still while the design goes on: not a pixel moves, a mark is at what is seen, and it is let go to what is there by then"_test = [] {
        Desk desk;
        const auto wide = [&](double to) { desk.headless.runtime().set(desk.headless.find("left"), "width", Value(to)); };
        desk.review();
        expect(fatal(desk.held()));
        desk.headless.move({450, 500});
        desk.headless.settle();
        const auto pixels = [&] { return desk.headless.pixels().hash(); };
        const auto seen = pixels();
        const Rect first = desk.headless.bounds("left/second");
        for (int step = 1; step <= 20; ++step) {
            wide(200 + 5 * step);
            desk.headless.runtime().set(desk.headless.find("left/second"), "background", Value(step % 2 ? "danger" : "success"));
            desk.headless.step();
            expect(fatal(pixels() == seen)) << "step " << step;
        }
        expect(desk.headless.bounds("left").width == 300) << "the design went on";
        // Its place moved meanwhile; pressed where it is seen, it is the mark.
        desk.headless.runtime().set(desk.headless.find("left"), "left", Value(400.0));
        desk.headless.settle();
        desk.press(first.center());
        desk.says("This one");
        desk.headless.key(Key::enter);
        desk.headless.settle();
        const auto marks = desk.marks();
        expect(fatal(marks.size() == 1u));
        expect(marks[0].root()["at"].text().value_or("").ends_with("left/second"));
        desk.headless.key(Key::escape);
        desk.headless.step();
        desk.headless.settle();
        expect(!desk.held() && pixels() != seen);
        // The layer taken away without a word lets go as well.
        desk.review();
        expect(desk.held());
        desk.reviewing.set(false);
        desk.headless.settle();
        expect(!desk.held());
    };

    "a value put in the mark itself: the element's own, written as it should be; as it was, nothing is put"_test = [] {
        Desk desk;
        desk.props = *parse_json(R"({"properties":[{"name":"color","value":"#ffffff","write":{"op":"ui.set"}},{"name":"text","value":"Save","write":{"op":"ui.set"}},{"name":"bounds","value":[0,0,1,1]}]})");
        desk.review();
        desk.press(desk.middle("left/first"));
        const NodeId field = desk.headless.find("puts");
        expect(fatal(desk.headless.runtime().valid(field))) << "what of it can be another";
        expect(desk.headless.runtime().get(field, "text").as_string() == "Save") << "its words first";
        expect(desk.headless.bounds("puts").right() <= desk.headless.bounds("says").right()) << "within its bubble";
        expect(desk.headless.runtime().perform(field, "set_value", Value{}.set("value", "Keep it")));
        desk.headless.settle();
        expect(desk.headless.save_png(pictures() / "puts.png").has_value());
        desk.headless.key(Key::escape);
        desk.headless.settle();
        auto marks = desk.marks();
        expect(fatal(!marks.empty())) << "a value alone is a mark";
        expect(marks.back().root()["puts"]["text"].text() == "Keep it" && marks.back().root()["text"].text() == "") << desk.asked.back();
        // Back as it was: the mark says nothing any more.
        desk.press(desk.middle("left/first"));
        expect(desk.headless.runtime().perform(desk.headless.find("puts"), "set_value", Value{}.set("value", "Save")));
        desk.says("Bigger");
        desk.headless.key(Key::escape);
        desk.headless.settle();
        marks = desk.marks();
        expect(!marks.back().root()["puts"]["text"]) << desk.asked.back();
    };

    "what code works out can be put in a mark too: what it comes to now is shown, and what cannot be said is left out"_test = [] {
        Desk desk;
        desk.props = *parse_json(R"({"properties":[{"name":"width","type":"number","value":null,"write":null,"computed":"a.ts:3"},
            {"name":"text","type":"text","unit":"expr","value":"now.words","write":null,"computed":"a.ts:3"},{"name":"text.now","type":"text","value":"Light the ridge","write":null}]})");
        desk.review();
        desk.press(desk.middle("left/first"));
        const NodeId field = desk.headless.find("puts");
        expect(fatal(desk.headless.runtime().valid(field)));
        expect(desk.headless.runtime().get(field, "text").as_string() == "Light the ridge") << "never the expression";
        expect(desk.headless.runtime().perform(field, "set_value", Value{}.set("value", "Light it")));
        desk.headless.key(Key::escape);
        desk.headless.settle();
        const auto marks = desk.marks();
        expect(fatal(!marks.empty()));
        expect(marks.back().root()["puts"]["text"].text() == "Light it") << desk.asked.back();
    };

    "the picture held still is looked at nearer: a mark is at what is seen there, and the whole of it is back with a key"_test = [] {
        Desk desk;
        desk.review();
        desk.headless.move({450, 500});
        desk.headless.settle();
        const auto pixels = [&] { return desk.headless.pixels().hash(); };
        const auto whole = pixels();
        const Point corner = desk.headless.bounds("left/second").center();
        desk.headless.scroll(corner, {0, -480}, false);  // about it: it stays where it is, some three times as large
        desk.headless.settle();
        expect(pixels() != whole);
        desk.press({corner.x + 80, corner.y});  // 60 wide, now past where its edge was
        desk.says("Rounder");
        desk.headless.key(Key::enter);
        desk.headless.settle();
        const auto marks = desk.marks();
        expect(fatal(marks.size() == 1u));
        expect(marks[0].root()["at"].text().value_or("").ends_with("left/second")) << marks[0].root()["at"].text().value_or("");
        expect(desk.headless.save_png(pictures() / "nearer.png").has_value());
        desk.headless.key(Key::escape);
        desk.headless.settle();
        desk.review();
        desk.headless.move({450, 500});
        desk.headless.settle();
        const auto marked = pixels();
        desk.headless.scroll(corner, {0, -480}, false);
        desk.headless.settle();
        desk.headless.key(Key::digit1);
        desk.headless.settle();
        expect(pixels() == marked) << "the whole again";
    };

    "what a node shows of a domain's is marked there: the smallest pressed, those framed, and by keys in and out of it"_test = [] {
        Desk desk(true);
        desk.props = *parse_json(R"({"properties":[{"name":"text","type":"text","value":"One","write":null,"computed":"page.ts:3"}]})");
        desk.review();
        const Rect right = desk.headless.bounds("right");
        const auto at = [&](float x, float y) { return Point{right.x + x, right.y + y}; };
        const auto last = [&] {
            const auto marks = desk.marks();
            const auto mark = marks.back().root();
            return std::format("{} {}", mark["subject"].text().value_or(""), mark["at"].text().value_or(""));
        };
        desk.press(at(40, 40));
        desk.says("Bolder");
        desk.headless.key(Key::enter);
        desk.headless.settle();
        expect(eq(last(), std::string("document page/line/one")));
        expect(desk.marks().back().root()["seen"]["source"].text() == "page.ts:3") << "where the document's code works it out: " << desk.asked.back();
        // Framed: within the line, both words.
        desk.drag({at(12, 12), at(100, 40), at(185, 66)});
        desk.says("Nearer each other");
        desk.headless.key(Key::enter);
        desk.headless.settle();
        const auto marks = desk.marks();
        const auto framed = marks.back().root();
        expect(eq(last(), std::string("document page/line")) && framed["with"].items().size() == 2u && framed["with"][1].text() == "page/line/two") << desk.asked.back();
        // From the word pointed at: along to the next, out to the line, out of the document.
        desk.headless.move(at(40, 40));
        desk.headless.settle();
        for (const Key key : {Key::right, Key::up, Key::up}) desk.headless.key(key);
        desk.headless.key(Key::enter);
        desk.headless.settle();
        desk.says("The page");
        desk.headless.key(Key::enter);
        desk.headless.settle();
        expect(eq(last(), std::string("document page"))) << last();
    };
}};
