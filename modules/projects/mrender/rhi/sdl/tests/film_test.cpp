// The film's contract (mrender.film.cts) on SDL_GPU, on whatever device this machine has (lavapipe in Linux CI): the same
// instants exposed and developed as by the CPU reference (mrender.film). With OMUI_REQUIRE_GPU=1 (CI) a missing device
// fails; otherwise it is said and the case passes vacuously.
import std;
import mlibs.rhi;
import mlibs.cts;
import mrender.rhi.sdl;
import mrender.film.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

UTest cases{"film.sdl", [] {
    "the film's suite passes on this device, every case"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = mrender::film::cts::shader_formats();
        options = environment_options(std::move(options));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        expect(eq(mrender::film::cts::cases().size(), std::size_t{10}));
        mrender::film::cts::declare(**device, {.subject = (*device)->caps().device});
    };
}};
