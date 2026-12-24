// OM8: size containment in a view (openmui V-6, 0.5.4; mlibs.layout's `Contain`): a node with `contain: size` is sized
// as if it had no children — its own size, or what its parent's layout gives it — and its children are laid out within
// that; `inline_size` holds along the row axis only, its height its content's at the width it ends with. The words are
// a closed set the documents' checks know.
import std;
import omui.view;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {

RuntimeOptions options(Size size) {
    RuntimeOptions out;
    out.size = size;
    return out;
}

// A panel holding a 200 × 80 box, its containment as given ("" none), in a row that does not stretch it.
Element panel(std::string_view contain, std::optional<float> width = std::nullopt) {
    Element made = column({.id = "panel", .width = width ? Dim(*width) : Dim{}, .background = "#ddd6fe"}, {box({.id = "inside", .width = 200, .height = 80})});
    if (!contain.empty()) made.prop("contain", Source(Value(std::string(contain))));
    return made;
}

Rect laid(Element element) {
    Runtime rt(options({600, 400}));
    rt.mount("main", row({.align = "start"}, {std::move(element)}));
    (void)rt.frame({seconds(0), {}});
    return rt.drawn_bounds(rt.find("main/panel"));
}

}  // namespace

static UTest cases{"omui.view.contain", [] {
    "contain size: sized as if it had no children; inline_size: its width its own, its height its content's"_test = [] {
        const Rect free = laid(panel(""));
        expect(eq(free.width, 200.0f) && eq(free.height, 80.0f)) << free.width << "×" << free.height << ": without containment, its content's size";
        const Rect contained = laid(panel("size"));
        expect(eq(contained.width, 0.0f) && eq(contained.height, 0.0f)) << contained.width << "×" << contained.height << ": as if it had no children";
        const Rect inline_contained = laid(panel("inline_size", 120.0f));
        expect(eq(inline_contained.width, 120.0f) && eq(inline_contained.height, 80.0f)) << inline_contained.width << "×" << inline_contained.height;
    };

    "a contained panel's children are laid out within the size it ends with"_test = [] {
        Runtime rt(options({600, 400}));
        Element made = column({.id = "panel", .width = 150, .height = 50}, {box({.id = "inside", .width = 200, .height = 80})});
        made.prop("contain", Source(Value(std::string("size"))));
        rt.mount("main", row({.align = "start"}, {std::move(made)}));
        (void)rt.frame({seconds(0), {}});
        const Rect outer = rt.drawn_bounds(rt.find("main/panel")), inner = rt.drawn_bounds(rt.find("main/panel/inside"));
        expect(eq(outer.width, 150.0f) && eq(outer.height, 50.0f));
        expect(eq(inner.x, outer.x) && eq(inner.y, outer.y) && eq(inner.width, 200.0f)) << "its child where its layout puts it, overflowing";
    };

    "the words of `contain` are a closed set the documents' checks know"_test = [] {
        const auto sets = runtime_closed_sets();
        const auto found = std::ranges::find(sets, std::string_view("contain"), &ClosedSet::property);
        expect(fatal(found != sets.end()));
        expect(std::ranges::equal(found->words, std::array<std::string_view, 3>{"none", "size", "inline_size"}));
        expect(std::ranges::contains(runtime_properties(), std::string_view("contain")));
    };
}};
