// The 3D viewport on a real display (OM4; D-187): a scene of forty objects with the chosen one's handles, orbited every
// frame, in a window of 960 × 540 logical pixels on the machine's GPU. Asked for by OMUI_REAL_WINDOW_AT=x,y (screen 2,
// HDMI-0 at 120 Hz: 0,1185 here, with the system's video driver in OMUI_GPU_VIDEO_DRIVER); skipped without it. Two runs.
// Paced (vsync, a demand for the display's rate): the frames' gate (D-402: the average, the 1% low, the 0.1% low), by the
// display's own refreshes and the drawings the X server had in each (closing design §3.2; the times at which presenting
// returned are printed beside, a diagnosis) — the device's time counts here, a frame it is late with is a missed refresh. Free (no vsync, no
// demand, a frame as soon as the last is done, each waited for on the device): a step's p99 within the 8.3 ms of D-187 —
// what the thread does for a frame (the picture's passes, the overlay, the list, the encoding) and then the device's
// drawing, one after the other: more than a window's frame, which does the two at once. And a zoom (D-415): from forty
// units to a hundredth of one off a ball's side and back, over and over, by the same two gates: the frames in which a
// shape is cut again are frames like the others.
import std;
import mlibs.stats;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.host.sdl3.gpu;
import omui.devtools.x11;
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

static UTest cases{"devtools.pacing.viewport", resource{"machine"}, [] {
    "on a real display (OMUI_REAL_WINDOW_AT): the viewport orbited every frame holds the display's rate, and a frame's own work is at most 8.3 ms at p99"_test = [] {
        namespace os = mcpplibs::os;
        const auto at = os::env::get("OMUI_REAL_WINDOW_AT");
        if (!at || at->empty()) skip("no real display asked for (OMUI_REAL_WINDOW_AT=x,y)");
        std::array<int, 2> place{};
        const auto comma = at->find(',');
        if (comma == std::string::npos || std::from_chars(at->data(), at->data() + comma, place[0]).ec != std::errc{} ||
            std::from_chars(at->data() + comma + 1, at->data() + at->size(), place[1]).ec != std::errc{})
            skip(std::format("OMUI_REAL_WINDOW_AT is x,y, not {}", *at));
        const double seconds = os::env::get("OMUI_PACE_SECONDS") ? std::stod(*os::env::get("OMUI_PACE_SECONDS")) : 90.0;  // what the 0.1% low takes (D-402)
        const double hz = os::env::get("OMUI_PACE_HZ") ? std::stod(*os::env::get("OMUI_PACE_HZ")) : 120.0;
        agent::install();
        host::sdl3::gpu::install();
        struct Run {
            std::vector<double> steps, intervals;
            std::expected<std::vector<std::vector<std::uint64_t>>, std::string> seen = std::unexpected("not watched");
            bool                gpu = false;
        };
        const auto run = [&](bool paced, bool zoomed = false) {
            Run out;
            DesktopOptions o;
            o.title = "omui viewport (real display)";
            o.size = {960, 540};
            o.video_driver = os::env::get("OMUI_GPU_VIDEO_DRIVER").value_or("");
            o.vsync = paced;
            o.time_device = !paced;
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
            Signal<double> yaw{35.0}, away{9.0};
            // The camera a frame on: orbited, or on its way in or out, a doubling of the distance every 24 frames.
            int frame = 0;
            const auto go = [&] {
                if (!zoomed) return yaw.set(yaw.get() + 0.5);
                const int at = ++frame % 576;
                away.set(40.0 * std::exp2(-(at < 288 ? at : 576 - at) / 24.0));
            };
            d.mount("main", scene_viewport({.id = "scene", .distance = Prop<double>(Source{std::nullopt, [away] { return Value(away.get()); }, {}}), .pitch = 25, .scene = forty(), .selected = "object.o11", .x = zoomed ? -0.8 : 0.0, .y = zoomed ? 1.0 : 0.0, .yaw = Prop<double>(Source{std::nullopt, [yaw] { return Value(yaw.get()); }, {}})}));
            std::optional<FrameDemandLease> asked;
            if (paced) asked = d.main().runtime().demand_frames({.min_hz = 120, .max_hz = 120, .preferred_hz = 120, .reason = "pace"});
            // The device made and taken over, the first frames shown.
            const auto warming = std::chrono::steady_clock::now();
            while (std::chrono::steady_clock::now() - warming < std::chrono::seconds(12) && !d.main().gpu()) {
                go();
                (void)d.step(paced);
            }
            expect(d.main().gpu()) << "drawn by the GPU";
            out.gpu = d.main().gpu();
            std::expected<devtools::x11::Shown, std::string> watch = std::unexpected("not watched");
            bool watched = false;
            std::size_t shown = d.main().frames_shown();
            std::chrono::steady_clock::time_point last{};
            const auto begun = std::chrono::steady_clock::now();
            while (std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count() < seconds + 0.5) {
                go();  // the camera orbits, or zooms: the picture, the overlay and the list are made again every frame
                const auto before = std::chrono::steady_clock::now();
                if (!d.step(paced)) break;
                const auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration<double>(now - begun).count() < 0.5) continue;
                if (paced && !watched) {  // both series begin here
                    watched = true, watch = devtools::x11::Shown::start();
                    shown = d.main().frames_shown();
                    continue;
                }
                out.steps.push_back(std::chrono::duration<double, std::milli>(now - before).count());
                if (d.main().frames_shown() != shown) {
                    if (last.time_since_epoch().count() != 0) out.intervals.push_back(std::chrono::duration<double, std::milli>(now - last).count());
                    shown = d.main().frames_shown();
                    last = now;
                }
            }
            if (watch) out.seen = watch->stop();
            else out.seen = std::unexpected(watch.error());
            return out;
        };
        for (const bool zoomed : {false, true}) {
        const Run paced = run(true, zoomed);
        std::println("  viewport, 40 objects, {} each frame, paced, {}; presenting returned: {}", zoomed ? "zoomed" : "orbited", paced.gpu ? "the GPU" : "the CPU", mlibs::stats::pacing(paced.intervals, hz).text());
        expect(paced.seen.has_value() && paced.seen->size() == 1u) << "the window's refreshes seen from outside: " << (paced.seen ? std::format("{} windows", paced.seen->size()) : paced.seen.error());
        if (paced.seen && paced.seen->size() == 1u) {
            const mlibs::stats::Pacing shown = mlibs::stats::pacing_by_refresh(paced.seen->front(), hz);
            std::println("    by the display's refreshes: {}", shown.text());
            for (const std::string& wrong : shown.wrong()) expect(false) << wrong;
        }
        const Run free = run(false, zoomed);
        const mlibs::stats::Summary work = mlibs::stats::summary(free.steps);
        std::println("  viewport, 40 objects, {} each frame, free, {}: {} frames, a frame's work p50 {:.2f} p99 {:.2f} max {:.2f} ms", zoomed ? "zoomed" : "orbited", free.gpu ? "the GPU" : "the CPU", work.count, work.p50, work.p99, work.max);
        expect(work.count > 0u && work.p99 <= 8.3) << std::format("a frame's work p99 {:.2f} ms: D-187's 8.3", work.p99);
        }
    };
}};
