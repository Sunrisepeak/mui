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
    window.scroll(over, {0, -240}, false);  // nearer than the whole: the cards read
    window.settle();
    const auto turned = [&](omui::Point by, bool precise) {
        omui::WheelEvent wheel;
        wheel.position = over, wheel.delta = by, wheel.precise = precise;
        window.step({wheel});
    };
    // What is measured happens: a turn of the wheel is a camera elsewhere in the same frame.
    const std::string card = std::format("preview.canvas.document.src.shot{:03}.ts_shot", cards * 44 / 100);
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

// A camera's frame costs what is on the screen, not what is on the canvas: with twenty-five cards all of them live, with a
// hundred as many live and the rest at rest, a frame is at most twice as dear, in any build. In a release build on a quiet
// machine a frame of the hundred is under a millisecond (the design, §6c).
static Bench hundred_cards{"studio/canvas-100", at_most{"pan.dearer", 2}, at_most{"zoom.dearer", 2}, [] {
    const Moved few = moved(25), hundred = moved(100);
    metric("pan.dearer", hundred.pan / few.pan, "x");
    metric("zoom.dearer", hundred.zoom / few.zoom, "x");
}};
