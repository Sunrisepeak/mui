// The device's lifetime, one contract (D-404): before a host's device goes, each component destroys what it made on it, in
// the call that tells it — when a window closes with a program still holding its interface, when one window closes before
// another, when the device is lost and another takes its place. A component that says nothing costs memory, not a crash.
// And a window at rest hands its device back (GP5): what it shows stays, motion brings the device again, and a person
// who acts just then is answered within two refreshes of a 120 Hz display.
// On the machine's GPU (lavapipe in CI; required with OMUI_REQUIRE_GPU=1); the loss is a renderer's that says so when told.
import std;
import mlibs.compose;
import mlibs.rhi;
import mrender.frame;
import mrender.rhi.sdl;
import mlibs.text.harfbuzz;
import mrender.vector;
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
Count careful, silent, held;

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

// Holds a texture on the host's device, where there is one, and draws the same orange through the list, device or not.
struct Held {
    static constexpr std::string_view name = "test_held";
    mutable rhi::Device* device = nullptr;
    mutable rhi::Texture texture{};
    ~Held() { let_go(); }
    void let_go() const {
        if (!device) return;
        device->destroy(texture), ++held.destroyed;
        device = nullptr;
    }
    void device_leaves() { ++held.told, let_go(); }
    Size measure(MeasureContext&, std::optional<float>, std::optional<float>, mlibs::layout::Available, mlibs::layout::Available) { return {40, 40}; }
    void paint(PaintContext& ctx) const {
        if (rhi::Device* host = ctx.services.device(); host && !device)
            if (auto made = host->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, 1, 1, rhi::TextureUsage::sampled, "held"}))
                device = host, texture = *made, ++held.made;
        ctx.list.fill_rect({0, 0, ctx.size.width, ctx.size.height}, mrender::Paint::solid(Color{1, 0.5f, 0, 1}));
    }
};

// A device that says it is a GPU's, everything else its inner device's: a window the machine draws (`automatic`) lets
// lavapipe's go, and such a window is what hands its device back.
bool as_hardware = false;
struct Hardware final : rhi::Device {
    std::unique_ptr<rhi::Device> inner;
    rhi::Device*                 to;  // the same device, forwarded to while its end has the ownership
    rhi::Caps                    said;
    explicit Hardware(std::unique_ptr<rhi::Device> device) : inner(std::move(device)), to(inner.get()), said(to->caps()) { said.software = false; }
    const rhi::Caps& caps() const noexcept override { return said; }
    void destroy(rhi::Buffer b) noexcept override { to->destroy(b); }
    void destroy(rhi::Texture t) noexcept override { to->destroy(t); }
    void destroy(rhi::Sampler s) noexcept override { to->destroy(s); }
    void destroy(rhi::GraphicsPipeline p) noexcept override { to->destroy(p); }
    void destroy(rhi::ComputePipeline p) noexcept override { to->destroy(p); }
    std::size_t live() const noexcept override { return to->live(); }
    std::optional<rhi::BufferDesc> describe(rhi::Buffer b) const noexcept override { return to->describe(b); }
    std::optional<rhi::TextureDesc> describe(rhi::Texture t) const noexcept override { return to->describe(t); }
    bool exists(rhi::Sampler s) const noexcept override { return to->exists(s); }
    std::optional<rhi::GraphicsPipelineInfo> describe(rhi::GraphicsPipeline p) const noexcept override { return to->describe(p); }
    std::optional<rhi::ComputePipelineInfo> describe(rhi::ComputePipeline p) const noexcept override { return to->describe(p); }
    rhi::Result<void> wait(rhi::Submission s) override { return to->wait(s); }
    rhi::Result<void> wait_idle() override { return to->wait_idle(); }
    rhi::Result<rhi::Buffer> make(const rhi::BufferDesc& d) override { return to->create(d); }
    rhi::Result<rhi::Texture> make(const rhi::TextureDesc& d) override { return to->create(d); }
    rhi::Result<rhi::Sampler> make(const rhi::SamplerDesc& d) override { return to->create(d); }
    rhi::Result<rhi::GraphicsPipeline> make(const rhi::GraphicsPipelineDesc& d) override { return to->create(d); }
    rhi::Result<rhi::ComputePipeline> make(const rhi::ComputePipelineDesc& d) override { return to->create(d); }
    rhi::Result<rhi::Submission> run(const rhi::CommandList& list) override { return to->submit(list); }
    rhi::Result<void> fetch(rhi::Texture t, rhi::Region region, std::span<std::byte> out) override { return to->read(t, region, out); }
    rhi::Result<void> fetch(rhi::Buffer b, std::uint32_t offset, std::span<std::byte> out) override { return to->read(b, offset, out); }
    rhi::Result<bool> show(rhi::Texture frame) override { return to->present(frame); }
};

