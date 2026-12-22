module mrender.overlay.gpu;

import std;
import mlibs.math;

namespace mrender::overlay::gpu {

namespace rhi = mlibs::rhi;
using mlibs::math::Vec3;

namespace {

struct Row {
    float x = 0, y = 0, z = 0, w = 0;
};

// The shader's uniforms (shaders/grid.slang's `Grid`): a matrix as four rows.
struct Uniforms {
    Row unproject[4];
    Row camera[3];
    Row both[4];
    Row eye, origin, first, second, up, size, flags;
    Row lines;
    Row colour[5];
};

Row row_of(const Mat4& matrix, std::size_t row) noexcept { return {matrix.at(0, row), matrix.at(1, row), matrix.at(2, row), matrix.at(3, row)}; }
Row of(Vec3 vector, float last) noexcept { return {vector.x, vector.y, vector.z, last}; }
Row of(const Color& colour) noexcept { return {colour.r, colour.g, colour.b, colour.a}; }

constexpr std::array<rhi::VertexAttribute, 1> attributes{rhi::VertexAttribute{0, rhi::VertexFormat::float3, 0}};

}  // namespace

rhi::ShaderFormats GridPass::shader_formats() noexcept { return shaders::grid::grid_vs.formats(); }

rhi::Result<GridPass> GridPass::make(rhi::Device& device) {
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{3 * sizeof(float), false, attributes}};
    auto pipeline = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::grid::grid_vs,
                                                            .fragment = &shaders::grid::grid_fs,
                                                            .vertex_buffers = layout,
                                                            .blend = rhi::Blend::replace(),
                                                            .label = "mrender.overlay.grid"});
    auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
    auto cover = device.create(rhi::BufferDesc{3 * 3 * sizeof(float), rhi::BufferUsage::vertex, "mrender.overlay.grid.cover"});
    GridPass pass;
    pass.device_ = &device;
    if (pipeline) pass.pipeline_ = *pipeline;
    if (nearest) pass.nearest_ = *nearest;
    if (cover) pass.cover_ = *cover;
    if (!pipeline) return std::unexpected(pipeline.error());  // `pass` releases what was made
    if (!nearest) return std::unexpected(nearest.error());
    if (!cover) return std::unexpected(cover.error());
    const std::array<float, 9> corners{-1, -1, 0, 3, -1, 0, -1, 3, 0};
    rhi::CommandList list;
    list.upload(*cover, 0, std::span<const float>(corners));
    auto submitted = device.submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    if (auto waited = device.wait(*submitted); !waited) return std::unexpected(waited.error());
    return pass;
}

GridPass::GridPass(GridPass&& other) noexcept
    : device_(std::exchange(other.device_, nullptr)), pipeline_(std::exchange(other.pipeline_, {})), nearest_(std::exchange(other.nearest_, {})), cover_(std::exchange(other.cover_, {})), behind_(std::exchange(other.behind_, {})), width_(std::exchange(other.width_, 0)), height_(std::exchange(other.height_, 0)) {}
GridPass& GridPass::operator=(GridPass&& other) noexcept {
    if (this != &other) {
        release();
        device_ = std::exchange(other.device_, nullptr), pipeline_ = std::exchange(other.pipeline_, {}), nearest_ = std::exchange(other.nearest_, {}), cover_ = std::exchange(other.cover_, {}), behind_ = std::exchange(other.behind_, {}), width_ = std::exchange(other.width_, 0), height_ = std::exchange(other.height_, 0);
    }
    return *this;
}
GridPass::~GridPass() { release(); }
void GridPass::release() noexcept {
    if (!device_) return;
    static_cast<void>(device_->wait_idle());
    if (pipeline_) device_->destroy(pipeline_);
    if (nearest_) device_->destroy(nearest_);
    if (cover_) device_->destroy(cover_);
    if (behind_) device_->destroy(behind_);
    device_ = nullptr;
}

void GridPass::record(rhi::CommandList& list, rhi::Texture colour, rhi::Texture deep, const View& view, const Grid& grid, std::uint32_t width, std::uint32_t height, const Depth& depth) {
    if (!(grid.spacing > 0) || grid.half_cells < 1 || width == 0 || height == 0) return;
    const Vec3 up = mlibs::math::normalized(grid.up);
    if (up == Vec3{}) return;
    const Mat4 both = view.projection * view.view;
    const auto unproject = mlibs::math::inverse(view.projection);
    const auto from_eye = mlibs::math::inverse(view.view);
    if (!unproject || !from_eye) return;
    const Vec3 reference = std::abs(up.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
    const Vec3 first = mlibs::math::normalized(reference - up * mlibs::math::dot(up, reference));
    const Vec3 second = mlibs::math::cross(first, up);
    const float extent = static_cast<float>(grid.half_cells) * grid.spacing;
    const float reach = grid.reach > 0 ? grid.reach : 2 * extent;
    Uniforms uniforms{};
    for (std::size_t row = 0; row < 4; ++row) uniforms.unproject[row] = row_of(*unproject, row), uniforms.both[row] = row_of(both, row);
    for (std::size_t row = 0; row < 3; ++row) uniforms.camera[row] = row_of(*from_eye, row);
    uniforms.eye = of(mlibs::math::point(*from_eye, {0, 0, 0}), 0);
    uniforms.origin = of(grid.origin, grid.spacing);
    uniforms.first = of(first, static_cast<float>(grid.half_cells));
    uniforms.second = of(second, static_cast<float>(grid.major_every));
    uniforms.up = of(up, reach);
    uniforms.size = {static_cast<float>(width), static_cast<float>(height), grid.width, depth.tolerance};
    uniforms.flags = {depth.reversed ? 1.0f : 0.0f, 0, 0, 0};
    // The lines' numbers as a float can count them: from the last of the strong ones, and where the axes are, if near.
    const auto strong_every = static_cast<std::int64_t>(std::max(grid.major_every, 1)) * std::max(grid.major_every, 1);
    const auto counted = [&](std::int64_t number) { return static_cast<float>(((number % strong_every) + strong_every) % strong_every); };
    const auto axis = [&](std::int64_t number) { return std::abs(number) <= grid.half_cells ? static_cast<float>(-number) : 1e9f; };
    uniforms.lines = {counted(grid.at[0]), counted(grid.at[1]), axis(grid.at[0]), axis(grid.at[1])};
    uniforms.colour[0] = of(grid.minor), uniforms.colour[1] = of(grid.major), uniforms.colour[2] = of(grid.axis_first), uniforms.colour[3] = of(grid.axis_second), uniforms.colour[4] = of(grid.strong);
    // The picture as it is, for the pass to read what it lays the grid over.
    if (!behind_ || width_ != width || height_ != height) {
        if (behind_) {
            static_cast<void>(device_->wait_idle());
            device_->destroy(behind_);
            behind_ = {};
        }
        const auto made = device_->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.overlay.grid.behind"});
        if (!made) return;
        behind_ = *made, width_ = width, height_ = height;
    }
    list.copy(colour, rhi::Region{0, 0, width, height}, behind_);
    list.begin_render({colour, rhi::LoadOp::load});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    list.set_pipeline(pipeline_);
    list.push_uniforms(rhi::Stage::fragment, 0, uniforms);
    list.bind_texture(rhi::Stage::fragment, 0, deep, nearest_);
    list.bind_texture(rhi::Stage::fragment, 1, behind_, nearest_);
    list.bind_vertex_buffer(0, cover_);
    list.draw(3);
    list.end_render();
}

}  // namespace mrender::overlay::gpu
