// The sub-frame accumulation (motion blur's sums, D-360): shutters' weights summing to 2^16; the
// CPU reference — the same frames give the same bytes, the same frame N times gives it back, a
// square moving a pixel a sub-frame gives each pixel the share of sub-frames that covered it; and
// the device's compute path equal to the reference byte for byte (lavapipe in CI, this machine's
// GPU with --real).
import std;
import mlibs.rhi;
import mrender.raster;
import mrender.rhi.sdl;
import mrender.vector;
import mrender.effect;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace fx = mrender::effect;
namespace raster = mrender::raster;
namespace rhi = mlibs::rhi;

namespace {

// A surface of bytes from a fixed sequence (any bytes: the sums do not care whether they are
// premultiplied).
raster::Surface noise(int width, int height, std::uint32_t seed) {
    raster::Surface out(width, height);
    std::uint32_t state = seed;
    for (auto& pixel : out.pixels()) {
        const auto next = [&] {
            state = state * 1664525u + 1013904223u;
            return static_cast<std::uint8_t>(state >> 24);
        };
        pixel = {next(), next(), next(), next()};
    }
    return out;
}

// An opaque square of `side` at (x, y) on a transparent surface.
raster::Surface square(int width, int height, int x, int y, int side) {
    raster::Surface out(width, height);
    for (int row = y; row < y + side; ++row)
        for (int column = x; column < x + side; ++column)
            if (row >= 0 && row < height && column >= 0 && column < width)
                out.at(column, row) = {255, 255, 255, 255};
    return out;
}

std::unique_ptr<rhi::Device> open_device() {
    mrender::rhi::sdl::Options options;
    options.formats = mrender::gpu_shader_formats();
    options = mrender::rhi::sdl::environment_options(std::move(options));
    auto device = mrender::rhi::sdl::create(options);
    if (!device) {
        if (mrender::rhi::sdl::device_required())
            expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}",
                                         device.error().message);
        else
            std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure",
                         device.error().message);
        return nullptr;
    }
    return std::move(*device);
}

}  // namespace

static UTest shutters{
    "effect.accumulate.shutter", [] {
        "weights that add up to 2^16: equal, proportional by largest remainders, or none"_test =
            [] {
                const auto box = fx::Shutter::box(3);
                expect(box.weights == std::vector<std::uint32_t>{21846, 21845, 21845});
                const auto shaped = fx::Shutter::from(std::vector<double>{1, 2, 1});
                expect(shaped &&
                       shaped->weights == std::vector<std::uint32_t>{16384, 32768, 16384});
                const auto thirds = fx::Shutter::from(std::vector<double>{1, 1, 1});
                expect(thirds && thirds->weights == box.weights)
                    << "ties to the earlier, as the box";
                for (const auto& shape : {std::vector<double>{0.1, 0.7, 0.3, 0.05},
                                          std::vector<double>{3, 0, 5, 1e-9}}) {
                    const auto made = fx::Shutter::from(shape);
                    expect(made.has_value());
                    if (made)
                        expect(eq(std::accumulate(made->weights.begin(), made->weights.end(), 0u),
                                  fx::weight_total));
                }
                expect(!fx::Shutter::from(std::vector<double>{}) &&
                       !fx::Shutter::from(std::vector<double>{1, -1}) &&
                       !fx::Shutter::from(std::vector<double>{0, 0}) &&
                       !fx::Shutter::from(
                           std::vector<double>{1, std::numeric_limits<double>::quiet_NaN()}));
                expect(fx::Shutter::box(0).weights.empty());
            };
    }};

