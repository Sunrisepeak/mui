// The 3D viewport drawn on the host's device (OM4; D-187): its mesh pass on the window's GPU, shown as it is, with the
// depth and who drew each pixel read back for the overlay and a click. The CPU reference is the truth: the device's
// picture is held to what the reference draws of the same scene and camera — the pixels within a level except along
// an edge, the depth, and the object each pixel names — and a click on a pixel names the object that drew it. On the
// machine's GPU (lavapipe in CI; required with OMUI_REQUIRE_GPU=1).
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.host.sdl3.gpu;
import omui.ui.viewport;
import mrender.mesh;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace vp = omui::viewport;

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

Value object(std::string_view id, std::string_view mesh, double x, double y, double z, double r, double g, double b) {
    return Value{}.set("id", std::string(id)).set("mesh", std::string(mesh)).set("position", triple(x, y, z)).set("colour", triple(r, g, b));
}

Value yard() {
    return Value{}.set("objects", Value::List{object("crate", "box", 0, 0.5, 0, 0.8, 0.25, 0.2), object("ball", "sphere", 2.2, 0.5, 0.4, 0.2, 0.45, 0.85),
                                              object("post", "cylinder", -2.2, 0.5, -1, 0.9, 0.75, 0.25)});
}

}  // namespace

