// The device's lifetime, one contract (D-404): before a host's device goes, each component destroys what it made on it, in
// the call that tells it — when a window closes with a program still holding its interface, when one window closes before
// another, when the device is lost and another takes its place. A component that says nothing costs memory, not a crash.
// On the machine's GPU (lavapipe in CI; required with OMUI_REQUIRE_GPU=1); the loss is a renderer's that says so when told.
import std;
import mlibs.compose;
import mlibs.rhi;
import mrender.frame;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.core;
import omui.host.sdl3;
import omui.host.sdl3.gpu;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace rhi = mlibs::rhi;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

// What the test counts of its components: textures made and destroyed, and how often they were told.
struct Count {
    int made = 0, destroyed = 0, told = 0;
};
Count careful, silent;

// Draws itself on the host's device, where there is one, into a texture of its own: orange; green without a device.
struct Painted {
    Services*                   services = nullptr;
    NodeId                      node{};
    Count*                      count = nullptr;
    mutable rhi::Device*        device = nullptr;
    mutable rhi::Texture        texture{};
    mutable std::uint64_t       number = 0;
    void mount(Services& s, NodeId n) { services = &s, node = n; }
    ~Painted() {
        let_go();
        if (services && number != 0) services->remove_picture(number);
    }
    void let_go() const {
        if (!device) return;
        device->destroy(texture), ++count->destroyed;
        device = nullptr;
    }
    Size measure(MeasureContext&, std::optional<float>, std::optional<float>, mlibs::layout::Available, mlibs::layout::Available) { return {40, 40}; }
    void paint(PaintContext& ctx) const {
        const Rect whole{0, 0, ctx.size.width, ctx.size.height};
        if (rhi::Device* host = ctx.services.device(); host && !device) {
            const std::array<std::uint8_t, 4> orange{255, 128, 0, 255};
            auto made = host->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, 1, 1, rhi::TextureUsage::sampled, "painted"});
            if (made) {
                rhi::CommandList list;
                list.upload(*made, {0, 0, 1, 1}, std::as_bytes(std::span(orange)));
                (void)host->submit(list);
                device = host, texture = *made, ++count->made;
            }
        }
        if (!device) return ctx.list.fill_rect(whole, mrender::Paint::solid(Color{0, 1, 0, 1}));
        if (number == 0) number = ctx.services.add_device_picture([this]() -> std::optional<rhi::Texture> { return device ? std::optional(texture) : std::nullopt; });
        ctx.list.external_texture(number, whole, 1, mrender::Sampling::nearest);
    }
};
struct Careful : Painted {
    static constexpr std::string_view name = "test_careful";
    Careful() { count = &careful; }
    void device_leaves() { ++count->told, let_go(); }
};
struct Silent : Painted {
    static constexpr std::string_view name = "test_silent";
    Silent() { count = &silent; }
};

template <class C>
View shown() {
    Element made;
    made.type = &component_type<C>();
    made.id = "shown";
    return column({.padding = 20}, {std::move(made)});
}

// The provider, with a renderer that says its device is lost when told to: once for each asked for.
int losses = 0;
struct Losing final : GpuRenderer {
    std::unique_ptr<GpuRenderer> drawn;
    explicit Losing(std::unique_ptr<GpuRenderer> by) : drawn(std::move(by)) {}
    rhi::Result<void> render(std::span<const mrender::FrameLayer> layers, rhi::Texture target, std::uint32_t width, std::uint32_t height, const mrender::GpuFrameOptions& options) override {
        if (losses > 0) return --losses, rhi::fail(rhi::Errc::device_lost, "the test took it away");
        return drawn->render(layers, target, width, height, options);
    }
};
struct Making final : GpuMaking {
    std::unique_ptr<GpuMaking> by;
    explicit Making(std::unique_ptr<GpuMaking> begun) : by(std::move(begun)) {}
    bool ready() const override { return by->ready(); }
    rhi::Result<std::unique_ptr<rhi::Device>> get() override { return by->get(); }
    std::unique_ptr<GpuRenderer> renderer() override { return nullptr; }  // the host asks the service for one
};
void install() {
    static const GpuService service = [] {
        GpuService made = host::sdl3::gpu::service();
        made.name = "losing";
        made.begin = [](const GpuDeviceOptions& options) -> std::unique_ptr<GpuMaking> { return std::make_unique<Making>(host::sdl3::gpu::service().begin(options)); };
        made.renderer = [](rhi::Device& device) -> rhi::Result<std::unique_ptr<GpuRenderer>> {
            auto by = host::sdl3::gpu::service().renderer(device);
            if (!by) return std::unexpected(by.error());
            return std::make_unique<Losing>(std::move(*by));
        };
        return made;
    }();
    (void)mlibs::compose::process().install(gpu_slot, service, service.name);
}

