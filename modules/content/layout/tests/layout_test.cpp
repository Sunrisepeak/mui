// Layout against what CSS (border-box) computes for the same boxes, plus
// incrementality and a pinned determinism hash.
import std;
import mlibs.geom;
import mlibs.layout;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace layout = mlibs::layout;
using layout::pt;
using layout::pct;
using mlibs::geom::Rect;

namespace {

void check_frame(const layout::Engine& e, layout::NodeId n, Rect expected,
                 std::source_location where = std::source_location::current()) {
    Rect f = e.frame(n);
    bool ok = std::abs(f.x - expected.x) < 1e-3 && std::abs(f.y - expected.y) < 1e-3 &&
              std::abs(f.width - expected.width) < 1e-3 && std::abs(f.height - expected.height) < 1e-3;
    expect(ok, where) << std::format("frame {{{}, {}, {}, {}}}, expected {{{}, {}, {}, {}}}", f.x, f.y, f.width, f.height, expected.x,
                          expected.y, expected.width, expected.height);
}

layout::Style box(float w, float h) {
    layout::Style s;
    s.width = pt(w);
    s.height = pt(h);
    return s;
}

// A paragraph: words of 10 points each, 10 points apart, lines 20 points high.
struct Words {
    int count;
};

mlibs::geom::Size measure_words(void* ctx, layout::NodeId, std::optional<float> width, std::optional<float>,
                               layout::Available aw, layout::Available) {
    int n = static_cast<Words*>(ctx)->count;
    float max_w = 0;
    if (width) max_w = *width;
    else if (aw.kind == layout::Available::Kind::min_content) max_w = 0;
    else if (aw.kind == layout::Available::Kind::definite) max_w = aw.value;
    else max_w = std::numeric_limits<float>::infinity();
    int per_line = max_w == std::numeric_limits<float>::infinity() ? n : std::max(1, static_cast<int>((max_w + 10) / 20));
    per_line = std::min(per_line, n);
    int lines = (n + per_line - 1) / per_line;
    return {static_cast<float>(per_line * 20 - 10), static_cast<float>(lines * 20)};
}

}  // namespace