static UTest references{
    "effect.accumulate.cpu", [] {
        "the same frame N times gives it back; the same frames twice give the same bytes"_test =
            [] {
                const auto frame = noise(37, 23, 7);
                fx::Accumulator same(37, 23, fx::Shutter::box(7));
                for (int index = 0; index < 7; ++index)
                    expect(same.add(frame));
                expect(!same.add(frame)) << "every sub-frame is in";
                raster::Surface out;
                expect(same.resolve(out));
                expect(eq(out.hash(), frame.hash()));

                const auto shutter = *fx::Shutter::from(std::vector<double>{0.2, 1, 0.6, 0.9, 0.1});
                const auto run = [&] {
                    fx::Accumulator accumulator(37, 23, shutter);
                    for (std::uint32_t index = 0; index < 5; ++index)
                        accumulator.add(noise(37, 23, 100 + index));
                    raster::Surface result;
                    accumulator.resolve(result);
                    return result.hash();
                };
                expect(eq(run(), run()));
            };

        "a square moving a pixel a sub-frame: each pixel the share of sub-frames that covered it"_test =
            [] {
                constexpr int width = 40, height = 12, side = 8, count = 8;
                fx::Accumulator accumulator(width, height, fx::Shutter::box(count));
                raster::Surface out;
                expect(!accumulator.resolve(out)) << "not every sub-frame is in";
                expect(!accumulator.add(raster::Surface(width + 1, height))) << "another size";
                for (int index = 0; index < count; ++index)
                    expect(accumulator.add(square(width, height, 10 + index, 2, side)));
                expect(accumulator.resolve(out));
                // Column x is covered at sub-frames i with 10 + i <= x < 18 + i: min(x - 9, 18 + 7
                // - x, 8) of the eight (clamped at 0). The mean of k of 8 with 8192 each:
                // (k·8192·255 + 32768) >> 16.
                bool exact = true;
                for (int x = 0; x < width; ++x) {
                    const int covered = std::clamp(std::min({x - 9, 25 - x, side}), 0, count);
                    const auto want =
                        static_cast<std::uint8_t>((covered * 8192u * 255 + 32768) >> 16);
                    exact = exact && out.at(x, 5).a == want && out.at(x, 5).r == want &&
                            out.at(x, 0).a == 0;
                }
                expect(exact);
                accumulator.restart();
                expect(eq(accumulator.added(), std::size_t{0}) &&
                       accumulator.add(square(width, height, 0, 0, 2)));
            };
    }};

static UTest
    devices{"effect.accumulate.gpu", [] {
                "the device's sums and result equal the reference byte for byte"_test = [] {
                    const auto device = open_device();
                    if (!device)
                        return;
                    if (!device->caps().compute) {
                        const auto refused = fx::GpuAccumulator::create(*device, 8, 8);
                        expect(!refused && refused.error().code == rhi::Errc::unsupported);
                        return;
                    }
                    std::println("  the device: {}{}", device->caps().device,
                                 device->caps().software ? " (software)" : "");
                    // A size that is no multiple of the 8 × 8 groups; a shutter of unequal weights.
                    constexpr std::uint32_t width = 37, height = 23;
                    const auto shutter =
                        *fx::Shutter::from(std::vector<double>{0.2, 1, 0.6, 0.9, 0.1, 0.45});
                    auto accumulator = fx::GpuAccumulator::create(*device, width, height);
                    expect(accumulator.has_value())
                        << (accumulator ? "" : accumulator.error().message);
                    if (!accumulator)
                        return;
                    fx::Accumulator reference(width, height, shutter);
                    std::vector<raster::Surface> frames;
                    std::vector<rhi::Texture> textures;
                    for (std::uint32_t index = 0; index < shutter.count(); ++index) {
                        frames.push_back(noise(width, height, 40 + index));
                        reference.add(frames.back());
                        auto texture = device->create(
                            rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height,
                                             rhi::TextureUsage::sampled, "test.sub_frame"});
                        expect(texture.has_value());
                        if (!texture)
                            return;
                        textures.push_back(*texture);
                    }
                    auto target =
                        device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height,
                                                        rhi::TextureUsage::compute_write |
                                                            rhi::TextureUsage::sampled,
                                                        "test.blurred"});
                    expect(target.has_value());
                    if (!target)
                        return;
                    raster::Surface want;
                    reference.resolve(want);
                    for (int run = 0; run < 2; ++run) {
                        rhi::CommandList list;
                        for (std::size_t index = 0; index < frames.size(); ++index) {
                            list.upload(textures[index], rhi::Region{0, 0, width, height},
                                        std::as_bytes(std::span(frames[index].bytes())));
                            accumulator->add(list, textures[index], shutter.weights[index],
                                             index == 0);
                        }
                        accumulator->resolve(list, *target);
                        const auto submitted = device->submit(list);
                        expect(submitted.has_value())
                            << (submitted ? "" : submitted.error().message);
                        if (!submitted)
                            return;
                        expect(device->wait(*submitted).has_value());
                        const auto bytes = device->read(*target, rhi::Region{0, 0, width, height});
                        expect(bytes.has_value());
                        if (!bytes)
                            return;
                        std::size_t differ = 0;
                        for (std::size_t index = 0; index < bytes->size(); ++index)
                            differ += std::to_integer<std::uint8_t>((*bytes)[index]) !=
                                      want.bytes()[index];
                        expect(eq(differ, std::size_t{0}))
                            << std::format("run {}: {} bytes differ from the reference", run,
                                           differ);
                    }
                    for (const auto texture : textures)
                        device->destroy(texture);
                    device->destroy(*target);
                };
            }};
