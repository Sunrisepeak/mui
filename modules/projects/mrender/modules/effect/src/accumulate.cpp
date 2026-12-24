// The sub-frame accumulation: the reference on the CPU, the same sums by compute on a device.
module mrender.effect.accumulate;

import std;
import mlibs.rhi;
import mrender.raster;

namespace mrender::effect {

Shutter Shutter::box(std::size_t count) {
    Shutter out;
    if (count == 0 || count > weight_total)
        return out;
    out.weights.assign(count, weight_total / static_cast<std::uint32_t>(count));
    const std::uint32_t rest = weight_total % static_cast<std::uint32_t>(count);
    for (std::uint32_t index = 0; index < rest; ++index)
        ++out.weights[index];
    return out;
}

std::optional<Shutter> Shutter::from(std::span<const double> shape) {
    if (shape.empty() || shape.size() > weight_total)
        return std::nullopt;
    double total = 0;
    for (const double weight : shape) {
        if (!std::isfinite(weight) || weight < 0)
            return std::nullopt;
        total += weight;
    }
    if (!(total > 0))
        return std::nullopt;
    // Each its floor share; what is left of 2^16 to the largest remainders, ties to the earlier.
    Shutter out;
    out.weights.resize(shape.size());
    std::vector<std::pair<double, std::size_t>> remainders(shape.size());
    std::uint64_t given = 0;
    for (std::size_t index = 0; index < shape.size(); ++index) {
        const double share = shape[index] / total * weight_total;
        const double floor = std::floor(share);
        out.weights[index] = static_cast<std::uint32_t>(floor);
        given += out.weights[index];
        remainders[index] = {share - floor, index};
    }
    std::ranges::stable_sort(remainders, [](const auto& left, const auto& right) {
        return left.first > right.first;
    });
    for (std::size_t index = 0; given < weight_total; ++index, ++given)
        ++out.weights[remainders[index % remainders.size()].second];
    return out;
}

Accumulator::Accumulator(int width, int height, Shutter shutter)
    : width_(std::max(width, 0)),
      height_(std::max(height, 0)),
      shutter_(std::move(shutter)),
      sums_(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4, 0) {}

bool Accumulator::add(const raster::Surface& frame) {
    if (frame.width() != width_ || frame.height() != height_ || added_ >= shutter_.count())
        return false;
    const std::uint32_t weight = shutter_.weights[added_];
    const std::span<const std::uint8_t> bytes = frame.bytes();
    for (std::size_t index = 0; index < sums_.size(); ++index)
        sums_[index] += bytes[index] * weight;
    ++added_;
    return true;
}

bool Accumulator::resolve(raster::Surface& out) const {
    if (added_ != shutter_.count() || shutter_.count() == 0)
        return false;
    out.resize(width_, height_);
    const std::span<raster::Rgba8> pixels = out.pixels();
    for (std::size_t pixel = 0; pixel < pixels.size(); ++pixel) {
        const auto mean = [&](std::size_t channel) {
            return static_cast<std::uint8_t>((sums_[pixel * 4 + channel] + weight_total / 2) >> 16);
        };
        pixels[pixel] = {mean(0), mean(1), mean(2), mean(3)};
    }
    return true;
}

void Accumulator::restart() noexcept {
    std::ranges::fill(sums_, 0u);
    added_ = 0;
}

// --- the device's path ---

namespace {

struct Run {
    std::array<std::uint32_t, 4> size{};  // width, height, weight, first
};

}  // namespace

mlibs::rhi::Result<GpuAccumulator>
GpuAccumulator::create(mlibs::rhi::Device& device, std::uint32_t width, std::uint32_t height) {
    if (!device.caps().compute)
        return mlibs::rhi::
            fail(mlibs::rhi::Errc::unsupported,
                 "sub-frame accumulation runs by compute, which this device has not (WebGL2): "
                 "accumulate on the CPU (Accumulator)");
    if (width == 0 || height == 0)
        return mlibs::rhi::fail(mlibs::rhi::Errc::invalid, "an accumulator of no pixels");
    const std::uint64_t bytes = std::uint64_t{width} * height * 16;
    if (bytes > std::numeric_limits<std::uint32_t>::max())
        return mlibs::rhi::
            fail(mlibs::rhi::Errc::invalid,
                 std::format("{} × {}: the sums would take {} bytes, past a buffer's 4 GiB", width,
                             height, bytes));
    GpuAccumulator out;
    out.device_ = &device;
    out.width_ = width, out.height_ = height;
    auto sums = device.create(mlibs::rhi::BufferDesc{static_cast<std::uint32_t>(bytes),
                                                     mlibs::rhi::BufferUsage::compute_read |
                                                         mlibs::rhi::BufferUsage::compute_write,
                                                     "effect.accumulate.sums"});
    if (!sums)
        return std::unexpected(sums.error());
    out.sums_ = *sums;
    auto add =
        device.create(mlibs::rhi::ComputePipelineDesc{&shaders::accumulate_add::accumulate_add_cs,
                                                      "effect.accumulate.add"});
    if (!add)
        return std::unexpected(add.error());
    out.add_ = *add;
    auto resolve = device.create(
        mlibs::rhi::ComputePipelineDesc{&shaders::accumulate_resolve::accumulate_resolve_cs,
                                        "effect.accumulate.resolve"});
    if (!resolve)
        return std::unexpected(resolve.error());
    out.resolve_ = *resolve;
    auto nearest = device.create(
        mlibs::rhi::SamplerDesc{mlibs::rhi::Filter::nearest, mlibs::rhi::Filter::nearest});
    if (!nearest)
        return std::unexpected(nearest.error());
    out.nearest_ = *nearest;
    return out;
}

GpuAccumulator::GpuAccumulator(GpuAccumulator&& other) noexcept
    : device_(std::exchange(other.device_, nullptr)),
      sums_(other.sums_),
      add_(other.add_),
      resolve_(other.resolve_),
      nearest_(other.nearest_),
      width_(other.width_),
      height_(other.height_) {}

GpuAccumulator& GpuAccumulator::operator=(GpuAccumulator&& other) noexcept {
    if (this != &other) {
        release();
        device_ = std::exchange(other.device_, nullptr);
        sums_ = other.sums_, add_ = other.add_, resolve_ = other.resolve_,
        nearest_ = other.nearest_;
        width_ = other.width_, height_ = other.height_;
    }
    return *this;
}

GpuAccumulator::~GpuAccumulator() {
    release();
}

void GpuAccumulator::release() noexcept {
    if (device_ == nullptr)
        return;
    device_->destroy(sums_);
    device_->destroy(add_);
    device_->destroy(resolve_);
    device_->destroy(nearest_);
    device_ = nullptr;
}

void GpuAccumulator::add(mlibs::rhi::CommandList& list, mlibs::rhi::Texture frame,
                         std::uint32_t weight, bool first) const {
    const std::array<mlibs::rhi::Buffer, 1> writes{sums_};
    list.begin_compute({}, writes);
    list.set_pipeline(add_);
    list.bind_texture(mlibs::rhi::Stage::compute, 0, frame, nearest_);
    list.push_uniforms(mlibs::rhi::Stage::compute, 0,
                       Run{{width_, height_, weight, first ? 1u : 0u}});
    list.dispatch((width_ + 7) / 8, (height_ + 7) / 8);
    list.end_compute();
}

void GpuAccumulator::resolve(mlibs::rhi::CommandList& list, mlibs::rhi::Texture target) const {
    const std::array<mlibs::rhi::Texture, 1> writes{target};
    list.begin_compute(writes);
    list.set_pipeline(resolve_);
    list.bind_storage(mlibs::rhi::Stage::compute, 0, sums_);
    list.push_uniforms(mlibs::rhi::Stage::compute, 0, Run{{width_, height_, 0, 0}});
    list.dispatch((width_ + 7) / 8, (height_ + 7) / 8);
    list.end_compute();
}

}  // namespace mrender::effect
