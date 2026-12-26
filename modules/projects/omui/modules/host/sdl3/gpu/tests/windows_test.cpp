// Several windows on devices (OM1): each window has a device of its own and draws on it, on the machine's GPU (lavapipe
// in CI; required with OMUI_REQUIRE_GPU=1). Their frames on a real display are omui.devtools' windows_pacing_test.
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.host.sdl3.gpu;  // the GPU path, installed as an application's SDK installs it
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

DesktopOptions options(std::string app) {
    agent::install();
    host::sdl3::gpu::install();
    DesktopOptions o;
    o.title = "openmui windows";
    o.size = {640, 480};
    o.video_driver = "offscreen";
    o.render_driver = "software";
    o.vsync = false;
    o.fonts = &fonts();
    o.app = std::move(app);
    o.agent = false;
    o.accessibility = false;
    o.renderer = DesktopOptions::Renderer::gpu;
    o.follow_system = false;
    o.device_when = DesktopOptions::DeviceWhen::first_frame;
    if (auto lib = mcpplibs::os::env::get("OMUI_VULKAN_LIBRARY")) o.vulkan_library = *lib;
    if (auto video = mcpplibs::os::env::get("OMUI_GPU_VIDEO_DRIVER")) o.video_driver = *video;
    return o;
}

View swatch(Signal<std::string> colour) {
    return column({.padding = 20}, {box({.id = "swatch", .width = 200, .height = 200,
                                         .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}})})});
}

}  // namespace

static UTest cases{"host.sdl3.gpu.windows", [] {

    "each window has a device of its own and draws on it"_test = [] {
        Desktop d(options("gpu-windows"));
        auto opened = d.open();
        if (!opened) {
            if (mcpplibs::os::env::get("OMUI_REQUIRE_GPU") == "1") expect(false) << opened.error().text();
            else std::println("  no GPU for the window here ({})", opened.error());
            return;
        }
        Signal<std::string> first{"#2563eb"}, other{"#e11d48"};
        d.mount("main", swatch(first));
        WindowOptions w;
        w.name = "other";
        w.size = {320, 240};
        auto made = d.open_window(w);
        expect(made.has_value()) << (made ? "" : made.error().text());
        if (!made) return;
        (*made)->mount("main", swatch(other));
        for (int i = 0; i < 6; ++i) (void)d.step(false);
        expect(d.main().gpu() && (*made)->gpu()) << "both drawn by the GPU, each on its device";
        const auto a = d.main().window_pixels();
        const auto b = (*made)->window_pixels();
        expect(a.has_value() && b.has_value());
        if (!a || !b) return;
        const auto at = [](const mrender::raster::Surface& s, float scale) { return s.at(static_cast<int>(30 * scale), static_cast<int>(30 * scale)); };
        const auto blue = at(*a, d.main().scale());
        const auto red = at(*b, (*made)->scale());
        expect(blue.b > 200 && blue.r < 80) << std::format("the first's swatch {} {} {}", blue.r, blue.g, blue.b);
        expect(red.r > 200 && red.b < 120) << std::format("the second's swatch {} {} {}", red.r, red.g, red.b);
    };
}};
