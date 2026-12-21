// The grid on a device (mrender.overlay.gpu) is the reference's (mrender.overlay's `paint_grid`): the same picture
// laid over by both, each pixel within a level of the other, and not a pixel under a nearer surface touched. On
// whatever device this machine has (lavapipe in CI; required with OMUI_REQUIRE_GPU=1).
import std;
import mlibs.rhi;
import mlibs.math;
import mrender.overlay;
import mrender.overlay.gpu;
import mrender.rhi.sdl;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace ov = mrender::overlay;
namespace rhi = mlibs::rhi;
namespace math = mlibs::math;

namespace {

constexpr std::uint32_t width = 320, height = 200;

struct Scene {
    ov::View                  view;
    std::vector<std::uint8_t> picture;  // rgba8: a gradient, what the scene's pass would have drawn
    std::vector<float>        depth;    // 1 where nothing is; a block of nearer surface in the middle
    bool                      reversed = false;
};

Scene scene(bool reversed) {
    Scene out;
    out.reversed = reversed;
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    out.view.view = math::look_at({6, 5, 9}, {0, 0, 0}, {0, 1, 0});
    out.view.projection = reversed ? math::perspective_reversed(0.9f, aspect, 0.05f) : math::perspective(0.9f, aspect, 0.05f, 1000.0f);
    out.picture.resize(static_cast<std::size_t>(width) * height * 4);
    out.depth.assign(static_cast<std::size_t>(width) * height, reversed ? 0.0f : 1.0f);
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            std::uint8_t* pixel = out.picture.data() + (static_cast<std::size_t>(y) * width + x) * 4;
            pixel[0] = static_cast<std::uint8_t>(30 + x * 60 / width), pixel[1] = static_cast<std::uint8_t>(40 + y * 50 / height), pixel[2] = 90, pixel[3] = 255;
            // A block nearer than the ground there, a slanted face on one side of it (the depth changes by pixel).
            if (x >= 110 && x < 200 && y >= 90 && y < 160) out.depth[static_cast<std::size_t>(y) * width + x] = reversed ? 0.9f - 0.0005f * static_cast<float>(x - 110) : 0.2f + 0.0005f * static_cast<float>(x - 110);
        }
    return out;
}

ov::Grid grid(float width_in_pixels = 1.5f, float reach = 0) {
    ov::Grid out;
    out.half_cells = 12;
    out.width = width_in_pixels;
    out.reach = reach;
    return out;
}

}  // namespace

