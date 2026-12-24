// What a change beside a long outline costs (mlibs.layout's cache, engine.cppm): a workbench's shape — a split of
// areas, one an outline of hundreds of rows in a scroll, one a text that changes — relaid after the text changes
// lays out the outline once at most, not once for each of the ways its list is measured.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {

mlibs::text::FontCollection fonts_with_defaults() {
    mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
    expect(fonts.add_defaults().has_value());
    return fonts;
}

// An area as the workbench lays one out: its title above, its editor growing below it.
Element area(std::string id, Element editor) {
    return column({.id = id, .min_height = 0, .grow = 1},
                  {text({.id = id + ".title", .text = id}), column({.min_height = 0, .grow = 1}, {std::move(editor)})});
}

// One part of a split: its share of the length, whatever it holds.
Element part(bool row, float share, Element inside) {
    BoxOptions options{.min_width = 0, .min_height = 0, .align = "stretch", .grow = share, .shrink = 1};
    if (row) options.width = 0;
    else options.height = 0;
    return box(std::move(options), {std::move(inside)});
}

}  // namespace

static UTest cases{"omui.layout.spread", [] {
    "a text that changes beside an outline of 400 rows lays the outline out once at most, not once a way it is measured"_test = [] {
        auto fonts = fonts_with_defaults();
        RuntimeOptions options;
        options.fonts = &fonts;
        options.theme = Theme::light();
        options.size = {1280, 800};
        Runtime runtime(options);
        auto said = signal(std::string("clip 1 at 2.0 s"));
        std::vector<Element> rows;
        for (int index = 0; index < 400; ++index)
            rows.push_back(row({.align = "center"}, {box({.width = static_cast<float>(index % 4) * 14.0f}),
                                                     button({.id = std::format("node{}", index), .text = std::format("node {} (rect)", index), .variant = ButtonVariant::ghost})}));
        Element outline = scroll({.id = "outline.rows", .grow = 1, .padding = Edges(6), .label = "the outline"}, {column({.gap = 2}, std::move(rows))});
        Element designer = column({.gap = 4}, {text({.id = "said", .text = said})});
        Element left = column({.min_width = 0, .min_height = 0, .gap = 1, .align = "stretch", .grow = 1},
                              {part(false, 1, area("outline", std::move(outline))), part(false, 1, area("designer", std::move(designer)))});
        Element whole = row({.min_width = 0, .min_height = 0, .gap = 1, .align = "stretch", .grow = 1},
                            {part(true, 1, std::move(left)), part(true, 3, area("preview", box({.grow = 1})))});
        runtime.mount("main", column({.grow = 1}, {std::move(whole)}));
        const auto first = runtime.frame({seconds(0), {}});
        expect(fatal(first.failure.empty()));
        const std::size_t all = first.stats.laid_out;
        said.set("clip 1 at 2.5 s, longer than it was");
        const auto next = runtime.frame({seconds(1.0 / 60), {}});
        expect(fatal(next.failure.empty()));
        std::println("nodes {}: the first layout laid out {}, the change {}", next.stats.nodes, all, next.stats.laid_out);
        // The outline once at most: its list was asked more ways than its cache kept and laid out the whole outline
        // again for each (19798 of 1222). A longer label widens what the split's column measures, so the outline is
        // asked at that width once; a part measured as if empty (size containment) would spare it (design §24.7).
        expect(next.stats.laid_out < 2 * next.stats.nodes) << std::format("a change laid out {} nodes of {} (the first layout: {})", next.stats.laid_out, next.stats.nodes, all);
        expect(all < 12 * next.stats.nodes) << std::format("the first layout laid out {} for {} nodes", all, next.stats.nodes);
    };
}};
