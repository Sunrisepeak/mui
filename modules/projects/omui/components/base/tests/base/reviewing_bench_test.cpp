// What a review costs those who go on working (the review's design, V2): a page of two thousand nodes, one of them
// changed each frame, the picture going on and the picture held still under a review. A held picture is copied, not drawn
// again: a change is answered as soon either way.
import std;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import omui.core;
import omui.view;
import omui.ui.base;
import omui.host.headless;

using namespace mcpplibs::mtest;
using namespace omui;

static Bench held{"ui/review-held", at_most{"held.p95", 0.005}, [] {
    HeadlessOptions options;
    options.size = {1280, 800};
    Headless window(options);
    Signal<bool> reviewing = signal(false);
    std::vector<Element> cells;
    for (int index = 0; index < 2000; ++index)
        cells.push_back(box({.id = std::format("cell{}", index), .width = 18, .height = 14, .background = index % 3 ? "surface_variant" : "accent"}));
    Element grid = row({.id = "grid", .gap = 2}, std::move(cells));
    grid.prop("wrap", Source(Value(true)));
    ReviewTools tools;
    tools.ask = [](std::string_view) -> std::expected<Value, std::string> { return Value{Value::Map{}}; };
    window.mount("main", stack({.id = "page", .width = 1280, .height = 800}, {std::move(grid), review_layer("review", reviewing, tools)}));
    window.settle();
    int turn = 0;
    const auto change = [&] {
        window.runtime().set(window.find(std::format("cell{}", turn % 2000)), "background", Value(turn % 2 ? "danger" : "success"));
        ++turn;
        window.step();
    };
    bench::each("open", [&](bench::lap&) { change(); });
    reviewing.set(true);
    window.settle();
    expect(!window.runtime().still().empty());
    bench::each("held", [&](bench::lap&) { change(); });
}};
