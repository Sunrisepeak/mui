// What a review costs those who go on working (the review's design, V2): a page of two thousand nodes, one of them
// changed each frame, the picture going on and the picture held still under a review. A held picture is copied, not drawn
// again: a change is answered at most five milliseconds later for it.
import std;
import mcpplibs.os;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import omui.core;
import omui.view;
import omui.ui.base;
import omui.host.headless;

using namespace mcpplibs::mtest;
using namespace omui;

static Bench held{"ui/review-held",
                  skip_if{mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty(), "a time is of a release build on a machine nothing else uses: OMUI_BENCH=1"},
                  at_most{"dearer", 5}, [] {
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
    const auto change = [&](bench::lap&) {
        window.runtime().set(window.find(std::format("cell{}", turn % 2000)), "background", Value(turn % 2 ? "danger" : "success"));
        ++turn;
        window.step();
    };
    const double open = bench::each("open", change).p50;
    reviewing.set(true);
    window.settle();
    expect(!window.runtime().still().empty());
    metric("dearer", (bench::each("held", change).p50 - open) * 1000, "ms");
}};
