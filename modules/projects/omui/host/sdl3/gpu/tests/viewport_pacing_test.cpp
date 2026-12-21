// The 3D viewport on a real display (OM4; D-187): a scene of forty objects with the chosen one's handles, orbited every
// frame, in a window of 960 × 540 logical pixels on the machine's GPU. Asked for by OMUI_REAL_WINDOW_AT=x,y (screen 2,
// HDMI-0 at 120 Hz: 0,1185 here, with the system's video driver in OMUI_GPU_VIDEO_DRIVER); skipped without it. It says
// the frame's own cost (what the host's step takes on this thread: the picture, the overlay, the list, the encoding)
// and the interval between presented frames, and holds both: every frame at the display's rate, the interval's p99
// within a refresh and a half, and a step's p99 within the 8.3 ms of D-187.
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.host.sdl3.gpu;
import omui.ui.viewport;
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

Value triple(double x, double y, double z) { return Value(Value::List{Value(x), Value(y), Value(z)}); }

// Forty objects on a grid of 8 × 5: boxes, balls and posts.
Value forty() {
    Value::List objects;
    for (int index = 0; index < 40; ++index) {
        const double x = (index % 8 - 3.5) * 1.6, z = (index / 8 - 2.0) * 1.6;
        const char* mesh = index % 3 == 0 ? "box" : index % 3 == 1 ? "sphere" : "cylinder";
        objects.push_back(Value{}.set("id", std::format("o{}", index)).set("mesh", mesh).set("position", triple(x, 0.5, z)).set("colour", triple(0.3 + 0.6 * (index % 5) / 4, 0.4 + 0.5 * (index % 7) / 6, 0.8 - 0.5 * (index % 4) / 3)));
    }
    return Value{}.set("objects", Value(std::move(objects)));
}

}  // namespace

static UTest cases{"host.sdl3.gpu.viewport", [] {
    "on a real display (OMUI_REAL_WINDOW_AT): the viewport orbited every frame holds the display's rate, a step costs at most 8.3 ms at p99"_test = [] {
        namespace os = mcpplibs::os;
        const auto at = os::env::get("OMUI_REAL_WINDOW_AT");
        if (!at || at->empty()) skip("no real display asked for (OMUI_REAL_WINDOW_AT=x,y)");
        std::array<int, 2> place{};
        const auto comma = at->find(',');
        if (comma == std::string::npos || std::from_chars(at->data(), at->data() + comma, place[0]).ec != std::errc{} ||
            std::from_chars(at->data() + comma + 1, at->data() + at->size(), place[1]).ec != std::errc{})
            skip(std::format("OMUI_REAL_WINDOW_AT is x,y, not {}", *at));
        const double seconds = os::env::get("OMUI_PACE_SECONDS") ? std::stod(*os::env::get("OMUI_PACE_SECONDS")) : 4.0;
        const double hz = os::env::get("OMUI_PACE_HZ") ? std::stod(*os::env::get("OMUI_PACE_HZ")) : 120.0;
        agent::install();
        host::sdl3::gpu::install();
        DesktopOptions o;
        o.title = "omui viewport (real display)";
        o.size = {960, 540};
        o.video_driver = os::env::get("OMUI_GPU_VIDEO_DRIVER").value_or("");
        o.vsync = true;
        o.fonts = &fonts();
        o.app = "gpu-viewport-real";
        o.agent = false;
        o.accessibility = false;
        o.renderer = DesktopOptions::Renderer::gpu;
        o.follow_system = false;
        o.position = place;
        o.device_when = DesktopOptions::DeviceWhen::first_frame;
        if (auto lib = os::env::get("OMUI_VULKAN_LIBRARY")) o.vulkan_library = *lib;
        Desktop d(o);
        auto opened = d.open();
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error().text());
        Signal<double> yaw{35.0};
        d.mount("main", scene_viewport({.id = "scene", .pitch = 25, .scene = forty(), .selected = "object.o11", .yaw = Prop<double>(Source{std::nullopt, [yaw] { return Value(yaw.get()); }, {}})}));
        FrameDemandLease asked = d.main().runtime().demand_frames({.min_hz = 120, .max_hz = 120, .preferred_hz = 120, .reason = "pace"});
        // The device made and taken over, the first frames shown.
        const auto warming = std::chrono::steady_clock::now();
        double turn = 35;
        while (std::chrono::steady_clock::now() - warming < std::chrono::seconds(12) && !d.main().gpu()) {
            yaw.set(turn += 0.5);
            (void)d.step(true);
        }
        expect(d.main().gpu()) << "drawn by the GPU";
        std::vector<double> steps, intervals;
        std::size_t shown = d.main().frames_shown();
        std::chrono::steady_clock::time_point last{};
        const auto begun = std::chrono::steady_clock::now();
        while (std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count() < seconds + 0.5) {
            yaw.set(turn += 0.5);  // the camera orbits: the picture, the overlay and the list are made again every frame
            const auto before = std::chrono::steady_clock::now();
            if (!d.step(true)) break;
            const auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration<double>(now - begun).count() < 0.5) continue;
            steps.push_back(std::chrono::duration<double, std::milli>(now - before).count());
            if (d.main().frames_shown() != shown) {
                if (last.time_since_epoch().count() != 0) intervals.push_back(std::chrono::duration<double, std::milli>(now - last).count());
                shown = d.main().frames_shown();
                last = now;
            }
        }
        const auto quantile = [](std::vector<double> values, double share) {
            if (values.empty()) return 0.0;
            std::ranges::sort(values);
            return values[std::min(values.size() - 1, static_cast<std::size_t>(static_cast<double>(values.size()) * share))];
        };
        const double fps = intervals.empty() ? 0.0 : 1000.0 * static_cast<double>(intervals.size()) / std::accumulate(intervals.begin(), intervals.end(), 0.0);
        std::println("  viewport, 40 objects, orbited each frame, {}: {} steps, p50 {:.2f} p99 {:.2f} max {:.2f} ms a step; {} frames shown at {:.1f} fps, interval p99 {:.2f} ms",
                     d.main().gpu() ? "the GPU" : "the CPU", steps.size(), quantile(steps, 0.5), quantile(steps, 0.99), steps.empty() ? 0.0 : *std::ranges::max_element(steps), intervals.size(), fps, quantile(intervals, 0.99));
        expect(fps >= 0.99 * hz) << std::format("the viewport presents {:.1f} frames a second on a {:.0f} Hz display", fps, hz);
        expect(quantile(intervals, 0.99) <= 1.5 * 1000.0 / hz) << std::format("the frame interval's p99 {:.2f} ms", quantile(intervals, 0.99));
        expect(quantile(steps, 0.99) <= 8.3) << std::format("a step's p99 {:.2f} ms: D-187's 8.3", quantile(steps, 0.99));
    };
}};
