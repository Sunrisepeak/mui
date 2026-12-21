// mrender.overlay.gpu — the viewport's ground grid on a device (OM4's frame floor: D-187).
//
//     auto grid = *mrender::overlay::gpu::GridPass::make(device);
//     grid.record(list, colour, deep, view, {.origin = {0, 0, 0}}, width, height);   // after the mesh pass, before the picture is shown
//
// One pass over a picture the mesh pass drew (`colour`, rgba8, a colour target): the grid of `mrender.overlay`, as
// pixels — each pixel's own ray against the plane, the distance to a line in pixels, the fade, and the depth hiding
// it, all by the arithmetic of the reference (`mrender::overlay::paint_grid`), which a device's picture is held
// to. The depth is read from `deep`: `mrender.mesh.gpu`'s `Pass::record_depth` (r32_float, the pass's depth as the
// projection gives it). No stroke, no list: the grid costs the device a draw of three corners, and the host nothing.
export module mrender.overlay.gpu;

import std;
export import mrender.overlay;
export import mlibs.rhi;
import mlibs.math;
export import :grid_shaders;

export namespace mrender::overlay::gpu {

class GridPass {
public:
    [[nodiscard]] static mlibs::rhi::Result<GridPass> make(mlibs::rhi::Device& device);
    GridPass(GridPass&& other) noexcept;
    GridPass& operator=(GridPass&& other) noexcept;
    ~GridPass();

    // The grid laid over `colour` (rgba8_unorm, a colour target holding the scene's picture, `width` × `height`), hidden
    // by `deep` (r32_float, sampled, of the same size): a copy of the picture and one pass over it, each pixel with a
    // line on it written as the reference's `paint_grid` works it out (the same level, but for a rounding in a
    // pixel in a thousand), the others kept.
    // `depth.reversed` and `depth.tolerance` say how `deep` is read; its values are not used (the texture is).
    void record(mlibs::rhi::CommandList& list, mlibs::rhi::Texture colour, mlibs::rhi::Texture deep, const View& view, const Grid& grid, std::uint32_t width, std::uint32_t height,
                const Depth& depth = {});

    // The formats the pass's shader was compiled to by this build: what a device is opened with.
    [[nodiscard]] static mlibs::rhi::ShaderFormats shader_formats() noexcept;

    // The device is gone: what was made on it went with it; the pass may only be destroyed.
    void lost() noexcept { device_ = nullptr; }

private:
    GridPass() = default;
    void release() noexcept;
    mlibs::rhi::Device*          device_ = nullptr;
    mlibs::rhi::GraphicsPipeline pipeline_;
    mlibs::rhi::Sampler          nearest_;
    mlibs::rhi::Buffer           cover_;
    mlibs::rhi::Texture          behind_;  // the picture before the grid, as sampled
    std::uint32_t                width_ = 0, height_ = 0;
};

}  // namespace mrender::overlay::gpu