UTest cases{"layout", [] {

    "row: padding, border, gap, fixed children"_test = [] {
        layout::Engine e;
        layout::Style rs;
        rs.padding = mlibs::geom::Insets::all(10);
        rs.border = mlibs::geom::Insets::all(1);
        rs.column_gap = 5;
        auto root = e.create(rs);
        auto a = e.create(box(50, 20));
        auto b = e.create(box(30, 40));
        e.append(root, a);
        e.append(root, b);
        e.compute(root, {400, 300});
        check_frame(e, root, {0, 0, 400, 300});
        check_frame(e, a, {11, 11, 50, 20});
        check_frame(e, b, {66, 11, 30, 40});
    };

    "a subtree hidden and shown again is laid out again"_test = [] {
        // display: none zeroes the frames below it; showing it must not reuse
        // the cached sizes that skip positioning its grandchildren.
        layout::Engine e;
        auto root = e.create();
        layout::Style ps;
        ps.direction = layout::Direction::column;
        ps.padding = mlibs::geom::Insets::all(4);
        auto panel = e.create(ps);
        auto row = e.create();
        auto leaf = e.create(box(30, 10));
        e.append(root, panel);
        e.append(panel, row);
        e.append(row, leaf);
        e.compute(root, {200, 100});
        check_frame(e, leaf, {0, 0, 30, 10});
        ps.display = layout::Display::none;
        e.set_style(panel, ps);
        e.compute(root, {200, 100});
        check_frame(e, leaf, {0, 0, 0, 0});
        ps.display = layout::Display::flex;
        e.set_style(panel, ps);
        e.compute(root, {200, 100});
        check_frame(e, leaf, {0, 0, 30, 10});
        check_frame(e, row, {4, 4, 30, 10});
    };

    "an auto-sized column stretches its items to its min width (§9.4)"_test = [] {
        layout::Engine e;
        auto root = e.create();
        layout::Style ps;
        ps.direction = layout::Direction::column;
        ps.position = layout::Position::absolute;
        ps.min_width = layout::pt(160);
        ps.padding = mlibs::geom::Insets::all(4);
        auto pop = e.create(ps);
        auto a = e.create(box(60, 10));
        layout::Style bs;
        bs.height = layout::pt(10);
        auto b = e.create(bs);
        e.append(root, pop);
        e.append(pop, a);
        e.append(pop, b);
        e.compute(root, {400, 300});
        check_frame(e, pop, {0, 0, 160, 28});
        check_frame(e, a, {4, 4, 60, 10});      // a definite width stays
        check_frame(e, b, {4, 14, 152, 10});    // an auto one stretches to the clamped line
    };

    "grow shares free space by factor, within max"_test = [] {
        layout::Engine e;
        auto root = e.create();
        layout::Style g1 = box(0, 10), g2 = box(0, 10), g3 = box(0, 10);
        g1.width = layout::Length::automatic();
        g2.width = layout::Length::automatic();
        g3.width = layout::Length::automatic();
        g1.grow = 1;
        g2.grow = 2;
        g3.grow = 1;
        g3.max_width = pt(50);
        auto a = e.create(g1), b = e.create(g2), c = e.create(g3);
        for (auto n : {a, b, c}) e.append(root, n);
        e.compute(root, {400, 100});
        // c is frozen at its max of 50; a and b share 350 as 1:2.
        check_frame(e, c, {350, 0, 50, 10});
        check_frame(e, a, {0, 0, 350.0f / 3, 10});
        check_frame(e, b, {350.0f / 3, 0, 700.0f / 3, 10});
    };

    "shrink by base size, stopping at the automatic minimum"_test = [] {
        layout::Engine e;
        layout::Style rs;
        rs.align_items = layout::Align::start;
        auto root = e.create(rs);
        Words five{5}, two{2};
        auto a = e.create(), b = e.create();
        e.set_measure(a, measure_words, &five);
        e.set_measure(b, measure_words, &two);
        e.append(root, a);
        e.append(root, b);
        // max-content: a 90, b 30 = 120 in 60: shrink by 60 in proportion 90:30.
        e.compute(root, {60, 100});
        // a would become 45 but its min-content (one word, 10) is lower; b becomes 15.
        check_frame(e, a, {0, 0, 45, 60});   // 45 wide: 2 words per line, 3 lines
        check_frame(e, b, {45, 0, 15, 40});  // 15 wide: 1 word per line, 2 lines
    };

    "a row of grown items with basis 0 is as wide as their content, not 0 (§9.9.1, as browsers size it)"_test = [] {
        // The row is not stretched, so its width is its own: before, the items' bases (0) summed to it, and their
        // words, one a line at width 0, set its height (five lines where two do).
        layout::Engine e;
        layout::Style cs;
        cs.direction = layout::Direction::column;
        cs.align_items = layout::Align::start;
        auto root = e.create(cs);
        auto row = e.create();
        Words five{5}, two{2};
        layout::Style grown;
        grown.grow = 1;
        grown.basis = pt(0);
        auto a = e.create(grown), b = e.create(grown);
        e.set_measure(a, measure_words, &five);
        e.set_measure(b, measure_words, &two);
        e.append(root, row);
        e.append(row, a);
        e.append(row, b);
        e.compute(root, {400, 400});
        check_frame(e, row, {0, 0, 120, 40});  // 90 + 30 wide; the shares 60 and 60 from basis 0
        check_frame(e, a, {0, 0, 60, 40});     // 60 wide: 3 words a line, 2 lines
        check_frame(e, b, {60, 0, 60, 40});    // one line, stretched to the row's
    };

    "a max-width bounds what content measures: a long paragraph wraps within it (CSS)"_test = [] {
        layout::Engine e;
        layout::Style cs;
        cs.direction = layout::Direction::column;
        cs.align_items = layout::Align::start;  // not stretched: its own width
        auto root = e.create(cs);
        Words nine{9};
        layout::Style ps;
        ps.max_width = pt(50);
        auto p = e.create(ps);
        e.set_measure(p, measure_words, &nine);
        e.append(root, p);
        e.compute(root, {400, 400});
        check_frame(e, p, {0, 0, 50, 60});  // 50 wide: 3 words a line, 3 lines — not one line of 170 cut to 50
    };

    "a measured node with children still places them: a paragraph's links over its words, set after it was measured"_test = [] {
        // In a column that stretches it, in one that does not, in a row, and at a width of its own.
        for (int shape = 0; shape < 4; ++shape) {
            layout::Engine e;
            layout::Style cs;
            cs.direction = shape == 2 ? layout::Direction::row : layout::Direction::column;
            if (shape == 1) cs.align_items = layout::Align::start;
            auto root = e.create(cs);
            Words nine{9};
            layout::Style ps;
            if (shape == 3) ps.width = pt(120);
            auto p = e.create(ps);
            e.set_measure(p, measure_words, &nine);
            layout::Style ls;
            ls.position = layout::Position::absolute;
            ls.left = pt(0), ls.top = pt(0), ls.width = pt(0), ls.height = pt(0);
            auto link = e.create(ls);
            e.append(root, p);
            e.append(p, link);
            e.compute(root, {400, 400});
            // Measured, then the link's box set from where its words fell, and laid out again at the same size.
            ls.left = pt(20), ls.top = pt(0), ls.width = pt(30), ls.height = pt(20);
            e.set_style(link, ls);
            e.compute(root, {400, 400});
            const auto frame = e.frame(link);
            expect(frame.x == 20 && frame.width == 30 && frame.height == 20) << "shape " << shape << ": " << frame.x << " " << frame.width << "x" << frame.height;
        }
    };

    "column: stretch, center, end, space-between"_test = [] {
        layout::Engine e;
        layout::Style cs;
        cs.direction = layout::Direction::column;
        cs.justify = layout::Justify::space_between;
        auto root = e.create(cs);
        layout::Style a = box(0, 20);
        a.width = layout::Length::automatic();
        layout::Style b = box(40, 20);
        b.align_self = layout::Align::center;
        layout::Style c = box(40, 20);
        c.align_self = layout::Align::end;
        auto na = e.create(a), nb = e.create(b), nc = e.create(c);
        for (auto n : {na, nb, nc}) e.append(root, n);
        e.compute(root, {200, 100});
        check_frame(e, na, {0, 0, 200, 20});
        check_frame(e, nb, {80, 40, 40, 20});
        check_frame(e, nc, {160, 80, 40, 20});
    };

    "justify: around and evenly"_test = [] {
        for (auto [j, first] : {std::pair{layout::Justify::space_around, 25.0f}, std::pair{layout::Justify::space_evenly, 100.0f / 3}}) {
            layout::Engine e;
            layout::Style rs;
            rs.justify = j;
            rs.align_items = layout::Align::start;
            auto root = e.create(rs);
            auto a = e.create(box(50, 10)), b = e.create(box(50, 10));
            e.append(root, a);
            e.append(root, b);
            e.compute(root, {200, 50});
            expect(near(e.frame(a).x, first, 1e-3));
        }
    };

    "wrap into lines; wrap-reverse"_test = [] {
        layout::Engine e;
        layout::Style rs;
        rs.wrap = layout::Wrap::wrap;
        rs.align_items = layout::Align::start;
        rs.row_gap = 4;
        rs.column_gap = 4;
        auto root = e.create(rs);
        std::vector<layout::NodeId> kids;
        for (int i = 0; i < 5; ++i) {
            kids.push_back(e.create(box(40, 10 + static_cast<float>(i))));
            e.append(root, kids.back());
        }
        e.compute(root, {130, 200});
        // 3 per line (40+4+40+4+40 = 128 ≤ 130).
        check_frame(e, kids[2], {88, 0, 40, 12});
        check_frame(e, kids[3], {0, 16, 40, 13});
        layout::Style rev = rs;
        rev.wrap = layout::Wrap::wrap_reverse;
        rev.height = pt(100);
        e.set_style(root, rev);
        e.compute(root, {130, 200});
        expect(near(e.frame(kids[0]).y, 100 - 12, 1e-3));
    };

    "percentages, min/max, aspect ratio"_test = [] {
        layout::Engine e;
        layout::Style rs;
        rs.padding = mlibs::geom::Insets::all(10);
        rs.align_items = layout::Align::start;
        auto root = e.create(rs);
        layout::Style a;
        a.width = pct(50);
        a.aspect_ratio = 2;
        layout::Style b;
        b.width = pct(80);
        b.max_width = pt(100);
        b.height = pt(10);
        auto na = e.create(a), nb = e.create(b);
        e.append(root, na);
        e.append(root, nb);
        e.compute(root, {220, 200});
        check_frame(e, na, {10, 10, 100, 50});
        check_frame(e, nb, {110, 10, 100, 10});
    };

    "absolute positioning in the padding box"_test = [] {
        layout::Engine e;
        layout::Style rs;
        rs.padding = mlibs::geom::Insets::all(10);
        rs.border = mlibs::geom::Insets::all(2);
        auto root = e.create(rs);
        layout::Style a = box(30, 30);
        a.position = layout::Position::absolute;
        a.right = pt(5);
        a.bottom = pt(5);
        layout::Style b;
        b.position = layout::Position::absolute;
        b.left = pt(0);
        b.right = pt(0);
        b.top = pt(0);
        b.height = pt(4);
        auto na = e.create(a), nb = e.create(b);
        e.append(root, na);
        e.append(root, nb);
        e.compute(root, {200, 100});
        check_frame(e, na, {200 - 2 - 5 - 30, 100 - 2 - 5 - 30, 30, 30});
        check_frame(e, nb, {2, 2, 196, 4});
    };

    "grid: fixed, fr, auto, spans, auto-placement"_test = [] {
        layout::Engine e;
        layout::Style gs;
        gs.display = layout::Display::grid;
        gs.columns = {layout::Track::points(100), layout::Track::fr(1), layout::Track::fr(2)};
        gs.column_gap = 10;
        gs.row_gap = 5;
        gs.auto_rows = layout::Track::points(30);
        auto root = e.create(gs);
        std::vector<layout::NodeId> cells;
        for (int i = 0; i < 4; ++i) {
            layout::Style c;
            if (i == 1) c.column_start = layout::GridLine::spanning(2);
            cells.push_back(e.create(c));
            e.append(root, cells.back());
        }
        e.compute(root, {400, 300});
        // fr: (400 − 100 − 20) / 3 = 93.33 per fr.
        float fr = 280.0f / 3;
        check_frame(e, cells[0], {0, 0, 100, 30});
        check_frame(e, cells[1], {110, 0, fr + 10 + 2 * fr, 30});
        check_frame(e, cells[2], {0, 35, 100, 30});
        check_frame(e, cells[3], {110, 35, fr, 30});
    };

    "grid: explicit and negative lines; auto tracks fit content"_test = [] {
        layout::Engine e;
        layout::Style gs;
        gs.display = layout::Display::grid;
        gs.columns = {layout::Track::automatic(), layout::Track::points(50)};
        gs.rows = {layout::Track::automatic()};
        gs.justify = layout::Justify::start;
        gs.width = pt(200);
        auto root = e.create(gs);
        layout::Style last;
        last.column_start = layout::GridLine::at(-1);
        last.width = pt(20);
        last.height = pt(20);
        layout::Style first = box(70, 15);
        auto a = e.create(last), b = e.create(first);
        e.append(root, a);
        e.append(root, b);
        e.compute(root, {400, 300});
        // b auto-places in column 1 (the first free cell); the auto column
        // takes 70 and stretches over the free space: 200 − 50 = 150.
        check_frame(e, b, {0, 0, 70, 15});
        expect(near(e.frame(a).x, 150, 1e-3));
    };

    "stack overlays its children"_test = [] {
        layout::Engine e;
        layout::Style ss;
        ss.display = layout::Display::stack;
        ss.align_items = layout::Align::center;
        auto root = e.create(ss);
        auto big = e.create(box(100, 60)), small = e.create(box(20, 10));
        e.append(root, big);
        e.append(root, small);
        layout::Style wrap;
        wrap.align_items = layout::Align::start;
        auto outer = e.create(wrap);
        e.append(outer, root);
        e.compute(outer, {500, 500});
        check_frame(e, root, {0, 0, 100, 60});
        check_frame(e, small, {40, 25, 20, 10});
    };

    "scroll containers keep their content's size"_test = [] {
        layout::Engine e;
        layout::Style ss;
        ss.direction = layout::Direction::column;
        ss.overflow_y = layout::Overflow::scroll;
        ss.height = pt(100);
        auto root = e.create(ss);
        for (int i = 0; i < 10; ++i) e.append(root, e.create(box(50, 30)));
        e.compute(root, {200, 500});
        expect(near(e.content_size(root).height, 300, 1e-3));
        check_frame(e, e.children(root)[9], {0, 270, 50, 30});
    };

    "a container scrolling sideways: a stretched line wider than it keeps its width, and scrolls"_test = [] {
        layout::Engine e;
        layout::Style ss;
        ss.direction = layout::Direction::column;
        ss.overflow_x = layout::Overflow::scroll;
        ss.width = pt(100);
        auto root = e.create(ss);
        auto line = e.create(layout::Style{});  // stretched (align-items' default)
        e.set_measure(line, [](void*, layout::NodeId, std::optional<float>, std::optional<float>, layout::Available, layout::Available) {
            return mlibs::geom::Size{300, 20};  // a line of code, kept whole
        }, nullptr);
        auto narrow = e.create(layout::Style{});
        e.set_measure(narrow, [](void*, layout::NodeId, std::optional<float>, std::optional<float>, layout::Available, layout::Available) {
            return mlibs::geom::Size{40, 20};
        }, nullptr);
        e.append(root, line);
        e.append(root, narrow);
        e.compute(root, {500, 500});
        check_frame(e, line, {0, 0, 300, 20});
        check_frame(e, narrow, {0, 20, 100, 20});  // stretched to the view, as without scrolling
        expect(near(e.content_size(root).width, 300, 1e-3));
    };

    "size containment (openmui V-6): sized as if empty, the inside laid out within; inline_size along the row only"_test = [] {
        // A column of 400 × 300 holding, from the top, a contained box (padding 5) around a 200 × 100 box.
        layout::Engine e;
        layout::Style column = box(400, 300);
        column.direction = layout::Direction::column;
        column.align_items = layout::Align::start;
        const auto root = e.create(column);
        layout::Style contained;
        contained.contain = layout::Contain::size;
        contained.padding = mlibs::geom::Insets::all(5);
        const auto outer = e.create(contained);
        const auto inner = e.create(box(200, 100));
        e.append(root, outer);
        e.append(outer, inner);
        e.compute(root, {400, 300});
        check_frame(e, outer, {0, 0, 10, 10});     // its padding alone
        check_frame(e, inner, {5, 5, 200, 100});   // laid out within, overflowing
        // Its own sizes and its parent's stretch decide it, never its inside.
        contained.width = pt(120), contained.height = pt(50);
        e.set_style(outer, contained);
        e.compute(root, {400, 300});
        check_frame(e, outer, {0, 0, 120, 50});
        check_frame(e, inner, {5, 5, 200, 100});
        column.align_items = layout::Align::stretch;
        e.set_style(root, column);
        contained.width = layout::Length::automatic(), contained.height = layout::Length::automatic();
        contained.grow = 1;
        e.set_style(outer, contained);
        e.compute(root, {400, 300});
        check_frame(e, outer, {0, 0, 400, 300});
        check_frame(e, inner, {5, 5, 200, 100});

        // inline_size: a row's auto width counts it as empty; its height is its text's at the width it ends with.
        layout::Engine f;
        layout::Style stack;
        stack.display = layout::Display::stack;
        stack.align_items = layout::Align::start;
        const auto place = f.create(stack);
        const auto row = f.create({});
        layout::Style text_box;
        text_box.contain = layout::Contain::inline_size;
        text_box.grow = 1;
        Words ten{10};
        const auto text = f.create(text_box);
        f.set_measure(text, measure_words, &ten);
        f.append(place, row);
        f.append(row, text);
        f.append(row, f.create(box(100, 30)));
        f.compute(place, {600, 400});
        check_frame(f, row, {0, 0, 100, 200});   // the text counted as nothing wide: the row is the box's wide,
        check_frame(f, text, {0, 0, 0, 200});    // and as tall as the text at no width: a word a line, ten lines
        text_box.contain = layout::Contain::none;
        f.set_style(text, text_box);
        f.compute(place, {600, 400});
        check_frame(f, row, {0, 0, 290, 30});    // uncontained: its words on one line, 190 wide
        check_frame(f, text, {0, 0, 190, 30});

        // A measurement of a contained box does not visit its inside. A panel of fifty lines of text that grows to
        // fill a row of 600 beside a box of 100: contained, its lines are measured only when it is placed, at its
        // width (and once more each for their least height, as the column shrinks them); uncontained, also when the
        // row measures the panel for its flex base size and its height (its content's width, then at its share).
        // The frames are the same: the panel's share was the row's either way.
        const auto measured = [&](layout::Contain contain) {
            layout::Engine g;
            const auto row_node = g.create({});
            layout::Style panel;
            panel.contain = contain;
            panel.grow = 1;
            panel.direction = layout::Direction::column;
            const auto panel_node = g.create(panel);
            g.append(row_node, panel_node);
            g.append(row_node, g.create(box(100, 30)));
            std::deque<Words> lines;
            std::vector<layout::NodeId> texts;
            for (int index = 0; index < 50; ++index) {
                lines.push_back({3 + index % 5});
                texts.push_back(g.create({}));
                g.set_measure(texts.back(), measure_words, &lines.back());
                g.append(panel_node, texts.back());
            }
            g.compute(row_node, {600, 400});
            check_frame(g, panel_node, {0, 0, 500, 400});
            std::vector<Rect> frames;
            for (const auto text_node : texts) frames.push_back(g.frame(text_node));
            return std::pair{g.stats().measures, frames};
        };
        const auto [sealed_measures, sealed_frames] = measured(layout::Contain::size);
        const auto [open_measures, open_frames] = measured(layout::Contain::none);
        std::println("    a panel of fifty lines filling a row: its text measured {} times contained, {} not", sealed_measures, open_measures);
        expect(sealed_measures < open_measures && sealed_frames == open_frames) << sealed_measures << " against " << open_measures;
    };

    "relayout is incremental"_test = [] {
        layout::Engine e;
        layout::Style cs;
        cs.direction = layout::Direction::column;
        auto root = e.create(cs);
        std::vector<Words> words(200, Words{12});
        std::vector<layout::NodeId> paras;
        for (auto& w : words) {
            paras.push_back(e.create());
            e.set_measure(paras.back(), measure_words, &w);
            e.append(root, paras.back());
        }
        e.compute(root, {300, 1000});
        e.reset_stats();
        e.compute(root, {300, 1000});
        expect(eq(e.stats().layouts, std::size_t{0}), std::source_location::current());
        words[100].count = 30;
        e.mark_dirty(paras[100]);
        e.reset_stats();
        e.compute(root, {300, 1000});
        // The changed paragraph (measured and laid out under its few distinct
        // constraints) and the root; the other 199 paragraphs come from cache.
        expect(e.stats().layouts <= 6) << std::format("{} nodes laid out after one change", e.stats().layouts);
        expect(e.stats().measures <= 4) << std::format("{} measures after one change", e.stats().measures);
        expect(near(e.frame(paras[100]).height, 40, 1e-3));
        expect(near(e.frame(paras[101]).y, e.frame(paras[100]).y + 40, 1e-3));
    };

    "display none takes no room"_test = [] {
        layout::Engine e;
        auto root = e.create();
        layout::Style hidden = box(50, 50);
        hidden.display = layout::Display::none;
        auto a = e.create(hidden), b = e.create(box(10, 10));
        e.append(root, a);
        e.append(root, b);
        e.compute(root, {100, 100});
        check_frame(e, b, {0, 0, 10, 10});
        expect(e.frame(a).empty());
    };

    "pinned frames of a large tree"_test = [] {
        layout::Engine e;
        std::uint64_t seed = 42;
        auto next = [&] {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            return static_cast<float>((seed >> 33) % 1000) / 10.0f;
        };
        layout::Style rs;
        rs.wrap = layout::Wrap::wrap;
        rs.column_gap = 3.5f;
        rs.row_gap = 2.25f;
        rs.padding = mlibs::geom::Insets::all(7.3f);
        auto root = e.create(rs);
        std::vector<layout::NodeId> all{root};
        for (int i = 0; i < 300; ++i) {
            layout::Style c;
            c.width = pt(next());
            c.height = pt(next());
            c.grow = next() / 50;
            c.shrink = next() / 50;
            c.margin = mlibs::geom::Insets::all(next() / 30);
            if (i % 7 == 0) {
                c.direction = layout::Direction::column;
                c.width = layout::Length::automatic();
                c.basis = pct(next() / 4);
            }
            auto n = e.create(c);
            e.append(all[static_cast<std::size_t>(i % 11 == 0 ? 0 : (i / 3))], n);
            all.push_back(n);
        }
        e.compute(root, {1280.5f, 720.25f});
        Hash h;
        for (auto n : all) {
            auto f = e.frame(n);
            h.f32(f.x);
            h.f32(f.y);
            h.f32(f.width);
            h.f32(f.height);
        }
        std::println("    layout frames {}", h.hex());
        expect(eq(h.hex(), std::string("6030294bb8dd27d9")));
    };
}};