UTest cases{"overlay.gpu.grid", [] {
    "the device's grid is the reference's, and nothing under a nearer surface is touched"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = mrender::overlay::gpu::GridPass::shader_formats();
        options = environment_options(std::move(options));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        rhi::Device& on = **device;
        auto pass = mrender::overlay::gpu::GridPass::make(on);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        struct Variant {
            float width, reach;
        };
        for (const Variant variant : {Variant{1.5f, 0}, Variant{40.0f, 0}, Variant{40.0f, 1e6f}}) for (const bool reversed : {false, true}) {
            const Scene given = scene(reversed);
            // The reference.
            std::vector<std::uint8_t> reference = given.picture;
            const ov::Depth depth{.width = static_cast<int>(width), .height = static_cast<int>(height), .values = given.depth, .reversed = reversed};
            ov::paint_grid(reference, static_cast<int>(width), static_cast<int>(height), given.view, grid(variant.width, variant.reach), depth);
            // The device.
            const auto colour = on.create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "grid.colour"});
            const auto deep = on.create(rhi::TextureDesc{rhi::Format::r32_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "grid.deep"});
            if (!(expect(colour.has_value() && deep.has_value()))) return;
            rhi::CommandList list;
            list.upload(*colour, rhi::Region{0, 0, width, height}, std::as_bytes(std::span(given.picture)), width * 4);
            list.upload(*deep, rhi::Region{0, 0, width, height}, std::as_bytes(std::span(given.depth)), width * 4);
            pass->record(list, *colour, *deep, given.view, grid(variant.width, variant.reach), width, height, depth);
            const auto submitted = on.submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
            expect(on.wait(*submitted).has_value());
            const auto pixels = on.read(*colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
            std::size_t shown_off = 0;
            std::size_t covered = 0, off = 0, off_more = 0, touched_under = 0, device_covered = 0, brighter = 0, darker = 0, differ = 0;
            std::array<std::size_t, 8> by_alpha{};  // the pixels one level apart, by how much the grid covers them (reference's change, in 32s)
            int worst = 0;
            double sum = 0;
            for (std::uint32_t y = 0; y < height; ++y)
                for (std::uint32_t x = 0; x < width; ++x) {
                    const std::size_t at = (static_cast<std::size_t>(y) * width + x) * 4;
                    int most = 0, changed = 0, changed_device = 0;
                    for (std::size_t part = 0; part < 3; ++part) {
                        most = std::max(most, std::abs(static_cast<int>(static_cast<std::uint8_t>((*pixels)[at + part])) - static_cast<int>(reference[at + part])));
                        changed = std::max(changed, std::abs(static_cast<int>(reference[at + part]) - static_cast<int>(given.picture[at + part])));
                        changed_device = std::max(changed_device, std::abs(static_cast<int>(static_cast<std::uint8_t>((*pixels)[at + part])) - static_cast<int>(given.picture[at + part])));
                    }
                    if (most > 6 && shown_off < 12) std::println("    off at ({}, {}): reference {} {} {}  device {} {} {}  scene {} {} {}", x, y, reference[at], reference[at + 1], reference[at + 2], static_cast<int>(static_cast<std::uint8_t>((*pixels)[at])), static_cast<int>(static_cast<std::uint8_t>((*pixels)[at + 1])), static_cast<int>(static_cast<std::uint8_t>((*pixels)[at + 2])), given.picture[at], given.picture[at + 1], given.picture[at + 2]), ++shown_off;
                    if (most == 1) {
                        int signed_sum = 0;
                        for (std::size_t part = 0; part < 3; ++part) signed_sum += static_cast<int>(static_cast<std::uint8_t>((*pixels)[at + part])) - static_cast<int>(reference[at + part]);
                        brighter += signed_sum > 0, darker += signed_sum < 0;
                        ++by_alpha[std::min<std::size_t>(7, static_cast<std::size_t>(changed) / 32)];
                    }
                    differ += most > 0;
                    covered += changed > 0, device_covered += changed_device > 0, off += most > 1, off_more += most > 6, sum += most, worst = std::max(worst, most);
                    // Well inside the block of nearer surface: neither touches a pixel.
                    if (x >= 114 && x < 196 && y >= 94 && y < 156) touched_under += (changed > 0) + (changed_device > 0);
                }
            std::println("  [width {}, reach {}]", variant.width, variant.reach);
            std::println("  {} on {} ({} depth): the reference covers {} of {} pixels, the device {}; {} further than 1 level from it, {} further than 6, worst {}, mean {:.4f}; {} touched under the block",
                         "grid", (*device)->caps().device, reversed ? "reversed" : "plain", covered, width * height, device_covered, off, off_more, worst, sum / (static_cast<double>(width) * height), touched_under);
            std::println("    one level apart: {} brighter on the device, {} darker; by the reference's change (32 levels each): {} {} {} {} {} {} {} {}", brighter, darker, by_alpha[0], by_alpha[1], by_alpha[2], by_alpha[3], by_alpha[4], by_alpha[5], by_alpha[6], by_alpha[7]);
            expect(gt(covered, std::size_t{3000})) << "the grid shows";
            // The device writes each level as the reference works it out: but for a pixel in a thousand (a rounding's, or a depth's edge).
            expect(lt(static_cast<double>(differ), 0.001 * static_cast<double>(width) * height)) << "pixels of another level";
            expect(lt(sum / (static_cast<double>(width) * height), 0.001));
            expect(eq(touched_under, std::size_t{0})) << "nothing under a nearer surface";
            expect(lt(static_cast<double>(off), 0.002 * static_cast<double>(width) * height)) << "pixels within a level";
            expect(lt(static_cast<double>(off_more), 0.0005 * static_cast<double>(width) * height)) << "pixels along an edge";
            static_cast<void>(on.wait_idle());
            on.destroy(*colour), on.destroy(*deep);
        }
    };
}};
