// omui.rhi on SDL_GPU, on whatever device this machine has (lavapipe in
// Linux CI). With OMUI_REQUIRE_GPU=1 (CI) a missing device fails; otherwise
// it is said and the cases pass vacuously. Uploads, clears, copies and
// readback, byte for byte; then the rhi conformance suite (openmui.rhi.cts),
// every case with the suite's own shaders.
import std;
import mlibs.rhi;
import mrender.rhi.sdl;
import mlibs.rhi.cts;
import mlibs.testing;
import mcpplibs.mtest;

namespace sdl = mrender::rhi::sdl;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace mlibs::rhi;

namespace {

bool required() {
    return mrender::rhi::sdl::device_required();
}

std::unique_ptr<Device> open_device() {
    sdl::Options o;
    o.formats = cts::shader_formats();  // what the suite's shaders were compiled to
    o = environment_options(std::move(o));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
    auto d = sdl::create(o);
    if (!d) {
        if (required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", d.error().message);
        else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", d.error().message);
        return nullptr;
    }
    std::println("device: {} on {}{}", (*d)->caps().device, name((*d)->caps().backend), (*d)->caps().software ? " (software)" : "");
    return std::move(*d);
}

}  // namespace

UTest cases{"rhi.sdl", [] {

    "hardware_only: the loader told to load the drivers of the machine's GPUs, or every one but those that draw on the CPU"_test = [] {
        const auto choice = [](std::vector<std::uint32_t> vendors) { return sdl::vulkan_driver_choice(vendors); };
        const auto nvidia = choice({0x10de});
        expect(nvidia.variable == "VK_LOADER_DRIVERS_SELECT" && nvidia.globs == "nvidia_icd*,10_nvidia*,nouveau_icd*") << nvidia.globs;
        const auto laptop = choice({0x8086, 0x10de, 0x8086});
        expect(laptop.variable == "VK_LOADER_DRIVERS_SELECT" && laptop.globs == "intel_icd*,intel_hasvk_icd*,nvidia_icd*,10_nvidia*,nouveau_icd*") << laptop.globs;
        for (const auto& unknown : {choice({}), choice({0x10de, 0x15ad})}) {
            expect(unknown.variable == "VK_LOADER_DRIVERS_DISABLE" && unknown.globs.contains("lvp_icd*") && unknown.globs.contains("swiftshader"))
                << "no GPU found, or one of a vendor not known here: every driver but the CPU's";
        }
        for (const std::uint32_t vendor : sdl::display_vendors()) expect(vendor != 0) << "this machine's display vendors read";
    };

    "a program on xlings' own C library: the machine's NVIDIA driver as xlings links it, the newest; none on the system's"_test = [] {
        const auto kept = mlibs::testing::scratch_dir("rhi-sdl-linked");
        const auto link = [&](std::string_view home, std::string_view version, int age) {
            const auto manifest = kept / home / "xpkgs" / "xim-x-nvidia-gl-host-link" / version / "share" / "vulkan" / "icd.d" / "10_nvidia.json";
            std::filesystem::create_directories(manifest.parent_path());
            std::ofstream(manifest) << "{}";
            std::filesystem::last_write_time(manifest, std::filesystem::file_time_type::clock::now() - std::chrono::hours(age));
            return manifest;
        };
        const auto maps = [](const std::filesystem::path& library) { return std::format("7000-7001 r--p 00000000 08:01 1    /usr/lib/locale/C.utf8\n7002-7003 r-xp 00000000 08:01 2    {}\n", library.generic_string()); };
        const std::string own = maps(kept / "registry" / "xpkgs" / "xim-x-glibc" / "2.44.3" / "lib64" / "libc.so.6"), system = maps("/lib/x86_64-linux-gnu/libc.so.6");
        const std::vector<std::filesystem::path> homes{kept / "home" / "xpkgs", kept / "nowhere"};
        expect(!sdl::linked_driver(own, homes)) << "nothing is linked";
        const auto older = link("home", "0.1.3", 48);
        expect(sdl::linked_driver(own, homes) == older);
        const auto newer = link("home", "0.1.4", 24);
        expect(sdl::linked_driver(own, homes) == newer);
        const auto beside = link("registry", "0.2.0", 1);
        expect(sdl::linked_driver(own, homes) == beside) << "beside the C library it runs on";
        expect(!sdl::linked_driver(system, homes)) << "the system's own loader finds the system's driver";
    };

    "what draws pictures no window shows: the reference when asked, a device or why there is none, another word refused"_test = [] {
        const auto formats = mlibs::rhi::formats({mlibs::rhi::ShaderFormat::spirv, mlibs::rhi::ShaderFormat::msl, mlibs::rhi::ShaderFormat::dxil});
        const auto reference = sdl::drawer("cpu", formats);
        expect(reference.has_value() && !reference->device && reference->name == "cpu" && reference->why.empty());
        const auto unknown = sdl::drawer("fast", formats);
        expect(!unknown.has_value() && unknown.error().contains("`fast`"));
        const auto best = sdl::drawer("auto", formats);
        expect(best.has_value());
        if (!best) return;
        std::println("auto: {}{}", best->name, best->why.empty() ? "" : std::format(" ({})", best->why));
        expect(best->device ? best->why.empty() && !best->device->caps().software : best->name == "cpu" && !best->why.empty());
        const auto any = sdl::drawer("gpu", formats);
        expect(any.has_value() ? any->device != nullptr : any.error().contains("cpu"));
        expect(!best->device || any.has_value());
    };

    "a device: its backend, the shader formats it takes of those asked for"_test = [] {
        auto d = open_device();
        if (!d) return;
        expect(!d->caps().formats.empty()) << "takes one of the formats asked for";
        expect(!sdl::backends().empty());
    };

    "a device made on a thread of its own (create_async): told on that thread once it is made, ready without waiting, taken once, it draws; one not taken is let go"_test = [] {
        sdl::Options o;
        o.formats = cts::shader_formats();
        o = environment_options(std::move(o));
        std::atomic<int> told{0};
        std::atomic<bool> told_device{false};
        const auto caller = std::this_thread::get_id();
        std::atomic<bool> on_its_thread{false};
        auto making = sdl::create_async(o, [&](Device* device) {
            told_device = device != nullptr;
            on_its_thread = std::this_thread::get_id() != caller;
            ++told;
        });
        expect(making.valid());
        // `ready` waits for nothing: false at first (the driver takes a while), true once it is done.
        const auto asked = std::chrono::steady_clock::now();
        while (!making.ready() && std::chrono::steady_clock::now() - asked < std::chrono::seconds(30)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        expect(making.ready()) << "done within 30 s";
        expect(eq(told.load(), 1)) << "told once, before ready said so";
        auto made = making.get();
        expect(told_device.load() == made.has_value()) << "told the device it was made with, or none";
        if (made) expect(on_its_thread.load()) << "on the making thread";
        if (!made) {
            if (required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", made.error().message);
            return;
        }
        expect(!making.valid() && !making.get().has_value()) << "taken once";
        const auto target = (*made)->create(TextureDesc{.width = 4, .height = 4, .usage = TextureUsage::color_target | TextureUsage::sampled});
        expect(fatal(target.has_value()));
        CommandList l;
        l.begin_render({*target, LoadOp::clear, {1.0f, 0.0f, 0.0f, 1.0f}});
        l.end_render();
        auto sub = (*made)->submit(l);
        expect(fatal(sub.has_value()));
        expect((*made)->wait(*sub).has_value());
        auto px = (*made)->read(*target, Region{0, 0, 4, 4});
        expect(px.has_value() && static_cast<std::uint8_t>((*px)[0]) == 255 && static_cast<std::uint8_t>((*px)[1]) == 0) << "it draws";
        (*made)->destroy(*target);
        { auto untaken = sdl::create_async(o); }  // waited for and let go, its video released
        auto again = sdl::create(o);
        expect(again.has_value()) << "SDL's video still right for the next device";
    };

    "devices made at once on several threads (a host's windows each begin one): every one is made, none refused by SDL's unlocked Vulkan loader count"_test = [] {
        sdl::Options o;
        o.formats = cts::shader_formats();
        o = environment_options(std::move(o));
        for (int round = 0; round < 4; ++round) {
            std::vector<sdl::Making> making;
            for (int i = 0; i < 3; ++i) making.push_back(sdl::create_async(o));
            std::vector<std::unique_ptr<Device>> devices;
            int refused = 0;
            std::string why;
            for (auto& one : making) {
                auto made = one.get();
                if (made) devices.push_back(std::move(*made));
                else ++refused, why = made.error().message;
            }
            if (devices.empty() && !required()) return;  // no device here at all
            expect(refused == 0) << std::format("round {}: {} of 3 refused: {}", round, refused, why);
        }
    };

    "upload, clear, copy, read back: the bytes, exactly"_test = [] {
        auto d = open_device();
        if (!d) return;
        const auto target = d->create(TextureDesc{.width = 8, .height = 4, .usage = TextureUsage::color_target | TextureUsage::sampled, .label = "target"});
        const auto image = d->create(TextureDesc{.width = 2, .height = 2, .usage = TextureUsage::sampled});
        expect(target && image) << (target ? (image ? "" : image.error().message) : target.error().message);
        if (!target || !image) return;
        const std::array<std::uint8_t, 16> texels{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 10, 20, 30, 40};
        CommandList l;
        l.upload(*image, Region{0, 0, 2, 2}, std::as_bytes(std::span(texels)));
        l.begin_render({*target, LoadOp::clear, {0.0f, 0.0f, 1.0f, 1.0f}});
        l.end_render();
        l.copy(*image, Region{0, 0, 2, 2}, *target, 3, 1);
        auto sub = d->submit(l);
        expect(sub.has_value()) << (sub ? "" : sub.error().message);
        if (!sub) return;
        expect(d->wait(*sub).has_value());
        auto px = d->read(*target, Region{0, 0, 8, 4});
        expect(px.has_value()) << (px ? "" : px.error().message);
        if (!px) return;
        auto at = [&](int x, int y) {
            const auto* p = reinterpret_cast<const std::uint8_t*>(px->data()) + (y * 8 + x) * 4;
            return std::array<int, 4>{p[0], p[1], p[2], p[3]};
        };
        expect(at(0, 0) == std::array<int, 4>{0, 0, 255, 255}) << "the clear colour";
        expect(at(3, 1) == std::array<int, 4>{255, 0, 0, 255} && at(4, 2) == std::array<int, 4>{10, 20, 30, 40}) << "the copied texels";
        expect(at(7, 3) == std::array<int, 4>{0, 0, 255, 255});
    };

    "buffers: an upload at an offset, read back"_test = [] {
        auto d = open_device();
        if (!d) return;
        const auto b = d->create(BufferDesc{.size = 64, .usage = BufferUsage::vertex});
        expect(b.has_value());
        if (!b) return;
        std::array<std::uint32_t, 4> words{1, 2, 3, 0xdeadbeef};
        CommandList l;
        l.upload(*b, 16, std::span<const std::uint32_t>(words));
        expect(d->submit(l).has_value());
        std::array<std::uint32_t, 4> back{};
        expect(d->read(*b, 16, std::as_writable_bytes(std::span(back))).has_value());
        expect(back == words) << std::format("{}", back);
    };

    "the omui.rhi conformance suite (level B): every case, exactly"_test = [] {
        auto d = open_device();
        if (!d) return;
        // The suite's cases, this program's own: <device>/rhi.clear, …
        cts::declare(*d, {.subject = d->caps().device});
    };

    "an invalid list never reaches SDL"_test = [] {
        auto d = open_device();
        if (!d) return;
        CommandList l;
        l.draw(3);
        auto r = d->submit(l);
        expect(!r && r.error().code == Errc::invalid);
    };
}};