static UTest cases{"host.sdl3.gpu.viewport.device", [] {
    "the viewport's picture on the device is the reference's: pixels, depth, who drew each pixel, and a click names the object"_test = [] {
        namespace os = mcpplibs::os;
        agent::install();
        host::sdl3::gpu::install();
        DesktopOptions o;
        o.title = "omui viewport (device)";
        o.size = {640, 400};
        o.video_driver = os::env::get("OMUI_GPU_VIDEO_DRIVER").value_or("offscreen");
        if (!os::env::get("OMUI_REAL_WINDOW_AT")) o.render_driver = "software";  // else the machine's own device
        o.vsync = false;
        o.fonts = &fonts();
        o.app = "gpu-viewport-device";
        o.agent = false;
        o.accessibility = false;
        o.renderer = DesktopOptions::Renderer::gpu;
        o.follow_system = false;
        o.device_when = DesktopOptions::DeviceWhen::first_frame;
        if (auto lib = os::env::get("OMUI_VULKAN_LIBRARY")) o.vulkan_library = *lib;
        Desktop d(o);
        auto opened = d.open();
        if (!opened) {
            if (os::env::get("OMUI_REQUIRE_GPU") == "1") expect(false) << std::format("OMUI_REQUIRE_GPU=1: {}", opened.error());
            else std::println("  no GPU for the window here ({})", opened.error());
            return;
        }
        d.mount("main", scene_viewport({.id = "view", .distance = 9, .pitch = 25, .scene = yard(), .selected = "object.crate", .yaw = 10}));
        SceneViewport* view = nullptr;
        for (int turn = 0; turn < 40; ++turn) {
            (void)d.step(false);
            view = d.main().runtime().component<SceneViewport>(d.main().runtime().find("main"));
            if (view && view->drawn_on_device()) break;
        }
        expect(d.main().gpu()) << "the window is drawn by the GPU";
        if (!(expect(view != nullptr && view->drawn_on_device()) << "the viewport's picture was drawn on the device")) return;

        const mrender::mesh::Targets reference = view->reference();
        const std::vector<std::uint8_t> picture = view->picture_pixels();
        const auto size = view->picture_size();
        const int width = static_cast<int>(size.width), height = static_cast<int>(size.height);
        if (!(expect(eq(reference.width, width) && eq(reference.height, height) && eq(picture.size(), static_cast<std::size_t>(width) * height * 4)))) return;

        std::size_t level1 = 0, level6 = 0, alpha_wrong = 0;
        double sum = 0;
        int worst = 0;
        for (std::size_t pixel = 0; pixel < static_cast<std::size_t>(width) * height; ++pixel) {
            int most = 0;
            for (std::size_t part = 0; part < 3; ++part) most = std::max(most, std::abs(static_cast<int>(picture[pixel * 4 + part]) - static_cast<int>(reference.colour[pixel * 4 + part])));
            alpha_wrong += picture[pixel * 4 + 3] != 255;
            level1 += most > 1, level6 += most > 6, sum += most, worst = std::max(worst, most);
        }
        const double count = static_cast<double>(width) * height;
        std::println("  viewport on {} at {} x {}: {} pixels further than 1 level from the reference ({:.3f}%), {} further than 6 ({:.3f}%), mean {:.4f}, worst {}",
                     d.main().gpu() ? "the device" : "the CPU", width, height, level1, 100.0 * static_cast<double>(level1) / count, level6, 100.0 * static_cast<double>(level6) / count, sum / count, worst);
        expect(eq(alpha_wrong, std::size_t{0})) << "every pixel is opaque";
        expect(lt(static_cast<double>(level6), 0.001 * count)) << "pixels along an edge";
        expect(lt(sum / count, 0.1));
        // And no pixel but an edge's is further than a level.
        expect(lt(static_cast<double>(level1), 0.001 * count)) << "pixels further than a level";

        // The depth the overlay is hidden by, and who drew each pixel.
        const std::span<const float> depth = view->depth_values();
        if (!(expect(eq(depth.size(), static_cast<std::size_t>(width) * height)))) return;
        std::size_t both = 0, apart = 0, named = 0, other = 0;
        double worst_depth = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const std::size_t pixel = static_cast<std::size_t>(y) * width + x;
                const float is = reference.depth[pixel], said = depth[pixel];
                if (is > 0.0f && said > 0.0f) {  // reversed: 0 is without end
                    ++both;
                    const double gap = std::abs(static_cast<double>(is) - static_cast<double>(said)) / static_cast<double>(is);  // of the depth: it is one over how far
                    worst_depth = std::max(worst_depth, gap);
                    apart += gap > 1e-4;
                }
                const auto id = reference.ids[pixel];
                std::string expected;
                if (id.draw != mrender::mesh::none && id.draw < reference.draws.size())
                    for (const char* who : {"crate", "ball", "post"})
                        if (reference.draws[id.draw].id == vp::instance_number(who)) expected = who;
                const auto said_object = view->object_at({(static_cast<float>(x) + 0.5f) / d.main().scale(), (static_cast<float>(y) + 0.5f) / d.main().scale()});
                named += !expected.empty();
                other += expected != said_object.value_or("");
            }
        std::println("  depth: {} pixels both drew, worst {:.2e} of it, {} further than 1e-4; who drew: {} pixels name an object, {} name another than the reference's ({:.3f}%)", both, worst_depth, apart, named, other,
                     100.0 * static_cast<double>(other) / count);
        expect(gt(named, std::size_t{5000}) && eq(both, named)) << "a depth wherever something is drawn, and nowhere else";
        expect(lt(static_cast<double>(apart), 0.002 * static_cast<double>(both)));
        expect(lt(static_cast<double>(other), 0.001 * count)) << "an edge's pixels";

        // A click on the middle of each object names it; on the sky, none.
        for (const char* who : {"crate", "ball", "post"}) {
            const auto at = view->position_of(std::string("object.") + who);
            if (!(expect(at.has_value()) << who)) continue;
            expect(view->object_at(*at) == std::optional<std::string>(who)) << std::format("the {} at ({:.0f}, {:.0f}): {}", who, at->x, at->y, view->object_at(*at).value_or("nothing"));
        }
        expect(!view->object_at({2, 2}).has_value()) << "the sky names nothing";

        // Nearer and nearer to the ball's side, and far off: each time the ball is cut again and given to the device, and
        // its picture is the reference's as before (D-415).
        const auto put = [&](Value of) {
            Invocation call;
            call.actor = {"agent", "test", {}};
            call.args = std::move(of);
            expect(d.main().tree().act("main", "set_camera", call).exit_code() == std::optional<int>(0));
            for (int turn = 0; turn < 3; ++turn) (void)d.step(false);
        };
        for (const double distance : {300.0, 2.0, 0.05, 1e-3, 2e-5}) {
            put(Value{}.set("yaw", 0.0).set("pitch", 0.0).set("distance", distance).set("x", 2.2 + 0.5 / std::sqrt(2.0)).set("y", 0.5 + 0.5 / std::sqrt(2.0)).set("z", 0.4));
            expect(view->drawn_on_device()) << distance;
            const mrender::mesh::Targets truth = view->reference();
            const std::vector<std::uint8_t> shown = view->picture_pixels();
            if (!(expect(eq(shown.size(), truth.colour.size())) << distance)) continue;
            std::size_t off = 0;
            double total = 0;
            for (std::size_t pixel = 0; pixel < shown.size() / 4; ++pixel) {
                int most = 0;
                for (std::size_t part = 0; part < 3; ++part) most = std::max(most, std::abs(static_cast<int>(shown[pixel * 4 + part]) - static_cast<int>(truth.colour[pixel * 4 + part])));
                off += most > 6, total += most;
            }
            std::println("  from {:g} of the ball's side: {} pixels further than 6 levels from the reference ({:.3f}%), mean {:.4f}", distance, off, 100.0 * static_cast<double>(off) / count, total / count);
            expect(lt(static_cast<double>(off), 0.001 * count) && lt(total / count, 0.1)) << distance;
        }
        // Two faces a ten-thousandth of the way apart: the device has the nearer before the other, at every scale.
        const auto box = [](std::string_view id, double size, double front) {
            const auto three = [](double value, double z) { return Value(Value::List{Value(value), Value(value), Value(z)}); };
            return Value{}.set("id", std::string(id)).set("mesh", "box").set("position", three(0, front - size / 2)).set("scale", three(size, size));
        };
        for (const double distance : {1e-3, 1.0, 1e5}) {
            Invocation call;
            call.actor = {"agent", "test", {}};
            call.args = Value{}.set("scene", Value{}.set("objects", Value(Value::List{box("behind", 0.5 * distance, 0), box("before", 0.3 * distance, 1e-4 * distance)})));
            expect(d.main().tree().act("main", "set_scene", call).exit_code() == std::optional<int>(0));
            put(Value{}.set("yaw", 30.0).set("pitch", 20.0).set("distance", distance).set("x", 0.0).set("y", 0.0).set("z", 0.0));
            int mistaken = 0;
            for (int row = 0; row < 40; ++row)
                for (int column = 0; column < 40; ++column) {
                    const auto on = view->screen_of({(column / 39.0 - 0.5) * 0.29 * distance, (row / 39.0 - 0.5) * 0.29 * distance, 1e-4 * distance});
                    mistaken += !on || view->object_at(*on) != std::optional<std::string>("before");
                }
            expect(eq(mistaken, 0)) << distance;
        }
    };
}};
