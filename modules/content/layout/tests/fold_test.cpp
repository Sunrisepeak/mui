// A row that folds (openmui V-8): what it has not the room for is left out whole, in the order its items give, and
// the same room always shows the same.
import std;
import mlibs.geom;
import mlibs.layout;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace layout = mlibs::layout;
using layout::pt;

namespace {

layout::Style box(float width, int priority = 0) {
    layout::Style style;
    style.width = pt(width);
    style.height = pt(20);
    style.shrink = 0;
    style.priority = static_cast<std::uint8_t>(priority);
    return style;
}

layout::Style folding(float gap = 0, int priority = 0) {
    layout::Style style;
    style.overflow_x = layout::Overflow::fold;
    style.column_gap = gap;
    style.align_items = layout::Align::center;
    style.priority = static_cast<std::uint8_t>(priority);
    return style;
}

// A bar as a window's: a name, six controls — four with an icon and a word — and the way to those left out.
struct Bar {
    layout::Engine engine;
    layout::NodeId row, name, more;
    struct Item {
        layout::NodeId item, icon, word;
    };
    std::vector<Item> items;

    Bar() {
        row = engine.create(folding(4));
        name = engine.create(box(80));
        engine.append(row, name);
        // The word leaves before any icon; the icons from the right.
        for (int index = 0; index < 4; ++index) {
            layout::Style style = folding(6, 10 + (4 - index));
            style.padding = {0, 7, 0, 7};
            style.shrink = 0;
            const layout::NodeId item = engine.create(style), icon = engine.create(box(16)), word = engine.create(box(30.0f + 3 * index, 1 + index));
            engine.append(item, icon);
            engine.append(item, word);
            engine.append(row, item);
            items.push_back({item, icon, word});
        }
        layout::Style way = box(28);
        way.when_folded = true;
        more = engine.create(way);
        engine.append(row, more);
        engine.append(row, engine.create(box(40)));  // the window's button: it stays
    }

