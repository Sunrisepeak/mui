// What a change costs: a workbench's shape — a split of areas, one a scrolling outline of hundreds of rows, one a
// text that changes — laid out once, then again after the text changes. The second lays out the text and the nodes
// above it, the outline served from its caches; the first lays each node out at most twice on average (the
// completion plan's ML5). And the outline's area size-contained (openmui V-6): its measurement does not visit its
// rows, and a neighbour's text growing measures none of them.
import std;
import mlibs.geom;
import mlibs.layout;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace layout = mlibs::layout;
using layout::pt;

namespace {

// A line of text: as wide as its characters, wrapped to the room it is given.
struct Words {
    float natural = 0;
    int   calls = 0;  // the times it was measured
};
layout::Size measure_words(void* context, layout::NodeId, std::optional<float> width, std::optional<float>, layout::Available available_width,
                           layout::Available) {
    auto& words = *static_cast<Words*>(context);
    ++words.calls;
    const float natural = words.natural;
    float room = natural;
    if (width) room = *width;
    else if (available_width.is_definite()) room = std::min(natural, available_width.value);
    else if (available_width.kind == layout::Available::Kind::min_content) room = std::min(natural, 40.0f);
    const float lines = room > 0 ? std::ceil(natural / std::max(room, 1.0f)) : 1;
    return {std::min(room, natural), 16 * std::max(lines, 1.0f)};
}

struct Tree {
    layout::Engine engine;
    std::deque<Words> words;
    layout::NodeId root = layout::no_node, changing = layout::no_node;

    layout::NodeId node(layout::Style style, std::initializer_list<layout::NodeId> children = {}) {
        const layout::NodeId made = engine.create(std::move(style));
        for (const layout::NodeId child : children) engine.append(made, child);
        return made;
    }
    layout::NodeId text(float natural) {
        words.push_back({natural});
        const layout::NodeId made = engine.create({});
        engine.set_measure(made, measure_words, &words.back());
        return made;
    }
    static layout::Style column(float grow = 0) {
        layout::Style s;
        s.direction = layout::Direction::column;
        s.grow = grow;
        s.min_height = pt(0);
        return s;
    }
    static layout::Style part(bool row, float share) {
        layout::Style s;
        s.direction = layout::Direction::column;
        s.grow = share;
        s.min_width = pt(0), s.min_height = pt(0);
        if (row) s.width = pt(0);
        else s.height = pt(0);
        return s;
    }
    layout::NodeId area(float title, layout::NodeId editor) { return node(column(1), {text(title), node(column(1), {editor})}); }

    // The rows' measure calls so far (the outline's words are the first `rows`).
    int outline_calls(int rows) const {
        int calls = 0;
        for (int index = 0; index < rows; ++index) calls += words[static_cast<std::size_t>(index)].calls;
        return calls;
    }

    explicit Tree(int rows, layout::Contain outline_contain = layout::Contain::none) {
        std::vector<layout::NodeId> lines;
        layout::Style list = column();
        list.row_gap = 2;
        const layout::NodeId listed = node(list);
        for (int index = 0; index < rows; ++index) {
            layout::Style line;
            line.align_items = layout::Align::center;
            layout::Style indent;
            indent.width = pt(static_cast<float>(index % 4) * 14);
            layout::Style button;
            button.padding = {4, 8, 4, 8};
            const layout::NodeId label = text(70 + static_cast<float>(index % 7) * 9);
            engine.append(listed, node(line, {node(indent), node(button, {label})}));
        }
        layout::Style scroll = column(1);
        scroll.overflow_y = layout::Overflow::scroll;
        scroll.overflow_x = layout::Overflow::clip;
        scroll.padding = {6, 6, 6, 6};
        scroll.contain = outline_contain;
        const layout::NodeId outline = area(50, node(scroll, {listed}));
        changing = text(120);
        const layout::NodeId designer = area(90, node(column(), {changing}));
        layout::Style split_column = column(1);
        split_column.min_width = pt(0);
        split_column.row_gap = 1;
        const layout::NodeId left = node(split_column, {node(part(false, 1), {outline}), node(part(false, 1), {designer})});
        layout::Style split_row;
        split_row.grow = 1;
        split_row.min_width = pt(0), split_row.min_height = pt(0);
        split_row.column_gap = 1;
        const layout::NodeId whole = node(split_row, {node(part(true, 1), {left}), node(part(true, 3), {area(60, node(column(1)))})});
        root = node(column(1), {whole});
    }
};

}  // namespace

UTest cases{"layout.spread", [] {
    "a text changed beside an outline of 400 rows: the outline is served from its caches, each node laid out a bounded number of times"_test = [] {
        Tree tree(400);
        tree.engine.compute(tree.root, {1280, 800});
        const std::size_t nodes = 400 * 4 + 25, first = tree.engine.stats().layouts;
        tree.engine.reset_stats();
        tree.words.back().natural = 180;  // the text is longer now
        tree.engine.mark_dirty(tree.changing);
        tree.engine.compute(tree.root, {1280, 800});
        const std::size_t again = tree.engine.stats().layouts;
        std::println("about {} nodes: the first layout laid out {}, the change {} ({} served from caches)", nodes, first, again, tree.engine.stats().cache_hits);
        // A change costs the path above it: under a tenth of the tree (it laid out the whole tree again, 16 thousand,
        // while a container asked more ways than its cache held missed every time).
        expect(again < nodes / 10) << std::format("a change laid out {} nodes of about {}", again, nodes);
        // The first layout: each node laid out at most twice on average (a measurement and its placement; the rows'
        // buttons, auto-width boxes, also their intrinsic width). It was 16,725 (10.3 a node) before the cache served a
        // measurement made with more room than its content took, a stretched item was no longer measured across, and a
        // leaf was placed at the size it measured to without measuring it again.
        expect(first <= 2 * nodes) << std::format("the first layout laid out {} for about {} nodes", first, nodes);
    };

    "the outline's area size-contained: measured without its rows; the text beside it growing measures none of them"_test = [] {
        Tree tree(400, layout::Contain::size);
        Tree open(400);
        tree.engine.compute(tree.root, {1280, 800});
        open.engine.compute(open.root, {1280, 800});
        const std::size_t nodes = 400 * 4 + 25, first = tree.engine.stats().layouts, first_open = open.engine.stats().layouts;
        // Each row measured once, when it is placed: its text a call each.
        expect(eq(tree.outline_calls(400), 400)) << "the outline's words measured";
        std::println("the first layout: {} with the outline contained, {} without (about {} nodes); its words measured {} and {} times",
                     first, first_open, nodes, tree.outline_calls(400), open.outline_calls(400));
        expect(first <= first_open && first <= 2 * nodes);
        // The frames are the same: its size was its area's either way.
        int differ = 0;
        for (layout::NodeId id = 0; id < nodes; ++id) differ += tree.engine.frame(id) == open.engine.frame(id) ? 0 : 1;
        expect(eq(differ, 0)) << "frames that differ";
        // The text beside it grows: not one of the outline's words is measured, not one of its nodes laid out.
        for (auto* changed : {&tree, &open}) {
            changed->engine.reset_stats();
            const int before = changed->outline_calls(400);
            changed->words.back().natural = 400;
            changed->engine.mark_dirty(changed->changing);
            changed->engine.compute(changed->root, {1280, 800});
            expect(eq(changed->outline_calls(400) - before, 0)) << (changed == &tree ? "contained" : "open");
            expect(changed->engine.stats().layouts < 40) << changed->engine.stats().layouts << " laid out";
        }
    };
}};
