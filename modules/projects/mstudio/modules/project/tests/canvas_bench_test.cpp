// The canvas's cost (the canvas design 2026-12-24, CD1): a hundred documents on it, each a card drawn by its domain, and
// the camera moved — a frame of a pan, a frame of a zoom — and one at rest. What is measured is all the window does for
// the frame on the CPU: input, layout, what is live, the display list.
import std;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import mcpplibs.os;
import omui.core;
import omui.host.headless;
import mstudio.project;

using namespace mcpplibs::mtest;
namespace editors = mstudio::editors;

// A canvas of so many cards, the camera moved over it: the median frame of a pan and of a zoom, in seconds.
struct Moved {
    double pan = 0, zoom = 0;
};

static Moved moved(int cards) {
    const auto directory = temp_dir() / std::format("canvas-{}", cards);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory / "src");
    std::string entries = "[package.metadata.openmui.entries]\n";
    for (int each = 0; each < cards; ++each) entries += std::format("shot{0:03} = \"src/shot{0:03}.ts\"\n", each);
    expect(mcpplibs::os::fs::write_atomic(directory / "mcpp.toml", "[package]\nname = \"hundred\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\"]\n" + entries).has_value());
    for (int each = 0; each < cards; ++each)
        expect(mcpplibs::os::fs::write_atomic(directory / "src" / std::format("shot{:03}.ts", each),
                                              std::format("import {{ animation }} from \"hanim\";\nexport const shot = animation({{ size: [320, 180], background: \"#141a33\",\n"
                                                          "  objects: [{{ id: \"dot\", shape: {{ circle: 20 }}, at: [{}, 90], fill: \"#ff8a3d\" }}, {{ id: \"bar\", shape: {{ rect: [120, 12] }}, at: [160, 150], fill: \"#7c6cf0\" }}],\n"
                                                          "  program: {{ do: \"move_to\", object: \"dot\", to: [280, 90], duration: 1 }} }});\n",
                                                          40 + each))
                   .has_value());
    auto opened = mstudio::Project::open({.directory = directory, .name = "hundred", .domains = {mstudio::animation()}, .record = false});
    expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
    mstudio::Project& project = **opened;
    omui::HeadlessOptions options;
    options.size = {1600, 1000};
    omui::Headless window(options);
    project.attach(window.runtime());
    window.mount("main", editors::window(project.studio()));
    window.settle();
    const omui::Point over = window.bounds("canvas.canvas").center();
    window.move(over);
    // The card drawn nearest to the middle: those that lie outside have no place in the window.
    const auto in_the_middle = [&] {
        std::string nearest;
        double least = std::numeric_limits<double>::infinity();
        for (int each = 0; each < cards; ++each) {
            const std::string id = std::format("preview.canvas.document.src.shot{:03}.ts_shot", each);
            const omui::Rect box = window.bounds(id);
            const double away = std::hypot(box.center().x - over.x, box.center().y - over.y);
            if (box.width > 0 && away < least) least = away, nearest = id;
        }
        return nearest;
    };
    // As near on either canvas: the cards are as large, so there are as many on screen, and what differs is how many lie outside.
    std::string card = in_the_middle();
    for (int turn = 0; turn < 40 && window.bounds(card).width < 300; ++turn) window.scroll(over, {0, -40}, false), window.settle(), card = in_the_middle();
    int shown = 0;
    for (int each = 0; each < cards; ++each) shown += window.bounds(std::format("preview.canvas.document.src.shot{:03}.ts_shot", each)).width > 0;
    std::println("  {} cards: {} on screen, {:.0f} wide", cards, shown, window.bounds(card).width);
    const auto turned = [&](omui::Point by, bool precise) {
        omui::WheelEvent wheel;
        wheel.position = over, wheel.delta = by, wheel.precise = precise;
        window.step({wheel});
    };
    // What is measured happens: a turn of the wheel is a camera elsewhere in the same frame.
    const omui::Rect before = window.bounds(card);
    turned({12, 0}, true);
    const omui::Rect panned = window.bounds(card);
    turned({0, -40}, false);
    const omui::Rect zoomed = window.bounds(card);
    expect(before.width > 0 && std::abs(panned.x - before.x) > 5) << "panned: " << before.x << " to " << panned.x;
    expect(zoomed.width > panned.width) << "zoomed: " << panned.width << " to " << zoomed.width;
    int frame = 0;
    const double pan = bench::each(std::format("pan-{}", cards), [&](bench::lap&) { turned({frame++ % 40 < 20 ? 12.0f : -12.0f, 0}, true); }).p50;
    const double zoom = bench::each(std::format("zoom-{}", cards), [&](bench::lap&) { turned({0, frame++ % 40 < 20 ? 8.0f : -8.0f}, false); }).p50;
    bench::each(std::format("rest-{}", cards), [&](bench::lap&) { window.step(); });
    project.detach(window.runtime());
    return {.pan = pan, .zoom = zoom};
}

// A camera's frame costs what is on the screen, not what is on the canvas: as many cards seen as large, of twenty-five and
// of a hundred, a frame is at most twice as dear, in any build. In a release build on a quiet
// machine a frame of the hundred is under a millisecond (the design, §6c).
static Bench hundred_cards{"studio/canvas-100",
             skip_if{mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty(), "a time is of a release build on a machine nothing else uses: OMUI_BENCH=1"},
             at_most{"pan.dearer", 2}, at_most{"zoom.dearer", 2}, [] {
    const Moved few = moved(25), hundred = moved(100);
    metric("pan.dearer", hundred.pan / few.pan, "x");
    metric("zoom.dearer", hundred.zoom / few.zoom, "x");
}};
