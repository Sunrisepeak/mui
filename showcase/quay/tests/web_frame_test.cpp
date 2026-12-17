// Quay's frame on the page's WebGPU (the release plan's RC2.1; D-187's weaker tier: a browser, p99 within
// 16.7 ms): the frame `tests/bench`'s game/quay-frame-1080p-gpu times on a desktop device — the step, the guide's
// choice, the picture prepared, and on the device the bodies bent, the moon's map, the lamps' views, the light, the
// glow and the curve, submitted and waited for — timed here on whatever device the page has. In a browser
// (omui-devtools check browser, `--require-webgpu`) a missing device fails; elsewhere there is no page, which is said, and
// the case passes vacuously. A software device (SwiftShader, CI's) is timed and said, never held to the budget:
// its numbers are not performance (AGENTS §2.10). On a real GPU (omui-devtools browser --headed under omui-devtools gpu --real, where a display is) the
// p99 is held to it.
import std;
import mlibs.rhi;
import mrender.rhi.webgpu;
import omui.showcase.quay.picture;
import mcpplibs.os;
import mcpplibs.mtest;

namespace webgpu = mrender::rhi::webgpu;
namespace rhi = mlibs::rhi;

using namespace mcpplibs::mtest;

namespace {
bool require_flag = false;  // --require-webgpu
bool required() { return require_flag || mcpplibs::os::env::get("OMUI_REQUIRE_WEBGPU") == "1"; }
// The frames timed (`--frames N`: fewer, where the device is software and only the program is checked), at 1080p
// as the desktop bench.
std::uint32_t frames = 300;
constexpr std::uint32_t width = 1920, height = 1080;
}  // namespace

int main(int argc, char** argv) {
    std::vector<char*> args(argv, argv + argc);
    require_flag = std::erase_if(args, [](const char* argument) { return std::string_view(argument) == "--require-webgpu"; }) > 0;
    for (std::size_t at = 1; at + 1 < args.size(); ++at)
        if (std::string_view(args[at]) == "--frames") {
            std::from_chars(args[at + 1], args[at + 1] + std::strlen(args[at + 1]), frames);
            frames = std::max(frames, 1u);
            args.erase(args.begin() + static_cast<std::ptrdiff_t>(at), args.begin() + static_cast<std::ptrdiff_t>(at) + 2);
            break;
        }

    "Quay's frame on the page's WebGPU: timed as the desktop bench times it, held to 16.7 ms at the p99 on a real GPU"_test = [] {
        auto device = webgpu::create();
        if (!device) {
            if (required()) expect(false) << std::format("WebGPU is required here, and there is no device: {}", device.error().message);
            else std::println("no WebGPU device here ({}); OMUI_REQUIRE_WEBGPU=1 makes that a failure", device.error().message);
            return;
        }
        if (!webgpu::can_wait()) {
            expect(!required()) << "a frame is waited for: this link must be able to wait for WebGPU (-sASYNCIFY)";
            std::println("Quay's frame was not timed: this link cannot wait for WebGPU");
            return;
        }
        rhi::Device& on = **device;
        const rhi::Caps& caps = on.caps();
        auto played = quay::picture::Played::make(on, width, height);
        expect(fatal(played.has_value())) << (played ? "" : played.error());
        std::vector<double> took, cpu;  // each frame: all of it (the wait for the device included), and what the CPU spent until it was submitted
        took.reserve(frames);
        cpu.reserve(frames);
        const std::uint32_t warming = std::min(frames, 10u);
        for (std::uint32_t frame = 0; frame < frames + warming; ++frame) {
            played->again_if_over();  // untimed, as the bench leaves it out
            const auto begun = std::chrono::steady_clock::now();
            const auto done = played->frame();
            expect(fatal(done.has_value())) << (done ? "" : done.error());
            // The first ten (fewer where few are timed) warm the page's pipelines and caches, as the bench's warm-up does.
            if (frame >= warming) {
                took.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
                cpu.push_back(*done);
            }
        }
        // The frames as they came (where the slow ones fall says whether a page's pipelines were still being made, or
        // the frame is slow whenever), then in order.
        const std::vector<double> in_order = took;
        std::ranges::sort(took);
        const auto at = [&](double share) { return took[std::min(took.size() - 1, static_cast<std::size_t>(share * static_cast<double>(took.size())))]; };
        const double p50 = at(0.5), p95 = at(0.95), p99 = at(0.99), worst = took.back();
        const auto& last = played->drawn().last();
        std::println("Quay at {}×{} on {} ({}{}): {} frames, p50 {:.2f} ms, p95 {:.2f} ms, p99 {:.2f} ms, worst {:.2f} ms; {} draws, {} lights, {} views of lamps", width, height, caps.device, rhi::name(caps.backend),
                     caps.software ? ", software: not performance" : "", took.size(), p50, p95, p99, worst, last.draws, last.lamps, last.lamp_views);
        std::vector<double> cpu_sorted = cpu;
        std::ranges::sort(cpu_sorted);
        const auto cpu_at = [&](double share) { return cpu_sorted[std::min(cpu_sorted.size() - 1, static_cast<std::size_t>(share * static_cast<double>(cpu_sorted.size())))]; };
        std::println("CPU until submitted (step, the guide's choice, the picture, the recording; the program's, in WebAssembly): p50 {:.2f} ms, p95 {:.2f}, p99 {:.2f}, worst {:.2f}; the rest of a frame is the wait for the device",
                     cpu_at(0.5), cpu_at(0.95), cpu_at(0.99), cpu_sorted.back());
        std::vector<std::size_t> order(in_order.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::sort(order, [&](std::size_t one, std::size_t other) { return in_order[one] > in_order[other]; });
        std::string slowest;
        for (std::size_t rank = 0; rank < std::min<std::size_t>(order.size(), 8); ++rank) slowest += std::format(" #{} {:.1f} (cpu {:.1f})", order[rank], in_order[order[rank]], cpu[order[rank]]);
        std::println("over 16.7 ms: {} of {} frames; the slowest (frame number, ms):{}", std::ranges::count_if(in_order, [](double frame) { return frame > 16.7; }), in_order.size(), slowest);
        std::string firsts;
        for (std::size_t frame = 0; frame < std::min<std::size_t>(in_order.size(), 30); ++frame) firsts += std::format(" {:.1f}", in_order[frame]);
        std::println("the first 30 frames (ms):{}", firsts);
        std::println("evidence quay-web-p99-ms: {:.2f}", p99);
        if (!caps.software) expect(le(p99, 16.7)) << std::format("D-187 on a browser: p99 {:.2f} ms against 16.7", p99);
    };

    return mcpplibs::mtest::run(static_cast<int>(args.size()), args.data());
}