    void at(float width) { engine.compute(row, {width, 40}); }
    // Which are in, as a word a node: the icons and words of the items in the row's order, then the way to the rest.
    [[nodiscard]] std::string shown() const {
        std::string out;
        for (const Item& one : items) out += engine.folded(one.item) ? "- " : engine.folded(one.word) ? "i " : "iw ";
        return out + (engine.folded(more) ? "" : "more");
    }
};

UTest cases{"fold", [] {
    "a row that folds: with the room for all, all are in and the way to the rest is not"_test = [] {
        Bar bar;
        bar.at(600);
        expect(eq(bar.shown(), std::string("iw iw iw iw ")));
        expect(eq(bar.engine.frame(bar.more).width, 0.0f)) << "it has no place";
    };

    "narrower: words leave first, the lowest priority first; then whole items; what always stays stays"_test = [] {
        Bar bar;
        std::vector<std::string> seen;
        for (float width = 600; width >= 100; width -= 1) {
            bar.at(width);
            const std::string shown = bar.shown();
            if (seen.empty() || seen.back() != shown) seen.push_back(shown);
            expect(!bar.engine.folded(bar.name));
        }
        const std::vector<std::string> expected{"iw iw iw iw ",  "i iw iw iw more", "i i iw iw more", "i i i iw more", "i i i i more",
                                                "i i i - more", "i i - - more",    "i - - - more",   "- - - - more"};
        expect(eq(seen.size(), expected.size()));
        for (std::size_t at = 0; at < std::min(seen.size(), expected.size()); ++at) expect(eq(seen[at], expected[at])) << at;
    };

    "nothing is cut: at every width that has the room for what stays, each that is in lies inside the row"_test = [] {
        Bar bar;
        for (float width = 700; width >= 168; width -= 0.5f) {
            bar.at(width);
            float end = 0;
            for (const layout::NodeId child : bar.engine.children(bar.row)) {
                if (bar.engine.folded(child)) continue;
                const auto frame = bar.engine.frame(child);
                expect(frame.x >= end - 1e-3f && frame.right() <= width + 0.02f) << std::format("{} wide: {}..{}", width, frame.x, frame.right());
                end = frame.right();
                // And inside an item, its own.
                for (const layout::NodeId part : bar.engine.children(child))
                    if (!bar.engine.folded(part)) expect(bar.engine.frame(part).right() <= frame.width + 0.02f);
            }
        }
    };

    "the same room shows the same, whatever was before it"_test = [] {
        Bar moving;
        std::mt19937 random(7);
        for (int step = 0; step < 400; ++step) {
            const auto width = static_cast<float>(100 + random() % 520);
            moving.at(width);
            Bar fresh;
            fresh.at(width);
            expect(eq(moving.shown(), fresh.shown())) << width;
            for (std::size_t at = 0; at < fresh.items.size(); ++at)
                expect(moving.engine.frame(moving.items[at].item) == fresh.engine.frame(fresh.items[at].item)) << width;
        }
    };

    "a word that changed, a priority taken away: decided again"_test = [] {
        Bar bar;
        bar.at(300);
        const std::string before = bar.shown();
        expect(bar.engine.folded(bar.items[0].word));
        bar.engine.set_style(bar.items[0].word, box(30, 0));
        bar.at(300);
        expect(!bar.engine.folded(bar.items[0].word)) << "it always stays now";
        bar.engine.set_style(bar.items[0].word, box(30, 1));
        bar.at(300);
        expect(eq(bar.shown(), before));
        bar.engine.set_style(bar.row, box(300));
        bar.at(300);
        expect(!bar.engine.folded(bar.items[0].word) && !bar.engine.folded(bar.items[3].item)) << "a row that does not fold leaves nothing out";
    };

    "measured, it is as wide as with everything in, and at its narrowest with what stays; a measurement leaves no trace"_test = [] {
        Bar bar;
        layout::Engine& engine = bar.engine;
        layout::Style around;
        around.align_items = layout::Align::start;
        const layout::NodeId outer = engine.create(around);
        engine.append(outer, bar.row);
        engine.compute(outer, {1000, 100});
        const float natural = engine.frame(bar.row).width;
        // 80 + 40 fixed, four items of 14 + 16 + 6 + word, five gaps between six.
        expect(eq(natural, 80.0f + 40 + (36 * 4 + 30 + 33 + 36 + 39) + 5 * 4));
        engine.compute(outer, {260, 100});
        expect(eq(engine.frame(bar.row).width, 260.0f)) << "no wider than its room: it folds there";
        const std::string narrow = bar.shown();
        expect(narrow.ends_with("more"));
        engine.compute(outer, {1000, 100});
        expect(eq(engine.frame(bar.row).width, natural));
        expect(eq(bar.shown(), std::string("iw iw iw iw ")));
        engine.compute(outer, {260, 100});
        expect(eq(bar.shown(), narrow));
    };

    "a side that takes its share of a line folds within it: the middle keeps its place and its width"_test = [] {
        layout::Engine engine;
        layout::Style line;
        line.align_items = layout::Align::center;
        const layout::NodeId row = engine.create(line);
        const auto side = [&](int count, layout::Justify justify) {
            layout::Style style = folding(2);
            style.grow = 1;
            style.basis = pt(0);
            style.justify = justify;
            const layout::NodeId at = engine.create(style);
            for (int index = 0; index < count; ++index) engine.append(at, engine.create(box(40, count - index)));
            engine.append(row, at);
            return at;
        };
        const layout::NodeId start = side(2, layout::Justify::start), middle = engine.create(box(320));
        engine.append(row, middle);
        const layout::NodeId end = side(3, layout::Justify::end);
        for (int more = 0; more < 12; ++more) {  // others come: one more at the right each time
            engine.append(end, engine.create(box(40, 1)));
            engine.compute(row, {1000, 40});
            const auto frame = engine.frame(middle);
            expect(eq(frame.width, 320.0f));
            expect(std::abs(frame.x - 340) < 1e-3f) << frame.x;
        }
        expect(eq(engine.frame(start).width, engine.frame(end).width));
        expect(engine.folded(engine.children(end).back()));
    };

    "another width costs its own row again, not what is in the items"_test = [] {
        Bar bar;
        bar.at(600);
        bar.engine.reset_stats();
        for (float width = 599; width > 400; width -= 1) bar.at(width);
        const double each = static_cast<double>(bar.engine.stats().layouts) / 199;
        expect(each < 24) << each << "layouts a width, of" << 16 << "nodes";
    };
}};

}  // namespace
