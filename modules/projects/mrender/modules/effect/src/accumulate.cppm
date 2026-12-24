// mrender.effect.accumulate — the frames at a shutter's sub-instants, weighted and added into one
// (motion blur, D-360). Pure animation is a function of time, so the producer (hanim) draws each
// sub-instant exactly; this adds them. Not a velocity buffer: where things turn or change shape, a
// velocity's straight line is wrong and the sub-frames are not.
//
// The arithmetic is integers: a sub-frame's weight is a whole share of 2^16, its premultiplied
// bytes times its weight are summed, and the result is (sum + 2^15) >> 16 — so the same frames give
// the same bytes every run, on the CPU and on a device alike (Caps::compute: the device's path is
// two compute passes over the same sums).
//
//     mrender::effect::Accumulator blur(width, height, mrender::effect::Shutter::box(8));
//     for (int i = 0; i < 8; ++i) { draw(sub_instant(i), frame); blur.add(frame); }
//     blur.resolve(out);
export module mrender.effect.accumulate;

import std;
import mlibs.rhi;
import mrender.raster;
// The device's path (shaders/accumulate_*.slang), compiled by build.mcpp.
export import :accumulate_add_shaders;
export import :accumulate_resolve_shaders;

export namespace mrender::effect {

// The weights' total: each sub-frame's weight is a whole share of it.
inline constexpr std::uint32_t weight_total = 1u << 16;

// A shutter: the sub-frames' weights, in the order they are added, summing to weight_total.
struct Shutter {
    std::vector<std::uint32_t> weights;

    // `count` equal weights (a box shutter; the remainder of 2^16 to the first ones).
    [[nodiscard]] static Shutter box(std::size_t count);
    // Weights proportional to `shape` (a shutter's curve sampled at the sub-instants): each the
    // floor of its share, the rest given by largest remainders, ties to the earlier. Nothing when
    // the shape is empty, longer than 2^16, has a weight below zero or not finite, or is all zero.
    [[nodiscard]] static std::optional<Shutter> from(std::span<const double> shape);

    [[nodiscard]] std::size_t count() const noexcept {
        return weights.size();
    }
};

// The reference: sub-frames added in order, each with its weight, on the CPU.
class Accumulator {
public:
    Accumulator(int width, int height, Shutter shutter);

    // Adds the next sub-frame (premultiplied RGBA, the accumulator's size). False, nothing added:
    // another size, or every sub-frame of the shutter is in.
    bool add(const raster::Surface& frame);
    [[nodiscard]] std::size_t added() const noexcept {
        return added_;
    }
    [[nodiscard]] const Shutter& shutter() const noexcept {
        return shutter_;
    }

    // The weighted mean of the sub-frames into `out` (resized to the accumulator's size). False,
    // nothing written: not every sub-frame is in.
    bool resolve(raster::Surface& out) const;
    // Again from the first sub-frame (the sums cleared; the size and shutter kept).
    void restart() noexcept;
private:
    int width_ = 0, height_ = 0;
    Shutter shutter_;
    std::vector<std::uint32_t> sums_;  // four a pixel
    std::size_t added_ = 0;
};

// The same on a device, by compute: the sums in a storage buffer, each sub-frame added by one
// dispatch and the result written by another. Recorded into the caller's command list, in order,
// after the pass that drew the sub-frame.
class GpuAccumulator {
public:
    // Unsupported where the device has no compute (WebGL2: the CPU reference serves there).
    [[nodiscard]] static mlibs::rhi::Result<GpuAccumulator>
    create(mlibs::rhi::Device& device, std::uint32_t width, std::uint32_t height);
    GpuAccumulator(GpuAccumulator&& other) noexcept;
    GpuAccumulator& operator=(GpuAccumulator&& other) noexcept;
    GpuAccumulator(const GpuAccumulator&) = delete;
    GpuAccumulator& operator=(const GpuAccumulator&) = delete;
    ~GpuAccumulator();

    // Records adding `frame` (rgba8, sampled, the accumulator's size) with `weight` (a Shutter's);
    // `first`: the sums are set rather than added to (a new shutter).
    void add(mlibs::rhi::CommandList& list, mlibs::rhi::Texture frame, std::uint32_t weight,
             bool first) const;
    // Records writing the weighted mean into `target` (rgba8, compute_write, the same size).
    void resolve(mlibs::rhi::CommandList& list, mlibs::rhi::Texture target) const;

    [[nodiscard]] std::uint32_t width() const noexcept {
        return width_;
    }
    [[nodiscard]] std::uint32_t height() const noexcept {
        return height_;
    }
private:
    GpuAccumulator() = default;
    void release() noexcept;
    mlibs::rhi::Device* device_ = nullptr;
    mlibs::rhi::Buffer sums_{};
    mlibs::rhi::ComputePipeline add_{}, resolve_{};
    mlibs::rhi::Sampler nearest_{};
    std::uint32_t width_ = 0, height_ = 0;
};

}  // namespace mrender::effect
