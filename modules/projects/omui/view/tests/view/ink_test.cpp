// What a node draws in the window's last frame (Runtime::ink_bounds): a stretched text's words, a painted box whole,
// nothing a scroll view cuts off.
import std;
import mlibs.text.harfbuzz;
import omui.view;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        if (auto added = made.add_defaults(); !added) std::println("fonts: {}", added.error());
        return made;
    }();
    return collection;
}

static UTest cases{"view.ink", [] {
    "a stretched text draws its words, a box with a background its box, a container what is in it"_test = [] {
        RuntimeOptions options;
        options.fonts = &fonts();
        options.size = {300, 200};
        Runtime runtime(options);
        runtime.mount("main", column({.width = 300, .height = 200},
                                     {text({.id = "short", .text = "hi"}), text({.id = "long", .text = "a longer line of words"}),
                                      box({.id = "painted", .width = 80, .height = 40, .background = Fill(std::string("#ff0000"))}),
                                      column({.id = "held"}, {text({.id = "inner", .text = "hi"})})}));
        runtime.frame({});
        const auto ink = [&](std::string_view id) { return runtime.ink_bounds(runtime.find(std::format("main/{}", id))); };
        const auto box_of = [&](std::string_view id) { return runtime.drawn_bounds(runtime.find(std::format("main/{}", id))); };
        expect(fatal(box_of("short").width > 299)) << "stretched over its column: " << box_of("short").width;
        const Rect shorter = ink("short"), longer = ink("long");
        expect(shorter.width > 4 && shorter.width < 40) << "as wide as its words: " << shorter.width;
        expect(longer.width > 3 * shorter.width && longer.width < 280) << longer.width;
        expect(shorter.x >= box_of("short").x && shorter.y >= box_of("short").y && shorter.y + shorter.height <= box_of("short").y + box_of("short").height + 0.01f)
            << "within its box";
        const Rect painted = box_of("painted"), drawn = ink("painted");
        expect(drawn.x == painted.x && drawn.y == painted.y && drawn.width == painted.width && drawn.height == painted.height)
            << drawn.width << "x" << drawn.height;
        expect(std::abs(ink("held").width - ink("held/inner").width) < 0.01f && box_of("held").width > 299) << "a container draws what is in it";
    };

    "what a scroll view cuts off does not count; nothing drawn is the box"_test = [] {
        RuntimeOptions options;
        options.fonts = &fonts();
        options.size = {300, 200};
        Runtime runtime(options);
        runtime.mount("main", column({}, {scroll({.id = "view", .height = 50},
                                                             {box({.id = "first", .width = 100, .height = 40, .background = Fill(std::string("#00ff00"))}),
                                                              box({.id = "second", .width = 100, .height = 40, .background = Fill(std::string("#0000ff"))})}),
                                                      box({.id = "empty", .width = 60, .height = 30})}));
        runtime.frame({});
        const auto find = [&](std::string_view id) { return runtime.find(std::format("main/{}", id)); };
        const NodeId second = find("view/second");
        expect(fatal(runtime.valid(second)));
        const Rect whole = runtime.drawn_bounds(second), seen = runtime.ink_bounds(second);
        expect(whole.height == 40 && std::abs(seen.height - 10) < 1.01f) << "10 of its 40 px are in the view: " << seen.height;
        const Rect empty = runtime.drawn_bounds(find("empty")), of_nothing = runtime.ink_bounds(find("empty"));
        expect(of_nothing.x == empty.x && of_nothing.y == empty.y && of_nothing.width == empty.width && of_nothing.height == empty.height);
        expect(runtime.ink_bounds(NodeId{}).empty());
    };
}};

}  // namespace