DesktopOptions options(std::string app) {
    agent::install();
    install();
    DesktopOptions o;
    o.title = "openmui device";
    o.size = {320, 240};
    o.video_driver = mcpplibs::os::env::get("OMUI_GPU_VIDEO_DRIVER").value_or("offscreen");
    if (!mcpplibs::os::env::get("OMUI_REAL_WINDOW_AT")) o.render_driver = "software";
    o.vsync = false;
    o.fonts = &fonts();
    o.app = std::move(app);
    o.agent = false;
    o.accessibility = false;
    o.renderer = DesktopOptions::Renderer::gpu;
    o.follow_system = false;
    o.device_when = DesktopOptions::DeviceWhen::first_frame;
    if (auto lib = mcpplibs::os::env::get("OMUI_VULKAN_LIBRARY")) o.vulkan_library = *lib;
    return o;
}

// Whether there is a GPU to draw with here (said, or required).
bool there(const std::expected<void, ViewFailure>& opened) {
    if (opened) return true;
    if (mcpplibs::os::env::get("OMUI_REQUIRE_GPU") == "1") expect(false) << std::format("OMUI_REQUIRE_GPU=1: {}", opened.error());
    else std::println("  no GPU for the window here ({})", opened.error());
    return false;
}

mrender::raster::Rgba8 seen(DesktopWindow& window, int x = 40, int y = 40) {
    auto pixels = window.window_pixels();
    return pixels ? pixels->at(static_cast<int>(x * window.runtime().scale()), static_cast<int>(y * window.runtime().scale())) : mrender::raster::Rgba8{};
}
bool orange(mrender::raster::Rgba8 pixel) { return pixel.r > 250 && std::abs(pixel.g - 128) <= 2 && pixel.b < 5; }

}  // namespace

static UTest cases{"host.sdl3.gpu.device", [] {
    "a window closes while its interface is kept: what a component made there is destroyed first, and the component lives on"_test = [] {
        careful = {};
        Desktop desktop(options("device-close"));
        if (!there(desktop.open())) return;
        desktop.mount("main", shown<Careful>());
        for (int turn = 0; turn < 3; ++turn) (void)desktop.step(false);
        expect(orange(seen(desktop.main()))) << "drawn on the device";
        expect(eq(careful.made, 1) && eq(careful.destroyed, 0));
        desktop.main().close();
        for (int turn = 0; turn < 3; ++turn) (void)desktop.step(false);
        expect(eq(careful.told, 1) && eq(careful.destroyed, 1)) << careful.told << " told, " << careful.destroyed << " destroyed";
        expect(desktop.main().runtime().component<Careful>(desktop.main().runtime().find("main/shown")) != nullptr) << "what the program reads after its window closed";
    };

    "one window closes before another: its own components are told, the other goes on drawing on its own device"_test = [] {
        careful = {};
        Desktop desktop(options("device-two"));
        if (!there(desktop.open())) return;
        desktop.mount("main", shown<Careful>());
        auto second = desktop.open_window({.name = "second", .title = "second", .size = {200, 160}});
        if (!(expect(second.has_value()) << (second ? "" : std::format("{}", second.error())))) return;
        (*second)->mount("main", shown<Careful>());
        for (int turn = 0; turn < 4; ++turn) (void)desktop.step(false);
        expect(eq(careful.made, 2)) << careful.made;
        (*second)->close();
        for (int turn = 0; turn < 4; ++turn) (void)desktop.step(false);
        expect(eq(careful.told, 1) && eq(careful.destroyed, 1)) << careful.told << " told, " << careful.destroyed << " destroyed";
        expect(orange(seen(desktop.main())));
    };

    "the device is lost: each component lets go, another device is made, and what was drawn is drawn again; three times in a minute ends it"_test = [] {
        careful = {};
        Desktop desktop(options("device-lost"));
        if (!there(desktop.open())) return;
        desktop.mount("main", shown<Careful>());
        for (int turn = 0; turn < 3; ++turn) (void)desktop.step(false);
        expect(eq(careful.made, 1));
        for (int loss = 1; loss <= 2; ++loss) {
            losses = 1;
            desktop.main().runtime().component<Careful>(desktop.main().runtime().find("main/shown"))->services->invalidate_layout(desktop.main().runtime().find("main/shown"));
            desktop.main().runtime().resize({320.0f + static_cast<float>(loss), 240}, desktop.main().runtime().scale());
            bool goes_on = true;
            for (int turn = 0; turn < 60; ++turn) goes_on = desktop.step(false);
            expect(goes_on) << "the application goes on";
            expect(eq(losses, 0)) << "the loss came";
            expect(eq(careful.told, loss) && eq(careful.made, loss + 1) && eq(careful.destroyed, loss)) << careful.told << " told, " << careful.made << " made, " << careful.destroyed << " destroyed";
            expect(orange(seen(desktop.main()))) << "drawn on the device made again";
        }
    };

    "a component that says nothing: the device is kept rather than destroyed under it, and nothing crashes"_test = [] {
        silent = {};
        {
            Desktop desktop(options("device-silent"));
            if (!there(desktop.open())) return;
            desktop.mount("main", shown<Silent>());
            for (int turn = 0; turn < 3; ++turn) (void)desktop.step(false);
            expect(eq(silent.made, 1));
            desktop.main().close();
            for (int turn = 0; turn < 3; ++turn) (void)desktop.step(false);
            expect(eq(silent.destroyed, 0)) << "it was not told, and still has it";
        }
        expect(eq(silent.destroyed, 1)) << "destroyed with its interface, on a device that is still there";
    };
}};