template <class C>
Element element() {
    Element made;
    made.type = &component_type<C>();
    made.id = "shown";
    return made;
}
template <class C>
View shown() {
    return column({.padding = 20}, {element<C>()});
}

// Where a device handed back was ended: its renderer goes on the thread that ends it.
std::atomic<std::thread::id> ended_on{};
struct Ended final : GpuRenderer {
    std::unique_ptr<rhi::Device> wrapper;  // the test's, which outlives what was made through it
    std::unique_ptr<GpuRenderer> drawn;
    rhi::Result<void> render(std::span<const mrender::FrameLayer>, rhi::Texture, std::uint32_t, std::uint32_t, const mrender::GpuFrameOptions&) override {
        return rhi::fail(rhi::Errc::invalid, "ended");
    }
    ~Ended() override {
        drawn.reset();
        ended_on = std::this_thread::get_id();
    }
};

// What a person does at a moment of the release: armed once, run from the drawing of a picture the CPU draws (the trial,
// which input gives up) or from what a component is told as the device goes (after which nothing gives it up).
std::function<void()> when_drawn, when_left;
std::chrono::steady_clock::time_point heard{};
struct Stamp {
    static constexpr std::string_view name = "test_stamp";
    Services*             services = nullptr;
    mutable std::uint64_t number = 0;
    mutable mrender::raster::Rgba8 blue{0, 0, 255, 255};
    void mount(Services& s, NodeId) { services = &s; }
    ~Stamp() {
        if (services && number != 0) services->remove_picture(number);
    }
    void device_leaves() {
        if (auto armed = std::exchange(when_left, {})) armed();
    }
    bool on_event(EventContext&, const InputEvent& event) {
        if (std::holds_alternative<WheelEvent>(event)) heard = std::chrono::steady_clock::now();
        return true;
    }
    Size measure(MeasureContext&, std::optional<float>, std::optional<float>, mlibs::layout::Available, mlibs::layout::Available) { return {40, 40}; }
    void paint(PaintContext& ctx) const {
        if (number == 0)
            number = ctx.services.add_picture([this]() -> std::optional<mrender::raster::ImageView> {
                if (auto armed = std::exchange(when_drawn, {})) armed();
                return mrender::raster::ImageView{&blue, 1, 1, 1};
            });
        ctx.list.external_texture(number, {0, 0, ctx.size.width, ctx.size.height}, 1, mrender::Sampling::nearest);
    }
};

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
    rhi::Result<std::unique_ptr<rhi::Device>> get() override {
        auto made = by->get();
        if (made && as_hardware) return std::make_unique<Hardware>(std::move(*made));
        return made;
    }
    std::unique_ptr<GpuRenderer> renderer() override { return nullptr; }  // the host asks the service for one
};
void install() {
    static const GpuService service = [] {
        GpuService made = host::sdl3::gpu::service();
        made.name = "losing";
        made.begin = [](const GpuDeviceOptions& options) -> std::unique_ptr<GpuMaking> { return std::make_unique<Making>(host::sdl3::gpu::service().begin(options)); };
        made.claim = [](rhi::Device& device, std::uint32_t window, bool vsync) {
            return host::sdl3::gpu::service().claim(as_hardware ? *static_cast<Hardware&>(device).to : device, window, vsync);
        };
        made.end = [](std::unique_ptr<rhi::Device> device, std::unique_ptr<GpuRenderer> renderer) {
            auto ended = std::make_unique<Ended>();
            ended->drawn = std::move(renderer);
            if (as_hardware) {
                auto real = std::move(static_cast<Hardware&>(*device).inner);
                ended->wrapper = std::move(device);
                device = std::move(real);
            }
            return host::sdl3::gpu::service().end(std::move(device), std::move(ended));
        };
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

// A window the machine draws: the CPU's first frames, the device taking over, handed back after `rest` seconds.
DesktopOptions resting(std::string app, double rest) {
    DesktopOptions o = options(std::move(app));
    o.renderer = DesktopOptions::Renderer::automatic;
    o.render_driver.clear();  // the window's own framebuffer, as an application's
    o.device_rest = rest;
    if (mcpplibs::os::is_macos) skip("a window has no framebuffer of its own here: it keeps its device (DesktopOptions::device_rest)");
    return o;
}

// Turns that do not sleep (a window at rest has nothing to wake it) until `done`, for at most `seconds`.
bool until(Desktop& desktop, double seconds, const std::function<bool()>& done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (!done()) {
        if (std::chrono::steady_clock::now() > end) return false;
        (void)desktop.step(false);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

// The window's device there, the CPU's first frames taken over; false where the machine has none.
bool taken(Desktop& desktop) {
    if (until(desktop, 20, [&] { return desktop.gpu(); })) return true;
    if (mcpplibs::os::env::get("OMUI_REQUIRE_GPU") == "1") expect(false) << "OMUI_REQUIRE_GPU=1: no device took over";
    else std::println("  no device took over here");
    return false;
}

bool same(const std::expected<mrender::raster::Surface, ViewFailure>& a, const std::expected<mrender::raster::Surface, ViewFailure>& b) {
    return a && b && a->width() == b->width() && a->height() == b->height() &&
           std::ranges::equal(a->pixels(), b->pixels(), [](const auto& x, const auto& y) { return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a; });
}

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

    "a device made beside the window's draws and ends after the window and its host are gone"_test = [] {
        mrender::rhi::sdl::Options beside;
        beside.formats = rhi::formats({rhi::ShaderFormat::spirv, rhi::ShaderFormat::msl, rhi::ShaderFormat::dxil});
        beside.video_driver = "offscreen";
        std::unique_ptr<rhi::Device> own;
        {
            Desktop desktop(options("device-beside"));
            if (!there(desktop.open())) return;
            auto made = mrender::rhi::sdl::create_async(mrender::rhi::sdl::environment_options(beside)).get();
            if (!(expect(made.has_value()) << (made ? std::string() : std::format("{}", made.error())))) return;
            own = std::move(*made);
            desktop.mount("main", shown<Careful>());
            for (int turn = 0; turn < 3; ++turn) (void)desktop.step(false);
            expect(orange(seen(desktop.main())));
        }
        const std::array<std::uint8_t, 4> pixel{255, 128, 0, 255};
        auto texture = own->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, 1, 1, rhi::TextureUsage::sampled, "beside"});
        expect(fatal(texture.has_value()));
        rhi::CommandList list;
        list.upload(*texture, {0, 0, 1, 1}, std::as_bytes(std::span(pixel)));
        expect(own->submit(list).has_value() && own->wait_idle().has_value()) << "SDL is ended by whoever holds it last";
        own->destroy(*texture);
        own.reset();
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

    "a window at rest hands its device back: what is on screen stays, a component is told first, and motion brings the device again"_test = [] {
        as_hardware = true;
        held = {};
        // (A rest longer than what is drawn and read back below takes: a software device needs most of a second for it.)
        Desktop desktop(resting("device-rest", 2.0));
        if (!there(desktop.open())) return;
        auto colour = signal(std::string("#2563eb"));
        desktop.mount("main", column({.padding = 20, .gap = 8},
                                     {element<Held>(), text({.id = "hello", .text = "At rest"}),
                                      box({.id = "swatch", .width = 40, .height = 40,
                                           .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}}), .radius = 8})}));
        if (!taken(desktop)) return;
        // Drawn by the device.
        colour.set("#dc2626");
        (void)desktop.step(false);
        colour.set("#2563eb");
        (void)desktop.step(false);
        const auto on_device = desktop.window_pixels();
        expect(fatal(on_device.has_value())) << (on_device ? "" : on_device.error().text());
        expect(eq(held.made, 1) && eq(held.told, 0)) << held.made << " made, " << held.told << " told";
        const std::size_t shown_by_then = desktop.frames_shown();
        // The loop asleep: it wakes itself for the rest. (The other thread only ends the wait if it does not.)
        const auto rested = std::chrono::steady_clock::now();
        std::jthread guard([&](std::stop_token stop) {
            for (int tenth = 0; tenth < 100 && !stop.stop_requested(); ++tenth) std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (!stop.stop_requested()) desktop.wake();
        });
        while (desktop.gpu() && std::chrono::steady_clock::now() - rested < std::chrono::seconds(9)) (void)desktop.step(true);
        const double after = std::chrono::duration<double>(std::chrono::steady_clock::now() - rested).count();
        guard.request_stop();
        expect(fatal(!desktop.gpu())) << "the device handed back";
        expect(lt(after, 5.0)) << std::format("after {:.2f} s", after);
        std::println("  handed back {:.2f} s after the last change (rest 2 s)", after);
        expect(eq(held.told, 1) && eq(held.destroyed, 1)) << held.told << " told, " << held.destroyed << " destroyed";
        expect(same(desktop.window_pixels(), on_device)) << "the same picture, now in the window's framebuffer";
        expect(eq(desktop.frames_shown(), shown_by_then)) << "nothing drawn as a new frame";
        expect(until(desktop, 1, [] { return false; }) == false);
        expect(!desktop.gpu() && !desktop.gpu_pending()) << "nothing begins it again while it rests";
        // Motion: the CPU draws at once, the device is begun again and takes over.
        {
            auto lease = desktop.runtime().demand_frames({.min_hz = 60, .max_hz = 60, .preferred_hz = 60, .reason = "test"});
            bool red = false;
            const bool back = until(desktop, 20, [&] {
                red = !red;
                colour.set(red ? "#dc2626" : "#16a34a");
                return desktop.gpu();
            });
            expect(back) << "the device is made again";
            expect(gt(desktop.frames_shown(), shown_by_then)) << "the CPU drew meanwhile";
        }
        colour.set("#2563eb");
        (void)desktop.step(false);
        (void)desktop.step(false);
        expect(eq(held.made, 2)) << held.made;
        expect(same(desktop.window_pixels(), on_device)) << "and draws the same picture";
    };

    "a wait an agent watches leaves a window to rest: its device is handed back, and the wait answered when its time is up"_test = [] {
        as_hardware = true;
        const auto directory = scratch_dir("device-waited");
        DesktopOptions o = resting("device-waited", 0.3);
        o.agent = true;
        o.agent_directory = directory;
        Desktop desktop(o);
        if (!there(desktop.open())) return;
        auto access = std::make_shared<AgentAccess>();
        access->set_policy({.mode = AgentMode::development});
        desktop.runtime().set_agent_access(access);
        desktop.mount("main", column({.padding = 20}, {text({.id = "hello", .text = "Waited on"})}));
        if (!taken(desktop)) return;
        std::vector<Value> reply;
        std::atomic<bool> done{false};
        std::jthread waiting([&] {
            if (auto client = agent::Client::connect("device-waited", directory))
                reply = client->call(parse_json(R"({"op":"wait","q":{"id":"main/nothing"},"timeout":3})").value(), std::chrono::seconds(10));
            done = true;
            desktop.wake();
        });
        bool handed_back = false;
        while (!done) {
            (void)desktop.step(true);
            if (!desktop.gpu() && !done) handed_back = true;
        }
        expect(handed_back) << "handed back while the wait was watched";
        std::string told;
        for (const Value& record : reply) told += record.json();
        expect(told.contains("did not hold in time")) << told;
    };

    "a window that keeps moving keeps its device; changes a quarter second and more apart are rest, and do not bring it back"_test = [] {
        as_hardware = true;
        held = {};
        Desktop desktop(resting("device-rest-moving", 0.5));
        if (!there(desktop.open())) return;
        auto colour = signal(std::string("#2563eb"));
        desktop.mount("main", column({.padding = 20}, {box({.id = "swatch", .width = 40, .height = 40,
                                                            .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}})})}));
        if (!taken(desktop)) return;
        bool red = false;
        const auto change = [&] {
            red = !red;
            colour.set(red ? "#dc2626" : "#2563eb");
        };
        {
            auto lease = desktop.runtime().demand_frames({.min_hz = 60, .max_hz = 60, .preferred_hz = 60, .reason = "test"});
            (void)until(desktop, 1.5, [&] { return change(), false; });
            expect(desktop.gpu()) << "moving for three times its rest, it keeps it";
        }
        (void)desktop.step(false);
        // As a caret blinks: a change each 0.4 s.
        auto last = std::chrono::steady_clock::now();
        const bool back = until(desktop, 10, [&] {
            if (std::chrono::steady_clock::now() - last > std::chrono::milliseconds(400)) change(), last = std::chrono::steady_clock::now();
            return !desktop.gpu();
        });
        expect(fatal(back)) << "handed back while it blinks";
        const std::size_t shown_then = desktop.frames_shown();
        (void)until(desktop, 2, [&] {
            if (std::chrono::steady_clock::now() - last > std::chrono::milliseconds(400)) change(), last = std::chrono::steady_clock::now();
            return false;
        });
        expect(!desktop.gpu() && !desktop.gpu_pending()) << "a blink brings no device";
        expect(gt(desktop.frames_shown(), shown_then + 2)) << "drawn by the CPU";
    };

    "a window showing a picture drawn on the device keeps its device at rest"_test = [] {
        as_hardware = true;
        careful = {};
        Desktop desktop(resting("device-rest-picture", 0.2));
        if (!there(desktop.open())) return;
        desktop.mount("main", shown<Careful>());
        if (!taken(desktop)) return;
        (void)until(desktop, 1.5, [] { return false; });
        expect(desktop.gpu()) << "the picture is the device's";
        expect(eq(careful.told, 0)) << careful.told;
        expect(orange(seen(desktop.main())));
    };

    "a person acting while the device is handed back is answered within two refreshes: input gives the trial up, and the device is destroyed off the loop"_test = [] {
        as_hardware = true;
        Desktop desktop(resting("device-rest-input", 0.3));
        if (!there(desktop.open())) return;
        desktop.mount("main", shown<Stamp>());
        if (!taken(desktop)) return;
        (void)desktop.step(false);
        const std::array<InputEvent, 1> notch{WheelEvent{.position = {40, 40}, .delta = {0, 8}}};
        std::chrono::steady_clock::time_point posted{};
        const auto post = [&] {
            posted = std::chrono::steady_clock::now();
            heard = {};
            desktop.synthesize(notch);
        };
        const auto answered = [&](std::string_view when) {
            (void)until(desktop, 2, [&] { return heard != std::chrono::steady_clock::time_point{}; });
            const double ms = std::chrono::duration<double, std::milli>(heard - posted).count();
            std::println("  input {}: heard {:.2f} ms after it was posted", when, ms);
            expect(heard != std::chrono::steady_clock::time_point{} && ms <= 1000.0 / 60) << std::format("{}: {:.2f} ms", when, ms);
        };
        // While the CPU draws its trial: the release is given up, the device stays.
        when_drawn = post;
        expect(fatal(until(desktop, 5, [&] { return !when_drawn; }))) << "the trial draws the window's picture";
        expect(desktop.gpu()) << "given up";
        answered("during the trial");
        expect(desktop.gpu());
        // As the device goes, past the point of giving up: the window is let go, the rest happens elsewhere.
        ended_on = std::thread::id{};
        when_left = post;
        expect(fatal(until(desktop, 10, [&] { return !when_left; }))) << "handed back after another rest";
        expect(!desktop.gpu());
        answered("as the device goes");
        expect(until(desktop, 10, [] { return ended_on.load() != std::thread::id{}; })) << "the device is ended";
        expect(ended_on.load() != std::this_thread::get_id()) << "on a thread of its own";
    };
}};
