// A drag taken away (cancel: a scroll taking a touch, a person taking over another's gesture) — one rule for every
// component that drags (parts::end_drag): the value is as it was at the press, `change` told of that where the drag
// had told, and nothing is in the history.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mcpplibs.mtest;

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

HeadlessOptions options(Size size = {640, 420}) {
    HeadlessOptions o;
    o.size = size;
    o.fonts = &fonts();
    return o;
}

// A person presses at `from`, drags in steps to `to`, and the gesture is taken away there.
void taken_away(Headless& h, Point from, Point to) {
    auto at = [](PointerKind k, Point p, std::uint32_t held) {
        PointerEvent e;
        e.kind = k;
        e.position = p;
        e.button = k == PointerKind::move ? MouseButton::none : MouseButton::left;
        e.buttons = held;
        return InputEvent{e};
    };
    h.step({at(PointerKind::move, from, 0), at(PointerKind::down, from, 1)});
    for (int i = 1; i <= 8; ++i) h.step({at(PointerKind::move, {from.x + (to.x - from.x) * i / 8, from.y + (to.y - from.y) * i / 8}, 1)});
    h.step({at(PointerKind::cancel, to, 0)});
    h.settle();
}

std::size_t history(Headless& h) { return h.runtime().history(h.runtime().root()).undo.size(); }

Rect box_of(Headless& h, std::string_view path) { return h.runtime().screen_bounds(h.runtime().find(path)); }

Point middle(const spec::Rect& r) { return {static_cast<float>(r.x + r.width / 2), static_cast<float>(r.y + r.height / 2)}; }

}  // namespace

static UTest cases{"ui.base.cancel", [] {
    register_base_components();

    "a slider dragged and taken away: its value as before, change told of it last, nothing in the history"_test = [] {
        Headless h(options());
        auto value = signal(20.0);
        std::vector<double> told;
        h.mount("main", column({.padding = 8}, {slider({.id = "level", .value = value, .on_changed = [&](double v) { told.push_back(v); }, .width = 200})}));
        h.settle();
        const Rect b = box_of(h, "main/level");
        taken_away(h, {b.x + b.width * 0.2f, b.center().y}, {b.x + b.width * 0.9f, b.center().y});
        expect(value.peek() == 20 && history(h) == 0) << value.peek();
        expect(told.size() >= 2 && told.back() == 20 && std::ranges::count(told, 20.0) == 1) << "told once of the old value";
    };

    "a range slider's thumb dragged and taken away: both ends as before"_test = [] {
        Headless h(options());
        auto low = signal(20.0), high = signal(80.0);
        h.mount("main", column({.padding = 8}, {range_slider({.id = "price", .high = high, .low = low, .step = 5.0, .width = 220})}));
        h.settle();
        const Rect b = box_of(h, "main/price");
        const auto first = *h.runtime().virtual_items(h.runtime().find("main/price"))[0].bounds;
        taken_away(h, middle(first), {b.center().x, b.center().y});
        expect(low.peek() == 20 && high.peek() == 80 && history(h) == 0) << std::format("{} – {}", low.peek(), high.peek());
    };

    "a timeline's playhead step dragged and taken away: the step as before"_test = [] {
        Headless h(options());
        auto at = signal(2.0);
        h.mount("main", column({.padding = 20}, {timeline({.id = "course", .steps = 4, .value = at})}));
        h.settle();
        const Rect b = box_of(h, "main/course");
        taken_away(h, {b.x + 4, b.center().y}, {b.right() - 4, b.center().y});
        expect(at.peek() == 2 && history(h) == 0) << at.peek();
    };

    "a split view's handle dragged and taken away: the share as before"_test = [] {
        Headless h(options());
        auto share = signal(0.5);
        h.mount("main", column({.padding = 0}, {split_view({.id = "split", .ratio = share, .width = Dim(600.0f), .height = Dim(300.0f)},
                                                           {box({.id = "list"}), box({.id = "detail"})})}));
        h.settle();
        const auto handle = *h.runtime().virtual_items(h.runtime().find("main/split"))[0].bounds;
        taken_away(h, middle(handle), {middle(handle).x + 120, middle(handle).y});
        expect(share.peek() == 0.5 && history(h) == 0) << share.peek();
    };

    "a colour picked by a drag and taken away: the colour as before"_test = [] {
        Headless h(options({420, 420}));
        auto ink = signal(std::string("#4f46e5"));
        h.mount("main", column({.padding = 8}, {color_picker({.id = "ink", .value = ink})}));
        h.settle();
        Invocation call;
        call.actor = {"agent", "test", {}};
        expect(h.tree().act("main/ink", "expand", call).exit_code() == std::optional<int>(0));
        h.settle();
        const auto field = *h.runtime().virtual_items(h.runtime().find("main/ink"))[0].bounds;
        const std::size_t before = history(h);
        taken_away(h, {static_cast<float>(field.x + 10), static_cast<float>(field.y + 10)}, middle(field));
        expect(ink.peek() == "#4f46e5" && history(h) == before) << ink.peek();
    };

    "a drawer flung toward its edge and taken away: it stays open, back in its place"_test = [] {
        Headless h(options({640, 400}));
        auto open = signal(true);
        h.mount("main", column({.padding = 16}, {drawer({.id = "panel", .modal = false, .open = open, .size = 220.0, .title = "Filters"}, {})}));
        h.settle();
        const Rect sheet = box_of(h, "main/panel");
        const float start = sheet.x + 60;
        taken_away(h, {start, 330}, {start + 200, 330});
        expect(open.peek() && std::abs(box_of(h, "main/panel").x - sheet.x) < 1) << "open and in place";
    };

    "a carousel swiped and taken away: the slide as before, not left half way"_test = [] {
        Headless h(options());
        std::vector<Element> slides;
        for (const auto* name : {"One", "Two"}) slides.push_back(box({.id = name, .height = 160, .label = name}));
        h.mount("main", column({.padding = 12}, {carousel({.id = "slides", .label = "Pictures"}, std::move(slides))}));
        h.settle();
        const Rect frame = h.runtime().drawn_bounds(h.runtime().find("main/slides"));
        const Rect first = h.runtime().drawn_bounds(h.runtime().find("main/slides/One"));
        taken_away(h, {frame.x + frame.width * 0.8f, frame.y + 40}, {frame.x + frame.width * 0.2f, frame.y + 40});
        expect(std::abs(h.runtime().drawn_bounds(h.runtime().find("main/slides/One")).x - first.x) < 1 && history(h) == 0);
    };
}};
